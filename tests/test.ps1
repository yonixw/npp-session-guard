# Runs the plugin inside a throwaway copy of Notepad++ and simulates crashes.
# Usage: pwsh tests/test.ps1 -Npp <folder containing notepad++.exe> -Dll <SessionGuard.dll> -Work <scratch folder>
param([Parameter(Mandatory)]$Npp, [Parameter(Mandatory)]$Dll, [Parameter(Mandatory)]$Work, [ValidateSet(0, 1, 2, 3)][int]$Part = 0)   # part 1: crashes, 2: settings and colours, 3: tab changes and About, 0: all
$ErrorActionPreference = 'Stop'
Add-Type @'
using System; using System.Text; using System.Collections.Generic; using System.Runtime.InteropServices;
public class U {
  delegate bool P(IntPtr h, IntPtr l);
  [DllImport("user32.dll")] static extern bool EnumWindows(P p, IntPtr l);
  [DllImport("user32.dll")] static extern bool EnumChildWindows(IntPtr h, P p, IntPtr l);
  [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint p);
  [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr h);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern int GetWindowText(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] static extern IntPtr GetMenu(IntPtr h);
  [DllImport("user32.dll")] static extern int GetMenuItemCount(IntPtr h);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern int GetMenuString(IntPtr h, uint i, StringBuilder s, int n, uint f);
  public static IntPtr Find(int pid, string cls) { IntPtr f = IntPtr.Zero; EnumWindows((h,l)=>{ uint p; GetWindowThreadProcessId(h, out p); var b = new StringBuilder(99); GetClassName(h,b,99); if (p==pid && IsWindowVisible(h) && b.ToString()==cls) f=h; return true; }, IntPtr.Zero); return f; }
  [StructLayout(LayoutKind.Sequential)] public struct R { public int l, t, r, b; }
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out R r);
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr d, uint f);
  public static string Text(IntPtr d) { var r = new StringBuilder(); var t = new StringBuilder(900); GetWindowText(d,t,900); r.Append(t+": "); EnumChildWindows(d,(h,l)=>{ GetWindowText(h,t,900); r.Append(t+" "); return true; }, IntPtr.Zero); return r.ToString(); }
  public static string Status(IntPtr w) { IntPtr m = GetMenu(w); int n = GetMenuItemCount(m); for (int i=n-1;i>=0;i--) { var s = new StringBuilder(300); GetMenuString(m,(uint)i,s,300,0x400); if (s.ToString().ToLower().Contains("protect") || s.ToString().Contains("XW SessionGuard")) return s.ToString(); } return ""; }
  [DllImport("user32.dll")] static extern IntPtr GetSubMenu(IntPtr h, int i);
  [DllImport("user32.dll")] static extern IntPtr SendMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  static string Str(IntPtr m, int i) { var s = new StringBuilder(500); GetMenuString(m,(uint)i,s,500,0x400); return s.ToString(); }
  public static bool HasPlugin(IntPtr w, string name) { IntPtr bar = GetMenu(w); for (int i=0;i<GetMenuItemCount(bar);i++) { IntPtr m = GetSubMenu(bar,i); for (int k=0;m!=IntPtr.Zero && k<GetMenuItemCount(m);k++) if (Str(m,k)==name) return true; } return false; }
  public static string[] FolderMenu(IntPtr w) { var r = new List<string>(); IntPtr bar = GetMenu(w); for (int i=0;i<GetMenuItemCount(bar);i++) { if (!Str(bar,i).ToLower().Contains("protect")) continue; IntPtr m = GetSubMenu(bar,i); SendMessage(w,0x117,m,IntPtr.Zero); for (int k=0;k<GetMenuItemCount(m);k++) if (Str(m,k)=="Open a backup folder") { IntPtr f = GetSubMenu(m,k); for (int j=0;j<GetMenuItemCount(f);j++) r.Add(Str(f,j)); } } return r.ToArray(); }
  [DllImport("user32.dll")] static extern uint GetMenuItemID(IntPtr h, int i);
  public static int Command(IntPtr w, string like) { IntPtr bar = GetMenu(w); for (int i=0;i<GetMenuItemCount(bar);i++) { IntPtr m = GetSubMenu(bar,i); for (int k=0;m!=IntPtr.Zero && k<GetMenuItemCount(m);k++) { if (Str(m,k)!="XW SessionGuard") continue; IntPtr f = GetSubMenu(m,k); for (int j=0;j<GetMenuItemCount(f);j++) if (Str(f,j).Contains(like)) return (int)GetMenuItemID(f,j); } } return 0; }
  public static IntPtr Child(IntPtr w, string cls) { IntPtr f = IntPtr.Zero; EnumChildWindows(w,(h,l)=>{ var b = new StringBuilder(99); GetClassName(h,b,99); if (f==IntPtr.Zero && IsWindowVisible(h) && b.ToString()==cls) f=h; return true; }, IntPtr.Zero); return f; }
  [DllImport("user32.dll")] static extern bool AttachThreadInput(uint a, uint b, bool on);
  [DllImport("user32.dll")] static extern bool SetKeyboardState(byte[] k);
  [DllImport("user32.dll")] static extern bool GetKeyboardState(byte[] k);
  [DllImport("kernel32.dll")] static extern uint GetCurrentThreadId();
  [DllImport("kernel32.dll")] static extern IntPtr OpenProcess(uint a, bool i, uint p);
  [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr h);
  [DllImport("kernel32.dll")] static extern IntPtr VirtualAllocEx(IntPtr p, IntPtr a, IntPtr n, uint t, uint f);
  [DllImport("kernel32.dll")] static extern bool VirtualFreeEx(IntPtr p, IntPtr a, IntPtr n, uint t);
  [DllImport("kernel32.dll")] static extern bool ReadProcessMemory(IntPtr p, IntPtr a, out R r, IntPtr n, IntPtr got);
  static R TabRect(IntPtr t, uint pid, int i) { R r = new R(); IntPtr h = OpenProcess(0x38,false,pid), a = VirtualAllocEx(h,IntPtr.Zero,(IntPtr)16,0x3000,4); if (a!=IntPtr.Zero) { if (SendMessage(t,0x130A,(IntPtr)i,a)!=IntPtr.Zero) ReadProcessMemory(h,a,out r,(IntPtr)16,IntPtr.Zero); VirtualFreeEx(h,a,IntPtr.Zero,0x8000); } CloseHandle(h); return r; }
  // Drags the first tab onto the second with messages, so the real mouse is not moved. It must end on a tab: when dropped anywhere
  // else, Notepad++ looks at the real mouse position and may hand the file to another window. Notepad++ also checks that the
  // button is held, which real input can reset, so this returns whether the tab moved.
  public static bool DragTab(IntPtr w) { IntPtr t = Child(w,"SysTabControl32"); uint p, me = GetCurrentThreadId(), it = GetWindowThreadProcessId(t, out p);
    R a = TabRect(t,p,0), b = TabRect(t,p,1); if (a.r<=a.l || b.r<=b.l) return false;
    int y = (a.t+a.b)/2<<16, x = a.l+12, end = (b.l+b.r)/2; AttachThreadInput(me,it,true); var k = new byte[256]; GetKeyboardState(k); k[1]=0x80; SetKeyboardState(k);
    SendMessage(t,0x201,(IntPtr)1,(IntPtr)(y|x)); for (; x<end; x+=6) { k[1]=0x80; SetKeyboardState(k); SendMessage(t,0x200,(IntPtr)1,(IntPtr)(y|x)); }
    SendMessage(t,0x200,(IntPtr)1,(IntPtr)(y|end)); k[1]=0; SetKeyboardState(k); SendMessage(t,0x202,IntPtr.Zero,(IntPtr)(y|end)); AttachThreadInput(me,it,false); return SendMessage(t,0x130B,IntPtr.Zero,IntPtr.Zero)==(IntPtr)1; }
  [DllImport("kernel32.dll")] static extern IntPtr GlobalAlloc(uint f, IntPtr n);
  // Same as dropping the file on the window. (Since v8.9.9.1 Notepad++ only accepts WM_COPYDATA from another Notepad++.)
  public static void Open(IntPtr w, string file) { var b = new byte[20 + (file.Length+2)*2]; b[0]=20; b[16]=1; Encoding.Unicode.GetBytes(file,0,file.Length,b,20); IntPtr h = GlobalAlloc(0x40,(IntPtr)b.Length); Marshal.Copy(b,0,h,b.Length); PostMessage(w,0x233,h,IntPtr.Zero); }
}
'@
$script:bad = 0
function Check($name, $ok, $detail) { if ($ok) { "  PASS  $name" } else { $script:bad++; "  FAIL  $name   [$detail]" } }
function Wait-For([scriptblock]$c, $sec = 10) { $e = (Get-Date).AddSeconds($sec); do { $r = & $c; if ($r) { return $r }; Start-Sleep -Milliseconds 100 } while ((Get-Date) -lt $e); $null }
function Set-Json($d, $folders, $max = 100) { @{ folders = @($folders); maxCopies = $max; everyMinutes = 5 } | ConvertTo-Json | Set-Content "$d\plugins\Config\SessionGuard.json" }
function New-Copy($name, [bool]$plugin = $true) {
  $d = Join-Path $Work $name
  if (Test-Path $d) { throw "Work folder already used: $d" }
  New-Item -ItemType Directory "$d\backup", "$d\plugins\Config", "$d\plugins\SessionGuard" -Force | Out-Null
  Get-ChildItem $Npp | Where-Object Name -notin 'plugins', 'updater', 'backup', 'session.xml', 'config.xml' | Copy-Item -Destination $d -Recurse
  New-Item -ItemType File "$d\doLocalConf.xml" -Force | Out-Null
  if ($plugin) { Copy-Item $Dll "$d\plugins\SessionGuard\SessionGuard.dll" }
  Set-Content "$d\a.txt" 'saved file a'; Set-Content "$d\b.txt" 'saved file b'; Set-Content "$d\backup\new 1@2026-01-01_000000" 'my unsaved note' -NoNewline
  Set-Json $d @("$d\copies1", "$d\copies2")
  Set-Content "$d\config.xml" '<?xml version="1.0" encoding="UTF-8"?><NotepadPlus><GUIConfigs><GUIConfig name="RememberLastSession">yes</GUIConfig><GUIConfig name="noUpdate" intervalDays="15" nextUpdateDate="20400101" autoUpdateMode="0">yes</GUIConfig><GUIConfig name="Backup" action="0" useCustumDir="no" dir="" isSnapshotMode="yes" snapshotBackupTiming="7000" /><GUIConfig name="DarkMode" enable="yes" /></GUIConfigs></NotepadPlus>'
  $f = '<File firstVisibleLine="0" xOffset="0" scrollWidth="1" startPos="0" endPos="0" selMode="0" lang="None (Normal Text)" encoding="-1" originalFileLastModifTimestamp="0"'
  Set-Content "$d\session.xml" "<?xml version=`"1.0`" encoding=`"UTF-8`"?><NotepadPlus><Session activeView=`"0`"><mainView activeIndex=`"0`">$f filename=`"$d\a.txt`" backupFilePath=`"`" />$f filename=`"new 1`" backupFilePath=`"$d\backup\new 1@2026-01-01_000000`" /></mainView><subView activeIndex=`"0`" /></Session></NotepadPlus>"
  $d }
