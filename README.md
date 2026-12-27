# XW SessionGuard for Notepad++

Keeps your open tabs, unsaved notes and settings safe if the PC crashes.

## Install

Download the zip from [Releases](https://github.com/yonixw/npp-session-guard/releases/latest) that matches your
Notepad++, and unzip it. In Notepad++, `? > Debug Info` says 32-bit or 64-bit; use `x86` for 32-bit and `x64` for 64-bit.
Or [build it yourself](#build).

1. Close Notepad++.
2. Copy the `SessionGuard` folder into the `plugins` folder beside `notepad++.exe`. In PowerShell, with your own paths
   (Windows asks for admin rights, because Notepad++ is normally in Program Files):

   ```powershell
   Start-Process robocopy -Verb RunAs -ArgumentList '"C:\path\to\unzipped\SessionGuard" "C:\Program Files\Notepad++\plugins\SessionGuard" SessionGuard.dll'
   ```

   32-bit Notepad++ is usually in `C:\Program Files (x86)\Notepad++`.
3. Open Notepad++. Green text at the right end of the menu bar means it is working.

Good to know:

- The folder and the DLL must have the same name, or Notepad++ ignores the plugin:
  `plugins\SessionGuard\SessionGuard.dll`.
- To update, close Notepad++ and run the same command. To remove it, delete `plugins\SessionGuard`.
  Your settings and backups are stored elsewhere, so both leave them alone.
- To see which version you have, click the green text: the last line is `About (version ...)`.

## Settings

Click the green text, then `Settings`. This opens `SessionGuard.json`:

```json
{
    "folders": [
        "C:\\Users\\you\\AppData\\Roaming\\Notepad++\\plugins\\Config\\SessionGuard",
        "D:\\NppSessionGuard"
    ],
    "maxCopies": 100,
    "everyMinutes": 5
}
```

- `folders`: where copies go, as many as you like. The defaults are one beside your Notepad++ settings and one on a second
  internal drive, if there is one. Single backslashes work too.
- `maxCopies`: how many copies each folder keeps. When there is one too many, the oldest is deleted.
- `everyMinutes`: how often to check for changes, on top of saving whenever your tabs change.

Changes apply when you save the file. If it has a mistake, the menu bar says so and the previous folders stay in use.

The file is in `plugins\Config` in your Notepad++ settings folder (usually `%APPDATA%\Notepad++`), because the DLL's own
folder needs admin rights to edit. If you do put a `SessionGuard.json` beside the DLL, that one is used instead.

## Notepad++ versions

| Notepad++ | Checked how | Good to know |
|---|---|---|
| 8.9.9.1 | All tests, 32-bit and 64-bit | Does not force tabs or settings onto the disk. |
| 8.9.8, 8.9.8.1, 8.9.9 | Source code only | Same as 8.9.9.1. |
| 8.9.7 | All tests, 32-bit and 64-bit | Same as 8.9.9.1. |
| 8.9.3 to 8.9.6.4 | Source code of 8.9.3 only | Same as 8.9.9.1. |
| 8.9.2 | Source code only | Forces settings onto the disk, but not tabs. |
| 8.1.6 to 8.9.1 | Source code of some versions | Forces both onto the disk itself. The plugin adds the dated copies and the restore. |
| 7.8.4 to 8.1.5 | Source code of some versions | Does not force tabs or settings onto the disk. |

"Source code" means the internal numbers the plugin relies on are the same there, but it has not been run on that version.

In every version:

- Notepad++ writes most settings, such as dark mode, only when it closes. A setting you changed since you opened it is lost
  in a crash, and no plugin timer can help. Close Notepad++ once after changing settings you care about.
- Notepad++ does not save empty new tabs.

After updating Notepad++, check that the text in the menu bar is still green. If Notepad++ stops saving tabs when the plugin
asks, the text turns salmon.

## What it does

Since v8.9.2 (tabs) and v8.9.3 (settings), Notepad++ no longer forces `session.xml` and `config.xml`
onto the disk after writing them, so a crash can leave them blank. This plugin:

- asks Windows to put those files on the disk as soon as it sees Notepad++ write them, and when Notepad++ closes;
- saves the tab list about 2 seconds after you open, close, save, rename, move, pin or colour a tab, and every 5 minutes;
- keeps dated copies in every folder you choose;
- offers to restore them if your tabs or settings come back blank.

The menu bar shows `Protected 14:32 · ✓✓` in green, with one check mark per folder. If a copy fails, that folder's mark
becomes `✗` and the text turns salmon: `⚠ PARTLY PROTECTED` or `⚠ NOT PROTECTED`. If the text is missing, the plugin is not
running. Click it to back up now, restore an earlier copy, open any of the backup folders, change the settings or see the version.

A new copy is made only when your tabs, unsaved notes or settings change, not when you scroll. Notes that have not changed
share disk space with the previous copy (on NTFS drives). If none of the newest copies has any tabs, the last one that does
is kept in place of an older empty one.

## Build

    docker build -o dist .

This makes `dist/x86/SessionGuard` and `dist/x64/SessionGuard`. The version number is set at the top of the `Makefile`.

## Test

    pwsh tests/test.ps1 -Npp <folder with notepad++.exe> -Dll dist/x64/SessionGuard/SessionGuard.dll -Work <empty folder>

Uses throwaway copies of Notepad++. Add `-Part 1`, `2` or `3` to run one part; the parts can run at the same time. It simulates blank files and killed processes, not a real power cut.

## Limits

- A crash in the second or so before the plugin notices a write can still damage the live file. That is what the copies are for.
- "Remember current session for next launch" must be on in Notepad++; the menu bar warns if tabs are not being saved.
- It uses one internal Notepad++ message (`WM_USER + 39`), the same from v7.8.4 to v8.9.9.1. Pins, colours
  and dragged tabs are noticed through internal numbers too; if those ever change, the timer still saves them.

GPL-3.0-or-later.
