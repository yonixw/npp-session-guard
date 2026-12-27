// Session Guard: keeps Notepad++'s open tabs, unsaved notes and settings safe if the PC crashes.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 1. Whenever Notepad++ writes session.xml or config.xml, ask Windows to put it on the disk now.
// 2. Keep dated copies in one or more folders.
// 3. If the tabs or settings come back blank, offer to restore them.
#include "npp.h"
#include <commctrl.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <winioctl.h>
#include <algorithm>
#include <set>
#include <string>
#include <vector>
using std::string;
using std::vector;
using std::wstring;

namespace {
constexpr UINT TICK_MS = 1000;
constexpr ULONGLONG SETTLE_MS = 1500;          // wait for a burst of tab changes to finish
constexpr int RESTORE_SLOTS = 20;
constexpr size_t KEEP_NEWEST = 40, KEEP_DAYS = 30, KEEP_WITH_TABS = 5;
constexpr UINT WM_JOBDONE = WM_APP + 1;
const wchar_t* TITLE = L"Session Guard";

struct Root { wstring dir; bool ok = false; bool tried = false; };
struct Note { wstring name; ULONGLONG size; FILETIME time; };
struct Job { string session, config; vector<Note> notes; vector<wstring> roots; vector<bool> ok; wstring live; };
struct Copy { wstring dir, name; int tabs, notes; };

HINSTANCE hInst;
NppData npp;
HWND hWnd;                                     // hidden window: timer and worker results
wstring settingsDir, iniPath;
vector<Root> roots;
int minutes = 5;
bool ready, shuttingDown, busy, started, passive, sessionOff, configBad;
bool tabsChanged, backupSoon, jobRunning;
ULONGLONG changeAt, nextFull;
FILETIME seenSession, seenConfig;
wstring lastGood;                              // time of the last fully or partly successful backup
int lastTabs, lastNotes;
HANDLE worker, mutexHandle;
HMENU barMenu, restoreMenu;
int restoreBase;
vector<Copy> shown;
struct { bool active, tabs, config; wstring dir; } pending;

// ---------- files ----------
bool readFile(const wstring& p, string& out) {
    out.clear();
    HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER n{};
    bool ok = GetFileSizeEx(h, &n) && n.QuadPart < (1LL << 30);
    if (ok) {
        out.resize(size_t(n.QuadPart));
        DWORD got = 0;
        ok = out.empty() || (ReadFile(h, &out[0], DWORD(out.size()), &got, nullptr) && got == out.size());
    }
    CloseHandle(h);
    return ok;
}
// Write, then do not report success until Windows says the data reached the disk.
bool writeDurable(const wstring& p, const string& data, const FILETIME* time = nullptr) {
    HANDLE h = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD put = 0;
    bool ok = data.empty() || (WriteFile(h, data.data(), DWORD(data.size()), &put, nullptr) && put == data.size());
    if (time) SetFileTime(h, nullptr, nullptr, time);
    ok = FlushFileBuffers(h) && ok;
    return CloseHandle(h) && ok;
}
bool replaceDurable(const wstring& p, const string& data) {
    wstring tmp = p + L".sgtmp";
    if (writeDurable(tmp, data) && MoveFileExW(tmp.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
    DeleteFileW(tmp.c_str());
    return false;
}
// FlushFileBuffers applies to the file, so it also commits what Notepad++ wrote through its own handle.
void flushExisting(const wstring& p) {
    HANDLE h = CreateFileW(p.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    FlushFileBuffers(h);
    CloseHandle(h);
}
void flushSettings() {
    for (auto f : {L"\\session.xml", L"\\session.xml.inCaseOfCorruption.bak", L"\\config.xml", L"\\shortcuts.xml", L"\\stylers.xml"})
        flushExisting(settingsDir + f);
}
FILETIME writeTime(const wstring& p) {
    WIN32_FILE_ATTRIBUTE_DATA d{};
    GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &d);
    return d.ftLastWriteTime;
}
bool isDir(const wstring& p) { DWORD a = GetFileAttributesW(p.c_str()); return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY); }
bool makeDirs(const wstring& p) {
    if (isDir(p)) return true;
    size_t s = p.find_last_of(L'\\');
    if (s == wstring::npos || s < 3 || !makeDirs(p.substr(0, s))) if (s == wstring::npos || s > 2) return false;
    return CreateDirectoryW(p.c_str(), nullptr) || GetLastError() == ERROR_ALREADY_EXISTS;
}
template <class F> void listDir(const wstring& pattern, F f) {
    WIN32_FIND_DATAW d;
    HANDLE h = FindFirstFileW(pattern.c_str(), &d);
    if (h == INVALID_HANDLE_VALUE) return;
    do f(d); while (FindNextFileW(h, &d));
    FindClose(h);
}

// ---------- session.xml ----------
bool validXml(const string& s) {
    return s.find('\0') == string::npos && s.find("<NotepadPlus") != string::npos && s.find("</NotepadPlus>") != string::npos;
}
bool validSession(const string& s) { return validXml(s) && s.find("<Session") != string::npos; }
bool validConfig(const string& s) { return validXml(s) && s.find("<GUIConfig ") != string::npos; }

vector<string> fileElements(const string& s) {
    vector<string> v;
    for (size_t a = 0; (a = s.find("<File", a)) != string::npos;) {
        if (a + 5 >= s.size() || !isspace((unsigned char)s[a + 5])) { a += 5; continue; }   // <FileBrowser>
        size_t e = s.find('>', a);
        if (e == string::npos) break;
        if (s[e - 1] != '/') { e = s.find("</File>", e); if (e == string::npos) break; e += 6; }
        v.push_back(s.substr(a, e + 1 - a));
        a = e + 1;
    }
    return v;
}
string attr(const string& e, const string& name) {
    size_t a = e.find(" " + name + "=\"");
    if (a == string::npos) return "";
    a += name.size() + 3;
    return e.substr(a, e.find('"', a) - a);
}
bool untitled(const string& name) { return name.find('\\') == string::npos && name.find('/') == string::npos; }
wstring decode(string s) {
    const char* m[][2] = {{"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""}, {"&apos;", "'"}, {"&amp;", "&"}};
    for (auto& r : m) for (size_t p = 0; (p = s.find(r[0], p)) != string::npos; p++) s.replace(p, strlen(r[0]), r[1]);
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    wstring w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), &w[0], n);
    return w;
}
// The restored tabs, plus anything open now that is not among them.
string mergeSessions(string good, const string& current) {
    std::set<string> names, backups;
    for (auto& e : fileElements(good)) { names.insert(attr(e, "filename")); backups.insert(attr(e, "backupFilePath")); }
    string extra;
    for (auto e : validSession(current) ? fileElements(current) : vector<string>()) {
        string name = attr(e, "filename"), backup = attr(e, "backupFilePath");
        if (!backup.empty() && backups.count(backup)) continue;
        if (names.count(name)) {
            if (!untitled(name)) continue;
            string fresh;                       // a different unsaved note with the same "new 1" name
            for (int i = 1; names.count(fresh = "new " + std::to_string(i)); i++) {}
            string from = " filename=\"" + name + "\"";
            e.replace(e.find(from), from.size(), " filename=\"" + fresh + "\"");
            name = fresh;
        }
        names.insert(name);
        extra += "            " + e + "\n";
    }
    if (extra.empty()) return good;
    size_t end = good.find("</mainView>");
    if (end != string::npos) return good.insert(end, extra);
    size_t a = good.find("<mainView"), b = a == string::npos ? a : good.find("/>", a);
    if (b != string::npos) good.replace(b, 2, ">\n" + extra + "        </mainView>");
    return good;
}

// ---------- dated copies ----------
bool copyName(const wstring& n) {
    if (n.size() != 15 || n[8] != L'-') return false;
    for (size_t i = 0; i < n.size(); i++) if (i != 8 && !iswdigit(n[i])) return false;
    return true;
}
vector<Copy> listCopies(const wstring& root) {  // newest first
    vector<Copy> v;
    listDir(root + L"\\*", [&](const WIN32_FIND_DATAW& d) {
        if (!(d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !copyName(d.cFileName)) return;
        Copy c{root + L"\\" + d.cFileName, d.cFileName, -1, 0};
        string s;
        if (readFile(c.dir + L"\\info.txt", s)) sscanf(s.c_str(), "tabs=%d notes=%d", &c.tabs, &c.notes);
        if (c.tabs >= 0) v.push_back(c);
    });
    std::sort(v.begin(), v.end(), [](const Copy& a, const Copy& b) { return a.name > b.name; });
    return v;
}
void removeCopy(const wstring& dir) {           // only the files this plugin writes
    listDir(dir + L"\\notes\\*", [&](const WIN32_FIND_DATAW& d) { if (!(d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) DeleteFileW((dir + L"\\notes\\" + d.cFileName).c_str()); });
    RemoveDirectoryW((dir + L"\\notes").c_str());
    for (auto f : {L"\\session.xml", L"\\config.xml", L"\\info.txt"}) DeleteFileW((dir + f).c_str());
    RemoveDirectoryW(dir.c_str());
}
void prune(const wstring& root) {
    size_t i = 0, withTabs = 0;
    std::set<wstring> days;
    for (auto& c : listCopies(root)) {
        bool keep = i++ < KEEP_NEWEST;
        if (c.tabs > 0 && withTabs++ < KEEP_WITH_TABS) keep = true;
        if (days.size() < KEEP_DAYS && days.insert(c.name.substr(0, 8)).second) keep = true;
        if (!keep) removeCopy(c.dir);
    }
}
string signature(const Job& j) {
    unsigned long long h = 1469598103934665603ULL;
    auto add = [&](const void* p, size_t n) { for (size_t i = 0; i < n; i++) h = (h ^ ((const unsigned char*)p)[i]) * 1099511628211ULL; };
    add(j.session.data(), j.session.size());
    add("|", 1);
    add(j.config.data(), j.config.size());
    for (auto& n : j.notes) { add(n.name.data(), n.name.size() * 2); add(&n.size, 8); add(&n.time, 8); }
    char b[32];
    snprintf(b, sizeof b, "%08lx%08lx", (unsigned long)(h >> 32), (unsigned long)h);
    return b;
}
bool saveCopy(const Job& j, const wstring& root) {
    if (!makeDirs(root)) return false;
    auto old = listCopies(root);
    string sig = signature(j), info;
    if (!old.empty() && readFile(old[0].dir + L"\\info.txt", info) && info.find("id=" + sig) != string::npos) return true;  // nothing new
    if (GetFileAttributesW((root + L"\\README.txt").c_str()) == INVALID_FILE_ATTRIBUTES)
        writeDurable(root + L"\\README.txt", "Copies of Notepad++ tabs, unsaved notes and settings, made by the Session Guard plugin.\r\n"
                                             "In Notepad++, use the Session Guard menu to restore one. The \"notes\" folders hold unsaved text.\r\n");
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t name[32];
    swprintf(name, 32, L"%04d%02d%02d-%02d%02d%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    wstring dir = root + L"\\" + name, tmp = root + L"\\unfinished";
    if (isDir(dir)) return false;               // same second: the next tick retries
    removeCopy(tmp);
    if (!makeDirs(tmp + L"\\notes")) return false;
    bool ok = writeDurable(tmp + L"\\session.xml", j.session) && (j.config.empty() || writeDurable(tmp + L"\\config.xml", j.config));
    for (auto& n : j.notes) {
        wstring to = tmp + L"\\notes\\" + n.name;
        if (!old.empty()) {                     // unchanged notes share disk space with the previous copy
            wstring prev = old[0].dir + L"\\notes\\" + n.name;
            WIN32_FILE_ATTRIBUTE_DATA d{};
            if (GetFileAttributesExW(prev.c_str(), GetFileExInfoStandard, &d) && !CompareFileTime(&d.ftLastWriteTime, &n.time) &&
                ((ULONGLONG(d.nFileSizeHigh) << 32) | d.nFileSizeLow) == n.size && CreateHardLinkW(to.c_str(), prev.c_str(), nullptr)) continue;
        }
        string data;
        wstring from = j.live + L"\\backup\\" + n.name;
        if (!readFile(from, data)) {
            if (GetFileAttributesW(from.c_str()) != INVALID_FILE_ATTRIBUTES) ok = false;   // still there but unreadable
            continue;                           // gone: the user just saved or closed it
        }
        ok = writeDurable(to, data, &n.time) && ok;
    }
    string text = "tabs=" + std::to_string(fileElements(j.session).size()) + " notes=" + std::to_string(j.notes.size()) + "\r\nid=" + sig + "\r\n";
    ok = ok && writeDurable(tmp + L"\\info.txt", text) && MoveFileExW(tmp.c_str(), dir.c_str(), MOVEFILE_WRITE_THROUGH);
    if (!ok) { removeCopy(tmp); return false; }
    prune(root);
    return true;
}
void runJob(Job& j) { for (auto& r : j.roots) j.ok.push_back(saveCopy(j, r)); }

// Reads the current state. Refuses to treat a blank or damaged file as something worth copying.
bool makeJob(Job& j) {
    j.live = settingsDir;
    for (auto& r : roots) j.roots.push_back(r.dir);
    if (!readFile(settingsDir + L"\\session.xml", j.session) || !validSession(j.session)) return false;
    if (!readFile(settingsDir + L"\\config.xml", j.config) || !validConfig(j.config)) {
        j.config.clear();                       // keep the last good settings alongside the current tabs
        for (auto& r : roots) for (auto& c : listCopies(r.dir)) if (readFile(c.dir + L"\\config.xml", j.config) && validConfig(j.config)) return true;
        j.config.clear();
    }
    return true;
}
void addNotes(Job& j) {
    listDir(settingsDir + L"\\backup\\*", [&](const WIN32_FIND_DATAW& d) {
        ULONGLONG n = (ULONGLONG(d.nFileSizeHigh) << 32) | d.nFileSizeLow;
        if (!(d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && n) j.notes.push_back({d.cFileName, n, d.ftLastWriteTime});
    });
}

// ---------- what the user sees ----------
wstring driveLabel(const wstring& dir) { return dir.size() > 1 && dir[1] == L':' ? wstring(1, towupper(dir[0])) : L"network"; }
enum class Mood { neutral, good, bad } mood;     // colour of the menu bar text
wstring statusText() {
    mood = Mood::neutral;
    if (passive) return L"Protection: see first window";
    size_t good = 0, tried = 0;
    wstring marks;
    for (auto& r : roots) if (r.tried) {
        tried++; good += r.ok;
        marks += (marks.empty() ? L" \u00B7 " : L"  ") + driveLabel(r.dir) + (r.ok ? L" \u2713" : L" \u2717");
    }
    if (tried || sessionOff) mood = good == tried && !sessionOff ? Mood::good : Mood::bad;
    if (sessionOff) return L"\u26A0 NOT PROTECTED \u00B7 Notepad++ is not saving tabs";
    if (!tried) return L"Protection starting\u2026";
    return (good == tried ? L"Protected " : good ? L"\u26A0 PARTLY PROTECTED " : L"\u26A0 NOT PROTECTED ") + lastGood + marks;
}
void showStatus() {
    HMENU bar = HMENU(SendMessageW(npp.npp, NPPM_GETMENUHANDLE, NPPMAINMENU, 0));
    if (!bar || !barMenu) return;
    wstring text = statusText();
    int n = GetMenuItemCount(bar), at = -1;
    for (int i = 0; i < n; i++) if (GetSubMenu(bar, i) == barMenu) at = i;
    if (at >= 0) {
        wchar_t now[200] = L"";
        GetMenuStringW(bar, at, now, 200, MF_BYPOSITION);
        if (text == now) return;
        MENUITEMINFOW mi{};
        mi.cbSize = sizeof mi;
        mi.fMask = MIIM_STRING;
        mi.dwTypeData = &text[0];
        SetMenuItemInfoW(bar, at, TRUE, &mi);
    } else AppendMenuW(bar, MF_POPUP | MF_STRING, UINT_PTR(barMenu), text.c_str());
    DrawMenuBar(npp.npp);
}
// Windows sends this undocumented message to draw each menu bar item; Notepad++'s dark mode uses it too.
// If it never arrives, the text simply keeps the normal menu colour.
constexpr UINT WM_UAHDRAWMENUITEM = 0x0092;
struct UahMenu { HMENU menu; HDC dc; DWORD flags; };                    // nested: 64-bit has padding after flags
struct UahDrawItem { DRAWITEMSTRUCT dis; UahMenu um; int position; };
void colourStatus(const UahDrawItem& u) {
    HIGHCONTRASTW hc{};
    hc.cbSize = sizeof hc;
    if (mood == Mood::neutral || GetSubMenu(u.um.menu, u.position) != barMenu) return;
    if (SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof hc, &hc, 0) && (hc.dwFlags & HCF_HIGHCONTRASTON)) return;
    RECT rc = u.dis.rcItem;
    COLORREF back = GetPixel(u.um.dc, rc.left + 1, rc.top + 1);    // whatever the theme or hover state just painted
    if (back == CLR_INVALID) return;
    bool dark = GetRValue(back) * 299 + GetGValue(back) * 587 + GetBValue(back) * 114 < 128000;
    COLORREF text = mood == Mood::good ? (dark ? RGB(110, 220, 120) : RGB(0, 125, 50)) : (dark ? RGB(255, 145, 130) : RGB(205, 55, 75));
    wchar_t s[200] = L"";
    GetMenuStringW(u.um.menu, u.position, s, 200, MF_BYPOSITION);
    HBRUSH b = CreateSolidBrush(back);
    FillRect(u.um.dc, &rc, b);
    DeleteObject(b);
    int oldMode = SetBkMode(u.um.dc, TRANSPARENT);
    COLORREF old = SetTextColor(u.um.dc, text);
    DrawTextW(u.um.dc, s, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_HIDEPREFIX);
    SetTextColor(u.um.dc, old);
    SetBkMode(u.um.dc, oldMode);
}
int ask(const wstring& text, UINT flags) {
    busy = true;
    int r = MessageBoxW(npp.npp, text.c_str(), TITLE, flags);
    busy = false;
    return r;
}

// ---------- backing up ----------
void finish(Job& j) {
    bool any = false;
    for (size_t i = 0; i < roots.size() && i < j.ok.size(); i++) { roots[i].tried = true; roots[i].ok = j.ok[i]; any |= j.ok[i]; }
    if (any) {
        SYSTEMTIME t;
        GetLocalTime(&t);
        wchar_t b[16];
        swprintf(b, 16, L"%02d:%02d", t.wHour, t.wMinute);
        lastGood = b;
        lastTabs = int(fileElements(j.session).size());
        lastNotes = int(j.notes.size());
    }
}
DWORD WINAPI workerMain(void* p) {
    runJob(*static_cast<Job*>(p));
    PostMessageW(hWnd, WM_JOBDONE, 0, LPARAM(p));
    return 0;
}
void failAll() { for (auto& r : roots) { r.tried = true; r.ok = false; } }
void startBackup() {
    if (jobRunning) { backupSoon = true; return; }
    backupSoon = false;
    auto* j = new Job;
    if (!makeJob(*j)) { delete j; failAll(); showStatus(); return; }
    addNotes(*j);
    if (worker) CloseHandle(worker);
    worker = CreateThread(nullptr, 0, workerMain, j, 0, nullptr);
    if (worker) jobRunning = true; else { delete j; failAll(); showStatus(); }
}
// Notepad++ normally rewrites the tab list only on exit or when unsaved text changes. Ask for it now.
void saveTabList() {
    FILETIME before = writeTime(settingsDir + L"\\session.xml");
    SendMessageW(npp.npp, NPPM_INTERNAL_SAVECURRENTSESSION, 0, 0);
    FILETIME after = writeTime(settingsDir + L"\\session.xml");
    sessionOff = CompareFileTime(&before, &after) == 0;
}
void backupNow() {
    if (!ready || passive || busy || shuttingDown) return;
    saveTabList();
    flushSettings();
    seenSession = writeTime(settingsDir + L"\\session.xml");
    seenConfig = writeTime(settingsDir + L"\\config.xml");
    tabsChanged = false;
    nextFull = GetTickCount64() + ULONGLONG(minutes) * 60000;
    startBackup();
    showStatus();
}

// ---------- restoring ----------
wstring pretty(const Copy& c) {
    auto& n = c.name;
    return n.substr(6, 2) + L"/" + n.substr(4, 2) + L"/" + n.substr(0, 4) + L"  " + n.substr(9, 2) + L":" + n.substr(11, 2) + L"   \u2013   " +
           std::to_wstring(c.tabs) + (c.tabs == 1 ? L" tab" : L" tabs");
}
vector<Copy> allCopies() {                      // from every folder, one per timestamp
    vector<Copy> v;
    std::set<wstring> seen;
    for (auto& r : roots) for (auto& c : listCopies(r.dir)) if (seen.insert(c.name).second) v.push_back(c);
    std::sort(v.begin(), v.end(), [](const Copy& a, const Copy& b) { return a.name > b.name; });
    return v;
}
void beginRestore(const Copy& c, bool tabs, bool config) {
    pending = {true, tabs, config, c.dir};      // applied after Notepad++ has written its own files on exit
    PostMessageW(npp.npp, WM_CLOSE, 0, 0);
}
bool blankNote(const wstring& p) {
    string s;
    return !readFile(p, s) || s.find_first_not_of('\0') == string::npos;
}
bool applyRestore() {
    bool ok = true;
    string good, now;
    if (pending.tabs) {
        ok = readFile(pending.dir + L"\\session.xml", good) && validSession(good);
        if (ok) {
            CreateDirectoryW((settingsDir + L"\\backup").c_str(), nullptr);
            for (auto& e : fileElements(good)) {
                wstring live = decode(attr(e, "backupFilePath"));
                if (live.empty() || !blankNote(live)) continue;             // never overwrite text that survived
                string data;
                if (readFile(pending.dir + L"\\notes\\" + live.substr(live.find_last_of(L'\\') + 1), data)) ok = replaceDurable(live, data) && ok;
            }
            readFile(settingsDir + L"\\session.xml", now);
            ok = replaceDurable(settingsDir + L"\\session.xml", mergeSessions(good, now)) && ok;
        }
    }
    if (pending.config) ok = readFile(pending.dir + L"\\config.xml", good) && validConfig(good) && replaceDurable(settingsDir + L"\\config.xml", good) && ok;
    return ok;
}
void relaunch() {
    wchar_t dll[MAX_PATH], exe[MAX_PATH], sys[MAX_PATH];
    GetModuleFileNameW(hInst, dll, MAX_PATH);
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    GetSystemDirectoryW(sys, MAX_PATH);
    wstring cmd = L"\"" + wstring(sys) + L"\\rundll32.exe\" \"" + dll + L"\",Relaunch " + std::to_wstring(GetCurrentProcessId()) + L" \"" + exe + L"\"";
    int n = 0;
    if (LPWSTR* a = CommandLineToArgvW(GetCommandLineW(), &n)) {
        for (int i = 1; i < n; i++) if (a[i][0] == L'-') cmd += L" \"" + wstring(a[i]) + L"\"";
        LocalFree(a);
    }
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
}
void startupCheck() {
    string s, c;
    bool sessionBlank = !readFile(settingsDir + L"\\session.xml", s) || !validSession(s) || fileElements(s).empty();
    auto copies = allCopies();
    if (copies.empty()) return;
    bool lostTabs = sessionBlank && copies[0].tabs > 0, lostConfig = configBad;
    if (!lostTabs && !lostConfig) return;
    const Copy* from = &copies[0];
    if (lostConfig) {
        from = nullptr;
        for (auto& k : copies) if (readFile(k.dir + L"\\config.xml", c) && validConfig(c)) { from = &k; break; }
        if (!from) { lostConfig = false; from = &copies[0]; if (!lostTabs) return; }
    }
    wstring what = lostTabs && lostConfig ? L"Your open tabs and settings" : lostTabs ? L"Your open tabs" : L"Your Notepad++ settings";
    if (ask(what + L" were lost, probably because the PC crashed.\n\nLast good copy:  " + pretty(*from) +
            L"\n\nRestore it? Notepad++ will restart. Anything you have open now is kept.", MB_YESNO | MB_ICONWARNING) == IDYES)
        beginRestore(*from, lostTabs, lostConfig);
}
void restoreChosen(size_t i) {
    if (i >= shown.size() || passive) return;
    int r = ask(L"Restore this copy?\n\n" + pretty(shown[i]) + L"\n\nNotepad++ will restart. Tabs you have open now are kept.\n\n"
                L"Yes:  tabs and settings (such as dark mode)\nNo:  tabs only", MB_YESNOCANCEL | MB_ICONQUESTION);
    if (r != IDCANCEL) beginRestore(shown[i], true, r == IDYES);
}
void openFolder() { if (!roots.empty()) { makeDirs(roots[0].dir); ShellExecuteW(npp.npp, L"open", roots[0].dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL); } }

FuncItem items[] = {{L"Back up now", backupNow, 0, false, nullptr}, {L"Open backup folder", openFolder, 0, false, nullptr}};

void fillMenu() {
    while (GetMenuItemCount(barMenu) > 0) DeleteMenu(barMenu, 0, MF_BYPOSITION);
    restoreMenu = CreatePopupMenu();
    shown = allCopies();
    shown.erase(std::remove_if(shown.begin(), shown.end(), [](const Copy& c) { return c.tabs < 1; }), shown.end());
    if (shown.size() > size_t(RESTORE_SLOTS)) shown.resize(RESTORE_SLOTS);
    for (size_t i = 0; i < shown.size(); i++) AppendMenuW(restoreMenu, MF_STRING, restoreBase + i, pretty(shown[i]).c_str());
    if (!lastGood.empty())
        AppendMenuW(barMenu, MF_STRING | MF_GRAYED, 0, (L"Last backup " + lastGood + L":  " + std::to_wstring(lastTabs) + L" tabs,  " + std::to_wstring(lastNotes) + L" unsaved notes").c_str());
    for (auto& r : roots) AppendMenuW(barMenu, MF_STRING | MF_GRAYED, 0, ((r.ok ? L"\u2713  " : L"\u2717  ") + r.dir).c_str());
    AppendMenuW(barMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(barMenu, MF_STRING | (passive ? MF_GRAYED : 0), items[0].cmdID, items[0].name);
    AppendMenuW(barMenu, MF_POPUP | (shown.empty() || passive || !restoreBase ? MF_GRAYED : 0), UINT_PTR(restoreMenu), L"Restore an earlier copy");
    AppendMenuW(barMenu, MF_STRING, items[1].cmdID, items[1].name);
}

// ---------- setup ----------
bool physicalDisk(wchar_t letter, DWORD& number, bool& usb) {
    wstring p = wstring(L"\\\\.\\") + letter + L":";
    HANDLE h = CreateFileW(p.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    STORAGE_DEVICE_NUMBER n{};
    DWORD got;
    bool ok = DeviceIoControl(h, IOCTL_STORAGE_GET_DEVICE_NUMBER, nullptr, 0, &n, sizeof n, &got, nullptr);
    number = n.DeviceNumber;
    STORAGE_PROPERTY_QUERY q{};
    q.PropertyId = StorageDeviceProperty;
    q.QueryType = PropertyStandardQuery;
    alignas(STORAGE_DEVICE_DESCRIPTOR) char b[1024]{};
    usb = !DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof q, b, sizeof b, &got, nullptr) || reinterpret_cast<STORAGE_DEVICE_DESCRIPTOR*>(b)->BusType == BusTypeUsb;
    CloseHandle(h);
    return ok;
}
wstring secondDrive(wchar_t first) {            // an internal drive on a different physical disk
    DWORD home, other;
    bool usb;
    if (!physicalDisk(first, home, usb)) return L"";
    for (wchar_t l = L'C'; l <= L'Z'; l++) {
        wstring r = wstring(1, l) + L":\\";
        if (l != towupper(first) && GetDriveTypeW(r.c_str()) == DRIVE_FIXED && physicalDisk(l, other, usb) && !usb && other != home) return r + L"NppSessionGuard";
    }
    return L"";
}
void setup() {
    wchar_t buf[2048] = L"";
    SendMessageW(npp.npp, NPPM_GETPLUGINSCONFIGDIR, 2048, LPARAM(buf));
    wstring conf = buf;
    buf[0] = 0;
    SendMessageW(npp.npp, NPPM_GETNPPSETTINGSDIRPATH, 2048, LPARAM(buf));   // unknown to old versions: buf stays empty
    settingsDir = buf;
    if (settingsDir.empty()) settingsDir = conf.substr(0, conf.find_last_of(L'\\', conf.find_last_of(L'\\') - 1));
    while (!settingsDir.empty() && settingsDir.back() == L'\\') settingsDir.pop_back();

    makeDirs(conf);
    iniPath = conf + L"\\SessionGuard.ini";
    if (GetFileAttributesW(iniPath.c_str()) == INVALID_FILE_ATTRIBUTES) {
        wstring one = conf + L"\\SessionGuard", two = secondDrive(conf[0]);
        wstring t = L"\uFEFF; Session Guard settings. Restart Notepad++ after a change.\r\n; Folder1 to Folder9: where copies are kept.\r\n[Backup]\r\nMinutes=5\r\nFolder1=" + one + L"\r\n";
        if (!two.empty()) t += L"Folder2=" + two + L"\r\n";
        writeDurable(iniPath, string(reinterpret_cast<const char*>(t.data()), t.size() * 2));
    }
    minutes = std::max(1, int(GetPrivateProfileIntW(L"Backup", L"Minutes", 5, iniPath.c_str())));
    for (int i = 1; i <= 9; i++) {
        GetPrivateProfileStringW(L"Backup", (L"Folder" + std::to_wstring(i)).c_str(), L"", buf, 2048, iniPath.c_str());
        if (buf[0]) roots.push_back({buf});
    }
    // Only one window may own the tab list, as in Notepad++ itself.
    wstring m = L"Local\\NppSessionGuard-" + settingsDir;
    for (size_t i = 6; i < m.size(); i++) m[i] = m[i] == L'\\' ? L'/' : towlower(m[i]);
    mutexHandle = CreateMutexW(nullptr, TRUE, m.c_str());
    passive = GetLastError() == ERROR_ALREADY_EXISTS || StrStrIW(GetCommandLineW(), L"-nosession");
    string c;
    readFile(settingsDir + L"\\config.xml", c);
    configBad = !validConfig(c);
}

void tick() {
    if (!ready || busy || shuttingDown) return;
    if (passive) { showStatus(); return; }
    if (!started) {
        started = true;
        startupCheck();
        if (!pending.active) backupNow();
        return;
    }
    FILETIME s = writeTime(settingsDir + L"\\session.xml"), c = writeTime(settingsDir + L"\\config.xml");
    if (CompareFileTime(&s, &seenSession) || CompareFileTime(&c, &seenConfig)) {   // Notepad++ just wrote one
        flushSettings();
        seenSession = s; seenConfig = c;
        backupSoon = true;
    }
    ULONGLONG now = GetTickCount64();
    if ((tabsChanged && now >= changeAt) || now >= nextFull) backupNow();
    else if (backupSoon) startBackup();
    showStatus();
}
void lastChance() {                             // Notepad++ has written everything; its window is going away
    KillTimer(hWnd, 1);
    if (passive || !ready) return;
    flushSettings();
    if (worker) WaitForSingleObject(worker, 15000);
    if (started) {
        Job j;
        if (makeJob(j)) { addNotes(j); runJob(j); }
    }
    if (pending.active) {
        if (!applyRestore()) MessageBoxW(nullptr, (L"The restore did not fully work. Your copies are still in:\n\n" + pending.dir).c_str(), TITLE, MB_ICONERROR);
        relaunch();
    }
    if (mutexHandle) { ReleaseMutex(mutexHandle); CloseHandle(mutexHandle); mutexHandle = nullptr; }
}
LRESULT CALLBACK hiddenProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_TIMER) { tick(); return 0; }
    if (m == WM_JOBDONE) {
        auto* j = reinterpret_cast<Job*>(l);
        jobRunning = false;
        finish(*j);
        delete j;
        showStatus();
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
LRESULT CALLBACK nppProc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR) {
    if (m == WM_UAHDRAWMENUITEM && l) {
        LRESULT done = DefSubclassProc(h, m, w, l);
        colourStatus(*reinterpret_cast<const UahDrawItem*>(l));
        return done;
    }
    if (m == WM_INITMENUPOPUP && HMENU(w) == barMenu) { fillMenu(); return 0; }
    if (m == WM_COMMAND && restoreBase && LOWORD(w) >= restoreBase && LOWORD(w) < restoreBase + RESTORE_SLOTS) { restoreChosen(LOWORD(w) - restoreBase); return 0; }
    if (m == WM_DESTROY) {
        lastChance();
        RemoveWindowSubclass(h, nppProc, id);
        DestroyWindow(hWnd);
    }
    return DefSubclassProc(h, m, w, l);
}
void onReady() {
    WNDCLASSW wc{};
    wc.lpfnWndProc = hiddenProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"NppSessionGuard";
    RegisterClassW(&wc);
    hWnd = CreateWindowW(wc.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, hInst, nullptr);
    if (!SendMessageW(npp.npp, NPPM_ALLOCATECMDID, RESTORE_SLOTS, LPARAM(&restoreBase))) restoreBase = 0;
    barMenu = CreatePopupMenu();
    AppendMenuW(barMenu, MF_STRING | MF_GRAYED, 0, L"\u2026");
    SetWindowSubclass(npp.npp, nppProc, 1, 0);
    ready = true;
    showStatus();
    SetTimer(hWnd, 1, TICK_MS, nullptr);
}
}  // namespace

extern "C" {
__declspec(dllexport) void __cdecl setInfo(NppData d) { npp = d; setup(); }
__declspec(dllexport) const wchar_t* __cdecl getName() { return TITLE; }
__declspec(dllexport) FuncItem* __cdecl getFuncsArray(int* n) { *n = int(sizeof items / sizeof *items); return items; }
__declspec(dllexport) BOOL __cdecl isUnicode() { return TRUE; }
__declspec(dllexport) LRESULT __cdecl messageProc(UINT, WPARAM, LPARAM) { return TRUE; }
__declspec(dllexport) void __cdecl beNotified(SCNotification* n) {
    if (n->nmhdr.hwndFrom != npp.npp) return;
    switch (n->nmhdr.code) {
        case NPPN_READY: onReady(); break;
        case NPPN_FILEOPENED: case NPPN_FILECLOSED: case NPPN_FILESAVED: case NPPN_FILERENAMED:
            tabsChanged = true;
            changeAt = GetTickCount64() + SETTLE_MS;
            break;
        case NPPN_BEFORESHUTDOWN: shuttingDown = true; break;      // tabs are about to close: that is not a change to save
        case NPPN_CANCELSHUTDOWN: shuttingDown = false; pending.active = false; break;
    }
}
// Run by rundll32 after a restore: "<pid> <command line>". Waits for Notepad++ to exit, then starts it again.
// rundll32 is given the name "Relaunch" and adds the W itself; naming RelaunchW would pass ANSI text.
__declspec(dllexport) void CALLBACK RelaunchW(HWND, HINSTANCE, LPWSTR cmd, int) {
    wchar_t* rest = nullptr;
    DWORD pid = wcstoul(cmd, &rest, 10);
    if (HANDLE p = OpenProcess(SYNCHRONIZE, FALSE, pid)) { WaitForSingleObject(p, 20000); CloseHandle(p); }
    while (rest && *rest == L' ') rest++;
    if (!rest || !*rest) return;
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(nullptr, rest, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
}
BOOL WINAPI DllMain(HINSTANCE h, DWORD why, void*) { if (why == DLL_PROCESS_ATTACH) hInst = h; return TRUE; }
}
