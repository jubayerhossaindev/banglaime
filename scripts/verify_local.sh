#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Jubayer Hossain
# SPDX-License-Identifier: GPL-3.0-or-later
# Suborno IME local pre-push verification gate.
#
# Purpose: catch on this Linux machine the failures that previously only
# surfaced in Windows CI after a push (MSVC-only type errors, C4456
# shadowing under /WX, clang-format drift). Run before every push:
#
#   bash scripts/verify_local.sh
#
# It is wired as the lefthook pre-push hook (see lefthook.yml); install
# once per clone with `lefthook install`.
#
# Stages (every stage always runs; a missing tool is BLOCKED, never a
# silent skip, and BLOCKED fails the gate like FAIL):
#   1. format     clang-format --dry-run --Werror on every own
#                 .cpp/.h/.hpp under src, apps, tests, benchmarks
#                 (tests/upstream_reference excluded, as in CI).
#   2. linux      CMake/Ninja Release build with g++ + full CTest.
#   3. tidy       clang-tidy on portable sources, same selection and
#                 warning-as-failure rule as CI static-analysis.
#   4. clang-cl   Windows-target compile of every src+apps+tools .cpp with
#                 clang-cl (/W4 /WX /permissive-) against the xwin
#                 MSVC CRT + Windows SDK splat. This is the closest
#                 local approximation of the MSVC CI job; it is a
#                 compile check only, not a link or a typing test.
#   6. pwsh       AST parse + PSScriptAnalyzer (Error) on scripts/**/*.ps1.
#   5. mingw      MinGW-w64 cross-compile of the same sources when
#                 x86_64-w64-mingw32-g++ is installed; BLOCKED when
#                 it is not. When ~/workspace/tools/mingw/{shim,
#                 casefix} exist they are added to the include path:
#                 MinGW headers are lowercase-only (UIAutomation.h
#                 needs a case-fix symlink on a case-sensitive FS)
#                 and ctffunc.h is absent from MinGW-w64, so the
#                 shim supplies its TF_IPPMF_* constants plus the
#                 TSF interfaces/constants MinGW-w64 headers lack
#                 (ITfTextInputProcessorEx, ITfLangBarItemButton,
#                 GUID_TFCAT_TIPCAP_*, TF_IPP_FLAG_*, TF_SFT_*).
#                 The shim is compile-check only: declarations with
#                 SDK signatures, never shipped or linked. Without
#                 the shim those TSF units FAIL this stage even
#                 though clang-cl + SDK pass; that is a MinGW header
#                 gap, not a code error.
#
# Environment overrides:
#   SUBORNO_XWIN_SDK            xwin splat root
#                               (default: ~/workspace/tools/xwin-sdk)
#   SUBORNO_CLANG_CL            clang-cl binary (default: first of
#                               clang-cl, clang-cl-23 on PATH /usr/bin)
#   SUBORNO_VERIFY_BUILD_DIR    Linux build dir
#                               (default: <repo>/build/verify-local)
#   SUBORNO_MINGW_AUX_DIR       MinGW shim/casefix parent
#                               (default: ~/workspace/tools/mingw)
#   SUBORNO_VERIFY_ALLOW_BLOCKED=1
#                               Downgrade BLOCKED stages to a loud
#                               warning instead of a gate failure.
#                               For machines that genuinely lack a
#                               tool; the summary still prints BLOCKED
#                               so nobody mistakes it for a pass.
#
# Exit status: 0 only when every stage PASSes (or is BLOCKED with the
# explicit allow-blocked override above); nonzero otherwise.

# Stage functions are invoked indirectly by name through run_stage, which
# the linter cannot see; SC2329 ("never invoked") is a false positive here.
# shellcheck disable=SC2329
set -u

repo_root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
cd "${repo_root}" || exit 1

# Prefer the pinned local tool bundle when present (clang-format/tidy
# versions then match CI); harmless when the directory does not exist.
if [ -d "${HOME}/workspace/tools/bin" ]; then
  PATH="${HOME}/workspace/tools/bin:${PATH}"
  export PATH
fi

