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
// LANGID decision (documented, not accidental): the single Suborno profile
// is registered under English (United States) 0x0409, not a Bengali LANGID,
// so no Bengali Windows language pack / language-list entry is required and
// the profile lives under the language users already have. The five Bangla
// layouts are internal state, not Windows language profiles. Consequence:
// when the current input language is not 0x0409, ActivateProfile with
// TF_IPPMF_DONTCARECURRENTINPUTLANGUAGE only marks deferred activation
// (see Globals.cpp); immediate activation is never claimed from that flag.
#define TEXTSERVICE_LANGID MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US)
#define TEXTSERVICE_DESC L"Suborno IME"

#define SUBORNO_REG_KEY L"Software\\Suborno"
#define SUBORNO_SYNC_MSG_NAME L"SubornoIME_SettingsChanged"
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
