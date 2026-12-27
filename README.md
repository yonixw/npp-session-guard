# Session Guard for Notepad++

Keeps your open tabs, unsaved notes and settings safe if the PC crashes.

Since v8.9.2 (tabs) and v8.9.3 (settings), Notepad++ no longer forces `session.xml` and `config.xml`
onto the disk after writing them, so a crash can leave them blank. This plugin:

- asks Windows to put those files on the disk as soon as it sees Notepad++ write them, and when Notepad++ closes;
- saves the tab list about 2 seconds after you open, close, save or rename a file, and every 5 minutes;
- keeps dated copies in two places: beside the Notepad++ settings, and on a second internal drive if there is one;
- offers to restore them if your tabs or settings come back blank.

The menu bar shows `Protected 14:32 · C ✓  E ✓` in green. If a copy fails it says `⚠ PARTLY PROTECTED` or
`⚠ NOT PROTECTED` in salmon. If the text is missing, the plugin is not running. Click it to back up now, restore an
earlier copy or open the backup folder.

## Build

    docker build -o dist .

## Install

Close Notepad++. Copy the `SessionGuard` folder from `dist/x86` (32-bit Notepad++) or `dist/x64` (64-bit)
into the `plugins` folder beside `notepad++.exe`. `? > Debug Info` shows which one you have.

## Settings

`plugins\Config\SessionGuard.ini` in the Notepad++ settings folder (usually `%APPDATA%\Notepad++`):
`Minutes`, and `Folder1` to `Folder9` for where copies go. Restart Notepad++ after a change.

It keeps the newest 40 copies, one per day for the last 30 days with copies, and always the newest 5 that contain tabs.

## Test

    pwsh tests/test.ps1 -Npp <folder with notepad++.exe> -Dll dist/x64/SessionGuard/SessionGuard.dll -Work <empty folder>

Uses throwaway copies of Notepad++. It simulates blank files and killed processes, not a real power cut.

## Limits

- A crash in the second or so before the plugin notices a write can still damage the live file. That is what the copies are for.
- "Remember current session for next launch" must be on in Notepad++; the menu bar warns if tabs are not being saved.
- It uses one internal Notepad++ message (`WM_USER + 39`), unchanged from v7.8.4 to December 2026.

GPL-3.0-or-later.