xwin_sdk="${SUBORNO_XWIN_SDK:-${HOME}/workspace/tools/xwin-sdk}"
build_dir="${SUBORNO_VERIFY_BUILD_DIR:-${repo_root}/build/verify-local}"
allow_blocked="${SUBORNO_VERIFY_ALLOW_BLOCKED:-0}"
jobs="$(nproc 2>/dev/null || printf '2')"

work_dir="$(mktemp -d "${TMPDIR:-/tmp}/suborno-verify.XXXXXX")"
# Only the main invocation owns (and cleans) the work dir. The hidden
# --win-compile-one child mode reuses the parent's work dir via the
# environment and must never delete it.
if [ "${1:-}" != "--win-compile-one" ]; then
  trap 'rm -rf "${work_dir}"' EXIT
fi

declare -a stage_names=()
declare -a stage_results=()
declare -a stage_seconds=()

record() {
  stage_names+=("$1")
  stage_results+=("$2")
  stage_seconds+=("$3")
}

# run_stage <name> <function>: times the stage, prints a banner, and
# records PASS / FAIL / BLOCKED from the function's exit code
# (0 = PASS, 3 = BLOCKED, anything else = FAIL).
run_stage() {
  local name="$1" fn="$2" start rc result
  printf '\n=== [%s] ===\n' "${name}"
  start="${SECONDS}"
  "${fn}"
  rc=$?
  case "${rc}" in
    0) result="PASS" ;;
    3) result="BLOCKED" ;;
    *) result="FAIL" ;;
  esac
  record "${name}" "${result}" "$((SECONDS - start))"
  printf -- '--- [%s] %s (%ss)\n' "${name}" "${result}" "$((SECONDS - start))"
}

need_tool() {
  command -v "$1" >/dev/null 2>&1
}

# ---------------------------------------------------------------- format
stage_format() {
  need_tool clang-format || {
    printf 'BLOCKED: clang-format not found on PATH\n' >&2
    return 3
  }
  clang-format --version | head -n 1
  local -a files=()
  mapfile -d '' files < <(
    find src apps tests benchmarks tools \
      \( -name '*.cpp' -o -name '*.h' -o -name '*.hpp' \) \
      ! -path 'tests/upstream_reference/*' -print0
  )
  printf 'checking %d files\n' "${#files[@]}"
  if clang-format --dry-run --Werror "${files[@]}" \
      >"${work_dir}/format.log" 2>&1; then
    printf 'all %d files formatted\n' "${#files[@]}"
    return 0
  fi
  cat "${work_dir}/format.log"
  return 1
}

# ----------------------------------------------------------------- linux
stage_linux() {
  local tool
  for tool in cmake ninja g++; do
    need_tool "${tool}" || {
      printf 'BLOCKED: %s not found on PATH\n' "${tool}" >&2
      return 3
    }
  done
  cmake -S "${repo_root}" -B "${build_dir}" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_CXX_COMPILER=g++ \
    -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
    >"${work_dir}/cmake-configure.log" 2>&1 || {
    tail -n 40 "${work_dir}/cmake-configure.log"
    return 1
  }
  cmake --build "${build_dir}" --parallel "${jobs}" \
    >"${work_dir}/cmake-build.log" 2>&1 || {
    tail -n 60 "${work_dir}/cmake-build.log"
    return 1
  }
  printf 'build ok; running CTest\n'
  ctest --test-dir "${build_dir}" --output-on-failure \
    --parallel "${jobs}" 2>&1 | tail -n 15
  # PIPESTATUS[0] is ctest's own exit code, not tail's.
  [ "${PIPESTATUS[0]}" -eq 0 ]
}