function Find-Npp($d, $not = 0) { Get-Process notepad++ -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq "$d\notepad++.exe" -and $_.Id -ne $not } | Select-Object -First 1 }
function Start-Npp($d) { Start-Process "$d\notepad++.exe" '-multiInst' -PassThru }
function Window($p) { Wait-For { $h = [U]::Find($p.Id, 'Notepad++'); if ($h -ne [IntPtr]::Zero) { $h } } }
function Dialog($p, $sec = 6) { Wait-For { $h = [U]::Find($p.Id, '#32770'); if ($h -ne [IntPtr]::Zero) { $h } } $sec }
function Click($h, $id) { [void][U]::PostMessage($h, 0x111, $id, 0) }
function Status-Like($w, $like) { Wait-For { $s = [U]::Status($w); if ($s -like $like) { $s } } 8 }
function Tabs($d) { [regex]::Matches([string](Get-Content "$d\session.xml" -Raw), '<File ').Count }
function Dark($d) { [regex]::Match([string](Get-Content "$d\config.xml" -Raw), 'name="DarkMode" enable="(\w+)"').Groups[1].Value }
function Copies($d, $n) { @(Get-ChildItem "$d\copies$n" -Directory -ErrorAction SilentlyContinue | Where-Object Name -match '^\d{8}-\d{6}$') }
function Close-Npp($p) { [void][U]::PostMessage((Window $p), 0x10, 0, 0); if (-not $p.WaitForExit(10000)) { Stop-Process -Id $p.Id -Force; "  FAIL  did not close"; $script:bad++ } }
function Kill-Npp($p) { Stop-Process -Id $p.Id -Force; [void]$p.WaitForExit(5000) }
function Blank($f) { [IO.File]::WriteAllBytes($f, [byte[]]::new([Math]::Max(1, (Get-Item -LiteralPath $f).Length))) }

