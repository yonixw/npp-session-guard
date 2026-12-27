// The small part of the Notepad++ plugin interface this plugin uses.
// Values from Notepad++ v8.9.9.1: Notepad_plus_msgs.h, PluginInterface.h, resource.h
#pragma once
#include <windows.h>

struct NppData { HWND npp; HWND sci1; HWND sci2; };
struct ShortcutKey { bool ctrl, alt, shift; UCHAR key; };
struct FuncItem { wchar_t name[64]; void(__cdecl* fn)(); int cmdID; bool checked; ShortcutKey* key; };
struct SCNotification { NMHDR nmhdr; /* more fields follow, unused here */ };

#define NPPMSG (WM_USER + 1000)
#define NPPM_GETMENUHANDLE (NPPMSG + 25)
#define NPPMAINMENU 1
#define NPPM_GETPLUGINSCONFIGDIR (NPPMSG + 46)
#define NPPM_DOOPEN (NPPMSG + 77)
#define NPPM_ALLOCATECMDID (NPPMSG + 81)
#define NPPM_GETNPPSETTINGSDIRPATH (NPPMSG + 119)
// Internal message Notepad++'s own autosave uses to write session.xml.
// Same value from v7.8.4 to v8.9.9.1.
#define NPPM_INTERNAL_SAVECURRENTSESSION (WM_USER + 39)

#define NPPN_READY 1001
#define NPPN_FILEOPENED 1004
#define NPPN_FILECLOSED 1005
#define NPPN_FILESAVED 1008
#define NPPN_DOCORDERCHANGED 1017
#define NPPN_BEFORESHUTDOWN 1019
#define NPPN_CANCELSHUTDOWN 1020
#define NPPN_FILERENAMED 1023

// Tab changes that plugins are not told about. Same values in every version that has the feature, up to v8.9.9.1.
#define IDM_VIEW_TAB_COLOUR_NONE 44110         // menuCmdID.h
#define IDM_VIEW_TAB_COLOUR_5 44115
#define IDM_VIEW_GOTO_START 10005
#define IDM_VIEW_GOTO_END 10006
#define NPP_TABDROPPED (0U - 550U - 10U)       // TabBar.h: TCN_FIRST - 10, and so on
#define NPP_TABDROPPEDOUTSIDE (0U - 550U - 11U)
#define NPP_TABPINNED (0U - 550U - 16U)