# ------------------------------------------------------------------ tidy
stage_tidy() {
  need_tool clang-tidy || {
    printf 'BLOCKED: clang-tidy not found on PATH\n' >&2
    return 3
  }
  [ -f "${build_dir}/compile_commands.json" ] || {
    printf 'BLOCKED: %s/compile_commands.json missing (linux stage must run first)\n' \
      "${build_dir}" >&2
    return 3
  }
  clang-tidy --version | sed -n '2p'
  local -a roots=() sources=()
  local d
  for d in src/core src/application src/infrastructure apps/diagnostics tests tools; do
    [ -d "${d}" ] && roots+=("${d}")
  done
  mapfile -d '' sources < <(
    find "${roots[@]}" -name '*.cpp' \
      ! -path '*windows*' ! -path 'tests/upstream_reference/*' -print0
  )
  printf 'checking %d portable sources (parallel %s)\n' \
    "${#sources[@]}" "${jobs}"
  # Same source selection and warning-as-failure rule as CI, fanned out
  # per file because a serial run takes several minutes.
  printf '%s\0' "${sources[@]}" |
    xargs -0 -P "${jobs}" -n 1 \
      clang-tidy -p "${build_dir}" \
      --header-filter='(^|/)(src|apps|tests)/' \
      >"${work_dir}/tidy.log" 2>&1
  if grep -qE 'error:|warning:' "${work_dir}/tidy.log"; then
    grep -E 'error:|warning:' "${work_dir}/tidy.log" | head -n 40
    return 1
  fi
  printf 'no clang-tidy findings\n'
  return 0
}

# ------------------------------------------------- windows compile (both)
# Collect every header directory under src/apps once; both Windows
# stages compile each translation unit standalone (compile-only).
collect_win_inputs() {
  mapfile -d '' win_sources < <(
    find src apps tools -name '*.cpp' -print0 | sort -z
  )
  # Every directory under src/apps, not only header-bearing ones: some
  # headers use relative includes (Theme.h: "../core/common/Types.h")
  # that only resolve through a parent include dir such as src/core,
  # exactly as the CMake target_include_directories lists provide.
  mapfile -d '' win_include_dirs < <(
    find src apps tools -type d -print0 | sort -z
  )
}
declare -a win_sources=()
declare -a win_include_dirs=()

# compile_one_clang_cl <src>: invoked via xargs through this script's
# hidden --win-compile-one mode so it can run in parallel.
compile_one_clang_cl() {
  local src="$1" log
  log="${work_dir}/win/$(printf '%s' "$1" | tr '/' '_').log"
  local -a includes=()
  local d
  for d in "${win_include_dirs[@]}"; do
    includes+=("/I${d}")
  done
  # -Wshadow mirrors MSVC C4456 (declaration hides a previous local),
  # which clang-cl /W4 alone does not diagnose; CI caught it twice.
  if "${clang_cl}" /nologo /std:c++latest /W4 /WX /EHsc /permissive- -Wshadow \
      /utf-8 /c /DUNICODE /D_UNICODE /DNOMINMAX /D_WIN32_WINNT=0x0A00 \
      /external:W0 \
      /external:I"${xwin_sdk}/crt/include" \
      /external:I"${xwin_sdk}/sdk/include/ucrt" \
      /external:I"${xwin_sdk}/sdk/include/um" \
      /external:I"${xwin_sdk}/sdk/include/shared" \
      "${includes[@]}" \
      /Fo"${log%.log}.obj" "${src}" >"${log}" 2>&1; then
    printf 'OK   %s\n' "${src}"
    return 0
  fi
  printf 'FAIL %s\n' "${src}"
  return 1
}

clang_cl=""
find_clang_cl() {
  if [ -n "${SUBORNO_CLANG_CL:-}" ]; then
    clang_cl="${SUBORNO_CLANG_CL}"
  elif need_tool clang-cl; then
    clang_cl="$(command -v clang-cl)"
  elif need_tool clang-cl-23; then
    clang_cl="$(command -v clang-cl-23)"
  else
    return 1
  fi
  [ -x "${clang_cl}" ]
}

