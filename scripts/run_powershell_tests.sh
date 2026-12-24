#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Suborno IME Authors
#
# Runs the PowerShell regression tests for the desktop typing E2E scripts.
# These tests need only PowerShell (not Windows UI apps), so they run on
# any host with `pwsh` installed. Set PWSH to select a specific binary.
set -euo pipefail

repo_root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"

pwsh_bin="${PWSH:-}"
if [ -z "$pwsh_bin" ]; then
  if command -v pwsh >/dev/null 2>&1; then
    pwsh_bin="$(command -v pwsh)"
  else
    printf '%s\n' "[ERROR] PowerShell (pwsh) is required to run tests/windows/*.ps1; set PWSH to its path." >&2
    exit 127
  fi
fi

# PowerShell writes its startup profile cache (StartupProfileData-*) under
# $HOME. Keep that out of the repository when HOME points at the checkout.
pwsh_home="$(mktemp -d)"
trap 'rm -rf "$pwsh_home"' EXIT

cd "$repo_root"
HOME="$pwsh_home" XDG_CONFIG_HOME="$pwsh_home/.config" "$pwsh_bin" -NoProfile -File tests/windows/test_layout_readiness.ps1
HOME="$pwsh_home" XDG_CONFIG_HOME="$pwsh_home/.config" "$pwsh_bin" -NoProfile -File tests/windows/test_settings_revision.ps1

printf '%s\n' "[PASS] PowerShell regression tests."
