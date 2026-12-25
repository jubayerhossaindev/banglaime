// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#pragma once

#include <windows.h>

#define SUBORNO_VERSION_MAJOR 1
#define SUBORNO_VERSION_MINOR 0
#define SUBORNO_VERSION_PATCH 8
#define SUBORNO_VERSION_STRING L"1.0.8.0"
#define SUBORNO_VERSION_SHORT L"1.0.8"

#define TEXTSERVICE_MODEL L"Apartment"
// LANGID decision (proven on the user's Windows 10 PC, 2026-12-23):
// the single Suborno profile is registered under Bangla (Bangladesh)
// 0x0845. Under English (United States) 0x0409 the profile activated,
// OPENCLOSE/ImmOpen were 1 and the foreground CLSID was Suborno, yet
// CUAS apps (Notepad/WordPad) never dispatched keys to the sink --
// manual TestKeyDown after EnableSystemKeystrokeFeed returned
// pfEaten=0 with no callback, while Explorer rename typed Bangla.
// Changing only the langid to 0x0845 made Notepad type Bangla with
// callback=true. The five Bangla layouts remain internal state, not
// Windows language profiles, and the US keyboard table stays the
// substitute layout for physical-key translation. No Bengali Windows
// language pack is installed; Windows may show a Bangla (Bangladesh)
// input entry for the profile, which uninstall removes. Stale 0x0409
// registrations from older builds are removed on upgrade/uninstall.
#define TEXTSERVICE_LANGID 0x0845
#define TEXTSERVICE_DESC L"Suborno IME"

#define SUBORNO_REG_KEY L"Software\\Suborno"
#define SUBORNO_SYNC_MSG_NAME L"SubornoIME_SettingsChanged"
// Message-only settings watcher window class (one per TSF thread).
// HWND_BROADCAST never reaches message-only windows, so
// SettingsStore::NotifySettingsChanged finds these windows by class
// with FindWindowExW(HWND_MESSAGE, ...) and PostMessages each one.
#define SUBORNO_SETTINGS_WATCHER_CLASS L"SubornoSettingsWatcherWindow"
#define SUBORNO_SINGLE_MUTEX L"Local\\SubornoIME_HostInstance"

#define CLSID_STRLEN 38

#define IDIS_SUBORNO 100
#define IDI_IME_MODE_ON 101
#define IDI_ICON_BORNO 102
#define IDI_ICON_AVRO 103
#define IDI_ICON_KHIPRO 104
#define IDI_ICON_JATIYO 105
#define IDI_ICON_PROBHAT 106

#define MENU_ITEM_LAYOUT_BORNO 2001
#define MENU_ITEM_LAYOUT_AVRO 2002
#define MENU_ITEM_LAYOUT_KHIPRO 2003
#define MENU_ITEM_LAYOUT_JATIYO 2004
#define MENU_ITEM_LAYOUT_PROBHAT 2005
#define MENU_ITEM_TOGGLE_IME 2006
#define MENU_ITEM_STYLE_TRAD 2007
#define MENU_ITEM_AUTOCORRECT 2008
#define MENU_ITEM_OPEN_HOST 2009
