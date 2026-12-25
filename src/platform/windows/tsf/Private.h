// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#pragma once

// Common Windows/COM headers for the TSF translation units. The lean-and-mean
// and no-min/max switches must be set before windows.h is first seen, so they
// live here ahead of every include.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>

#include <combaseapi.h>
#include <ctffunc.h>
#include <ctfutb.h>
#include <intsafe.h>
#include <msctf.h>
#include <ole2.h>
#include <olectl.h>
#include <sal.h>
#include <strsafe.h>

#include <cassert>
#include <new>