stage_clang_cl() {
  find_clang_cl || {
    printf 'BLOCKED: clang-cl not found (set SUBORNO_CLANG_CL)\n' >&2
    return 3
  }
  [ -d "${xwin_sdk}/sdk/include/um" ] || {
    printf 'BLOCKED: xwin SDK splat not found at %s (set SUBORNO_XWIN_SDK)\n' \
      "${xwin_sdk}" >&2
    return 3
  }
  "${clang_cl}" --version | head -n 1
  printf 'SDK: %s\n' "${xwin_sdk}"
  collect_win_inputs
  mkdir -p "${work_dir}/win"
  printf 'compiling %d translation units (parallel %s)\n' \
    "${#win_sources[@]}" "${jobs}"
  # Re-invoke this script per file so xargs can parallelise; the child
  # inherits the exported inputs below.
  export SUBORNO_VERIFY_WORK_DIR="${work_dir}"
  export SUBORNO_VERIFY_CLANG_CL="${clang_cl}"
  export SUBORNO_VERIFY_XWIN_SDK="${xwin_sdk}"
  printf '%s\0' "${win_include_dirs[@]}" >"${work_dir}/win-includes.bin"
  export SUBORNO_VERIFY_INCLUDES_FILE="${work_dir}/win-includes.bin"
  local rc=0
  printf '%s\0' "${win_sources[@]}" |
    xargs -0 -P "${jobs}" -n 1 \
      bash "${repo_root}/scripts/verify_local.sh" --win-compile-one || rc=1
  if [ "${rc}" -ne 0 ]; then
    local log
    for log in "${work_dir}"/win/*.log; do
      if [ -s "${log}" ]; then
        printf '\n--- %s\n' "$(basename "${log}")"
        head -n 40 "${log}"
      fi
    done
    return 1
  fi
  printf 'all %d translation units compiled for Windows target\n' \
    "${#win_sources[@]}"
  return 0
}

# ----------------------------------------------------------------- mingw
stage_mingw() {
  need_tool x86_64-w64-mingw32-g++ || {
    printf 'BLOCKED: x86_64-w64-mingw32-g++ not installed; MinGW cross-compile not verified\n' >&2
    return 3
  }
  x86_64-w64-mingw32-g++ --version | head -n 1
  collect_win_inputs
  mkdir -p "${work_dir}/mingw"
  local -a includes=()
  local d src obj fail=0
  # Optional MinGW header accommodations (see stage list above).
  local mingw_aux="${SUBORNO_MINGW_AUX_DIR:-${HOME}/workspace/tools/mingw}"
  for d in "${mingw_aux}/shim" "${mingw_aux}/casefix"; do
    if [ -d "${d}" ]; then
      includes+=("-I${d}")
      printf 'extra include: %s\n' "${d}"
    fi
  done
  for d in "${win_include_dirs[@]}"; do
    includes+=("-I${d}")
  done
  printf 'compiling %d translation units\n' "${#win_sources[@]}"
  for src in "${win_sources[@]}"; do
    obj="${work_dir}/mingw/$(printf '%s' "${src}" | tr '/' '_').o"
    if x86_64-w64-mingw32-g++ -std=c++23 -Wall -Wextra -Werror \
        -DUNICODE -D_UNICODE -DNOMINMAX -D_WIN32_WINNT=0x0A00 \
        "${includes[@]}" -c "${src}" -o "${obj}" \
        >"${obj%.o}.log" 2>&1; then
      printf 'OK   %s\n' "${src}"
    else
      printf 'FAIL %s\n' "${src}"
      head -n 40 "${obj%.o}.log"
      fail=1
    fi
  done
  return "${fail}"
}

# ------------------------------------------------------------------ pwsh
# PowerShell scripts only execute in Windows CI, so parse + analyze them
# locally: AST parse catches syntax errors, PSScriptAnalyzer (Error
# severity) catches real defects. Warning severity is reported in
# TECH-TOOLS but not gated: Write-Host is intentional CI logging.
stage_pwsh() {
  local pwsh_bin="${SUBORNO_PWSH:-}"
  if [ -z "${pwsh_bin}" ]; then
    if need_tool pwsh; then pwsh_bin="$(command -v pwsh)";
    elif [ -x "${HOME}/workspace/tools/pwsh/pwsh" ]; then pwsh_bin="${HOME}/workspace/tools/pwsh/pwsh"; fi
  fi
  if [ -z "${pwsh_bin}" ] || [ ! -x "${pwsh_bin}" ]; then
    printf 'BLOCKED: pwsh not installed (set SUBORNO_PWSH); PowerShell scripts not verified\n' >&2
    return 2
  fi
  "${pwsh_bin}" --version
  local modules="${SUBORNO_PWSH_MODULES:-${HOME}/workspace/tools/pwsh-modules}"
  # shellcheck disable=SC2016 # $vars below are PowerShell, not shell
  TMPDIR="${TMPDIR:-/tmp}" PSModulePath="${modules}" "${pwsh_bin}" -NoProfile -Command '
    $ErrorActionPreference = "Stop"
    $files = Get-ChildItem -Recurse -Filter *.ps1 -Path scripts
    foreach ($f in $files) {
      $t = $null; $e = $null
      [void][System.Management.Automation.Language.Parser]::ParseFile($f.FullName, [ref]$t, [ref]$e)
      if ($e) { $e | ForEach-Object { "PARSE FAIL $($f.Name): $($_.Message)" }; exit 1 }
      "AST OK $($f.Name)"
    }
    if (Get-Module -ListAvailable PSScriptAnalyzer) {
      Import-Module PSScriptAnalyzer
      foreach ($f in $files) {
        $r = Invoke-ScriptAnalyzer -Path $f.FullName -Severity Error
        if ($r) { $r | Format-Table -AutoSize | Out-String | Write-Host; exit 1 }
        "PSSA-Error OK $($f.Name)"
      }
    } else {
      Write-Host "BLOCKED: PSScriptAnalyzer module not found"
      exit 2
    }'
}

# ------------------------------------------------------- child entrypoint
if [ "${1:-}" = "--win-compile-one" ]; then
  work_dir="${SUBORNO_VERIFY_WORK_DIR:?}"
  clang_cl="${SUBORNO_VERIFY_CLANG_CL:?}"
  xwin_sdk="${SUBORNO_VERIFY_XWIN_SDK:?}"
  mapfile -d '' win_include_dirs <"${SUBORNO_VERIFY_INCLUDES_FILE:?}"
  compile_one_clang_cl "$2"
  exit $?
fi

# ------------------------------------------------------------------- main
printf 'Suborno IME local verification gate\n'
printf 'repo: %s\n' "${repo_root}"
printf 'head: %s\n' "$(git rev-parse --short HEAD 2>/dev/null || printf 'unknown')"

# SUBORNO_VERIFY_ONLY=<stage> runs one stage for debugging; the result
# is explicitly PARTIAL and never a full-gate pass.
only="${SUBORNO_VERIFY_ONLY:-}"
run_one() {
  if [ -z "${only}" ] || [ "${only}" = "$1" ]; then
    run_stage "$1" "$2"
  fi
}
run_one "format" stage_format
run_one "linux-build-ctest" stage_linux
run_one "clang-tidy" stage_tidy
run_one "windows-clang-cl" stage_clang_cl
run_one "windows-mingw" stage_mingw
run_one "pwsh-scripts" stage_pwsh
if [ "${#stage_names[@]}" -eq 0 ]; then
  printf 'unknown SUBORNO_VERIFY_ONLY stage: %s\n' "${only}" >&2
  exit 2
fi

printf '\n=== summary ===\n'
gate_rc=0
for i in "${!stage_names[@]}"; do
  printf '%-20s %-8s %ss\n' \
    "${stage_names[$i]}" "${stage_results[$i]}" "${stage_seconds[$i]}"
  case "${stage_results[$i]}" in
    PASS) ;;
    BLOCKED)
      if [ "${allow_blocked}" = "1" ]; then
        printf '  ^ BLOCKED tolerated only because SUBORNO_VERIFY_ALLOW_BLOCKED=1\n'
      else
        gate_rc=1
      fi
      ;;
    *) gate_rc=1 ;;
  esac
done

if [ -n "${only}" ]; then
  printf 'GATE: PARTIAL (only stage "%s" ran; this is not a pre-push pass)\n' "${only}"
  exit "${gate_rc}"
fi
if [ "${gate_rc}" -eq 0 ]; then
  printf 'GATE: PASS (local checks only; real Windows typing still needs CI + PC proof)\n'
else
  printf 'GATE: FAIL — do not push until every stage passes\n' >&2
fi
exit "${gate_rc}"
