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
// LANGID decision (deliberate product compatibility choice, NOT a
// Microsoft-mandated recommendation): the single Suborno profile is
// registered under English (United States) 0x0409, not a Bengali LANGID
// (0x0845 Bangla (Bangladesh) / 0x0445 Bangla (India)). The intent is that
// no Bengali Windows language pack / language-list entry is needed, but
// that is a design assumption to validate, not a Microsoft-verified fact:
// 0x0409 vs 0x0845 still needs comparison for language-list integration,
// spelling association, default-TIP persistence, fresh-app activation and
// candidate/composition on Windows 10/11 (docs/PER_APP_ROOT_CAUSE.md).
// The five Bangla layouts are internal state, not Windows language
// profiles. Consequence:
// when the current input language is not 0x0409, ActivateProfile with
// TF_IPPMF_DONTCARECURRENTINPUTLANGUAGE only marks deferred activation
// (see Globals.cpp); immediate activation is never claimed from that flag.
// DIAGNOSTIC A/B ONLY (2026-12-23, user-approved, NOT a fix, do not merge):
// profile langid 0x0409 -> 0x0845 (Bangla (Bangladesh)) as the single
// variable vs the d70625c baseline, after the UIELEMENTENABLED category
// A/B changed nothing on the user PC. Product contract remains 0x0409
// unless this test proves the CUAS/HKL binding is the gate.
#define TEXTSERVICE_LANGID 0x0845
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