if ($Part -in 0, 1) {
"baseline: Notepad++ without the plugin"
$d = New-Copy 'plain' $false; $p = Start-Npp $d; $w = Window $p; Start-Sleep 1
[U]::Open($w, "$d\b.txt"); Start-Sleep 4; Kill-Npp $p
"  INFO  opened a 3rd file, then killed: session.xml has $(Tabs $d) tabs"

"with the plugin"
$d = New-Copy 'guard'; $p = Start-Npp $d; $w = Window $p
$s = Status-Like $w 'Protected*'; Check 'status shows Protected with both folders' ($s -and ($s.ToCharArray() -eq [char]0x2713).Count -eq 2) ([U]::Status($w))
Check 'listed in the Plugins menu as XW SessionGuard' ([U]::HasPlugin($w, 'XW SessionGuard')) ''
Check 'copies made in both folders' ((Copies $d 1).Count -ge 1 -and (Copies $d 2).Count -ge 1) "$((Copies $d 1).Count)/$((Copies $d 2).Count)"
[U]::Open($w, "$d\b.txt")
Check 'opening a file updates the tab list within seconds' (Wait-For { (Tabs $d) -eq 3 } 6) "tabs=$(Tabs $d)"
$good = Wait-For { Copies $d 1 | Where-Object { (Get-Content "$($_.FullName)\info.txt" -Raw) -like 'tabs=3*' } } 6
Check 'the 3-tab state was copied' $good ''
Kill-Npp $p
Check 'tab list intact after a hard kill' ((Tabs $d) -eq 3) "tabs=$(Tabs $d)"

"crash that blanks the tab list, the settings and the unsaved note"
Blank "$d\session.xml"; Blank "$d\config.xml"; Get-ChildItem "$d\backup" | ForEach-Object { Blank $_.FullName }; Remove-Item "$d\session.xml.inCaseOfCorruption.bak" -ErrorAction SilentlyContinue
$p = Start-Npp $d; $old = $p.Id; $g = Dialog $p
Check 'offers to restore tabs and settings' ($g -and [U]::Text($g) -like '*open tabs and settings were lost*3 tabs*') $(if ($g) { [U]::Text($g) })
if ($g) { Click $g 6 }
$p = Wait-For { Find-Npp $d $old } 15; Check 'Notepad++ restarts by itself' $p ''
$w = Window $p; [void](Status-Like $w 'Protected*'); Close-Npp $p
Check 'tabs are back after restore and a normal exit' ((Tabs $d) -eq 3) "tabs=$(Tabs $d)"
Check 'dark mode is back' ((Dark $d) -eq 'yes') (Dark $d)
Check 'unsaved note text is back' ((Get-ChildItem "$d\backup" | Get-Content -Raw) -match 'my unsaved note') ''

"saying No to a restore"
Blank "$d\session.xml"; Remove-Item "$d\session.xml.inCaseOfCorruption.bak" -ErrorAction SilentlyContinue
$p = Start-Npp $d; $g = Dialog $p; Check 'offers to restore tabs only' ($g -and [U]::Text($g) -like '*Your open tabs were lost*') $(if ($g) { [U]::Text($g) })
if ($g) { Click $g 7 }; $w = Window $p; [void](Status-Like $w 'Protected*'); Close-Npp $p
$p = Start-Npp $d; $w = Window $p; [void](Status-Like $w 'Protected*'); Check 'does not ask again' (-not (Dialog $p 1)) ''
Close-Npp $p
Check 'older copies with tabs are kept' (Copies $d 1 | Where-Object { (Get-Content "$($_.FullName)\info.txt" -Raw) -like 'tabs=3*' }) ''

"a backup folder that cannot be written"
Set-Json $d @("$d\copies1", "$d\a.txt\nope")
$p = Start-Npp $d; $w = Window $p; $s = Status-Like $w '*PARTLY*'; Check 'status shows the failure' $s ([U]::Status($w)); Close-Npp $p
"closing every tab on purpose, and choosing folders automatically"
$d = New-Copy 'closed'; Remove-Item "$d\plugins\Config\SessionGuard.json"
(Get-Content "$d\session.xml" -Raw) -replace 'filename="new 1" backupFilePath="[^"]*"', "filename=`"$d\b.txt`" backupFilePath=`"`"" | Set-Content "$d\session.xml"
# keep this run off the real second drive: check the plugin's choice, then point it at the test folder
$p = Start-Npp $d; $j = Wait-For { if (Test-Path "$d\plugins\Config\SessionGuard.json") { Get-Content "$d\plugins\Config\SessionGuard.json" -Raw | ConvertFrom-Json } }; Kill-Npp $p
"  INFO  chosen: $($j.folders -join '  ')"
Check 'first folder is beside the Notepad++ settings' ($j.folders[0] -eq "$d\plugins\Config\SessionGuard" -and $j.maxCopies -eq 100) "$j"
Set-Json $d @("$d\copies1")
$p = Start-Npp $d; $w = Window $p; [void](Status-Like $w 'Protected*'); $n = Tabs $d; Click $w 41004
Check 'closing all tabs is recorded' ($n -eq 2 -and (Wait-For { (Tabs $d) -eq 0 } 6)) "before=$n after=$(Tabs $d)"; [void](Wait-For { Copies $d 1 | Where-Object { (Get-Content "$($_.FullName)\info.txt" -Raw) -like 'tabs=0*' } } 6)
Close-Npp $p; $p = Start-Npp $d; $w = Window $p; [void](Status-Like $w 'Protected*'); Check 'no false alarm afterwards' (-not (Dialog $p 1)) ''; Close-Npp $p
}
if ($Part -in 0, 2) {
"folders and limit from the JSON file"
$tick = [string][char]0x2713; $cross = [string][char]0x2717
$d = New-Copy 'json'; $json = "$d\plugins\Config\SessionGuard.json"
Set-Json $d @(1..5 | ForEach-Object { "$d\copies$_" }) 3
$p = Start-Npp $d; $w = Window $p
Check 'five folders give five check marks' (Status-Like $w "Protected*$($tick * 5)") ([U]::Status($w))
$m = [U]::FolderMenu($w); Check 'the dropdown lists all five folders' ($m.Count -eq 5 -and $m[4] -like "*$d\copies5") ($m -join ' ; ')
$first = (Copies $d 1)[0].Name
foreach ($f in 'b', 'c', 'd', 'e') { Set-Content "$d\$f.txt" $f; $was = (Copies $d 1)[-1].Name; [U]::Open($w, "$d\$f.txt"); [void](Wait-For { $n = Copies $d 1; $n.Count -and $n[-1].Name -ne $was } 8) }
Start-Sleep -Milliseconds 300
$c = Copies $d 1; Check 'limit of 3: the oldest copies are deleted' ($c.Count -eq 3 -and $c.Name -notcontains $first -and (Get-Content "$($c[-1].FullName)\info.txt" -Raw) -like 'tabs=6*') "count=$($c.Count)"
$newest = $c[-1].Name; (Get-Item $json).LastWriteTime = Get-Date; Start-Sleep -Milliseconds 2500
Check 'no new copy when nothing changed' ((Copies $d 1)[-1].Name -eq $newest) "$((Copies $d 1)[-1].Name) / $newest"
Set-Content $json "{ `"folders`": [ `"$d\copies1`", `"$d\new\temp`", ], `"maxCopies`": 3 }"      # single backslashes, trailing comma
Check 'an edit applies without a restart, single backslashes work' ((Status-Like $w "Protected*$([char]0xB7) $($tick * 2)") -and (Wait-For { Test-Path "$d\new\temp\README.txt" } 5)) ([U]::Status($w))
Set-Json $d @("$d\copies1", "$d\a.txt\nope", "$d\copies3") 3
Check 'a failing folder shows a cross in its place' (Status-Like $w "*PARTLY*$tick$cross$tick") ([U]::Status($w))
Set-Content $json '{ "folders": [ "unfinished'; Check 'a mistake in the file is shown' (Status-Like $w '*settings have a mistake*') ([U]::Status($w))
Set-Json $d @("$d\copies1") 3; Check 'and clears once corrected' (Status-Like $w "Protected*$([char]0xB7) $tick") ([U]::Status($w))
Close-Npp $p
$d2 = $d; $d = New-Copy 'empty'; Remove-Item "$d\backup\*"; $json = "$d\plugins\Config\SessionGuard.json"; Set-Json $d @("$d\copies1") 2
(Get-Content "$d\session.xml" -Raw) -replace '<File [^>]*filename="new 1"[^>]*/>', '' | Set-Content "$d\session.xml"
$p = Start-Npp $d; $w = Window $p; [void](Status-Like $w 'Protected*'); Click $w 41004; [void](Wait-For { (Copies $d 1).Count -eq 2 } 8)
foreach ($k in 1, 2) { $was = (Copies $d 1)[-1].Name; Set-Content "$d\backup\extra$k" $k; (Get-Item $json).LastWriteTime = Get-Date; [void](Wait-For { (Copies $d 1)[-1].Name -ne $was } 6); Start-Sleep -Milliseconds 300 }
$i = Copies $d 1 | ForEach-Object { (Get-Content "$($_.FullName)\info.txt" -Raw).Split(' ')[0] }
Check 'the last copy with tabs outlives newer empty ones' ("$i" -eq 'tabs=1 tabs=0' -and (Test-Path "$((Copies $d 1)[-1].FullName)\notes\extra2")) "$i"; Close-Npp $p; $d = $d2
@{ folders = @("$d\beside") } | ConvertTo-Json | Set-Content "$d\plugins\SessionGuard\SessionGuard.json"
$p = Start-Npp $d; $w = Window $p; [void](Status-Like $w 'Protected*'); Check 'a JSON file beside the DLL wins' (Test-Path "$d\beside\README.txt") ''; Close-Npp $p

"status colours in both themes"
Add-Type -AssemblyName System.Drawing
foreach ($c in @('dark', 'yes', 'good'), @('dark', 'yes', 'bad'), @('light', 'no', 'good'), @('light', 'no', 'bad')) {
  $name = "$($c[0])-$($c[2])"; $d = New-Copy $name
  (Get-Content "$d\config.xml" -Raw) -replace 'name="DarkMode" enable="\w+"', "name=`"DarkMode`" enable=`"$($c[1])`"" | Set-Content "$d\config.xml"
  if ($c[2] -eq 'bad') { Set-Json $d @("$d\copies1", "$d\a.txt\nope") }
  $p = Start-Npp $d; $w = Window $p; [void](Status-Like $w $(if ($c[2] -eq 'bad') { '*PARTLY*' } else { 'Protected ??:*' })); [void](Status-Like $w '*:*'); Start-Sleep -Milliseconds 300
  $q = New-Object U+R; [void][U]::GetWindowRect($w, [ref]$q); $b = New-Object Drawing.Bitmap ($q.r - $q.l), ($q.b - $q.t); $g = [Drawing.Graphics]::FromImage($b); $h = $g.GetHdc(); [void][U]::PrintWindow($w, $h, 2); $g.ReleaseHdc($h)
  $n = @{ good = 0; bad = 0 }   # menu bar only. Uncoloured text measures 0 green and up to 67 salmon (font smoothing, warning sign)
  for ($y = 30; $y -lt 51; $y++) { for ($x = 640; $x -lt $b.Width - 8; $x++) { $k = $b.GetPixel($x, $y); if ($k.G - $k.R -gt 35 -and $k.G - $k.B -gt 10) { $n.good++ }; if ($k.R - $k.G -gt 70 -and $k.B -ge $k.G - 25) { $n.bad++ } } }
  $b.Save("$Work\$name.png"); $other = if ($c[2] -eq 'good') { 'bad' } else { 'good' }
  Check "$name text is $(if ($c[2] -eq 'good') { 'green' } else { 'salmon' })" ($n[$c[2]] -gt @{ good = 45; bad = 150 }[$c[2]] -and $n[$c[2]] -gt 4 * $n[$other]) "green=$($n.good) salmon=$($n.bad)"; "  INFO  green=$($n.good) salmon=$($n.bad)"
  Close-Npp $p
}
}
if ($Part -in 0, 3) {
"tab changes that Notepad++ does not announce (the timer is at 5 minutes, so it cannot be what saves them)"
$d = New-Copy 'tabs'; $new = [version](Get-Item "$d\notepad++.exe").VersionInfo.FileVersion
(Get-Content "$d\session.xml" -Raw) -replace 'filename="new 1" backupFilePath="[^"]*"', "filename=`"$d\b.txt`" backupFilePath=`"`"" | Set-Content "$d\session.xml"
function Sig { $x = [string](Get-Content "$d\session.xml" -Raw); if ($x -match '</NotepadPlus>') { [regex]::Matches($x, '(?<=[\\"])[^\\"]+(?=" backupFilePath)|(tabColourId|tabPinned)="[^"]*"').Value -join ' ' } }
$p = Start-Npp $d; $w = Window $p; [void](Status-Like $w 'Protected ??:*'); Start-Sleep 2
function Saved($name, [scriptblock]$do) {
  $was = Sig; & $do; $t = [Diagnostics.Stopwatch]::StartNew(); $now = Wait-For { $n = Sig; if ($n -and $n -ne $was) { $n } } 6
  Check "$name is saved in seconds" $now "still: $was"; if ($now) { "  INFO  {0:n1} s: {1}" -f $t.Elapsed.TotalSeconds, $now }; Start-Sleep 2 }
Saved 'moving a tab forward or back' { Click $w 44099; Click $w 44098 }
Saved 'dragging a tab' { $script:moved = $false; foreach ($i in 1..5) { if ([U]::DragTab($w)) { $script:moved = $true; break }; Start-Sleep -Milliseconds 200 } }
Check 'the simulated drag moved the tab' $script:moved ''
if ($new -ge '8.7') { Saved 'moving a tab to the start' { Click $w 10005 }; Saved 'moving a tab to the end' { Click $w 10006 } }
if ($new -ge '8.6') { Saved 'colouring a tab' { Click $w 44112 } }
if ($new -ge '8.8') { Saved 'pinning a tab' { Click $w 44048 } }
Click $w 41001; Start-Sleep -Milliseconds 700
foreach ($c in 'typed'.ToCharArray()) { [void][U]::PostMessage([U]::Child($w, 'Scintilla'), 0x102, [int]$c, 1) }
Check 'text typed in a new tab is copied' (Wait-For { Get-ChildItem "$d\copies1\*\notes\*" -File -ErrorAction SilentlyContinue | Where-Object { [string](Get-Content -LiteralPath $_.FullName -Raw) -like '*typed*' } } 20) ''

"About"
$v = (Get-Item $Dll).VersionInfo.FileVersion; $id = [U]::Command($w, 'About')
Check 'the menu shows the version' ($id -and [U]::Command($w, "About (version $v)") -eq $id) "file version $v"
if ($id) { Click $w $id; $g = Dialog $p; $t = if ($g) { [U]::Text($g) }; Check 'About shows the version and the project page' ($t -like "*XW SessionGuard $v (*https://github.com/yonixw/npp-session-guard*") $t; "  INFO  $t"; if ($g) { Click $g 7 } }
Start-Sleep 1; Kill-Npp $p
}
if ($script:bad) { "RESULT: $($script:bad) FAILED"; exit 1 } else { 'RESULT: all passed' }
