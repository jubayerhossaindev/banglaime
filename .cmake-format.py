# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later
# cmakelang configuration for Suborno IME
with section("format"):
    line_width = 100
    tab_size = 2
    use_tabchars = False
    command_case = "unchanged"
    keyword_case = "unchanged"
    # Without this, cmake-format aligns a wrapped PROPERTIES value under
    # the opening parenthesis at a deep column, which cmake-lint then
    # rejects as C0307 (bad indentation). Wrapping the command instead
    # keeps formatter and linter in agreement and property lists readable.
    always_wrap = ["set_target_properties"]
with section("markup"):
    # Comments are hand-wrapped prose: SPDX/copyright headers, option
    # lists and rationale blocks. Reflowing them to line_width merges the
    # SPDX lines into the following text and collapses structured lists,
    # so the formatter must only lay out CMake code, never comment text.
    enable_markup = False
with section("lint"):
    # C0301 (line too long) duplicates the formatter's line_width = 100
    # for real CMake code, but also fires on lines the formatter must not
    # touch: the C++ embedded in bracket arguments in tests/CMakeLists.txt
    # (generated test_framework.h) and unbreakable paths/strings. Keep it
    # off; cmake-format --check is the line-width enforcement.
    # C0113 is not disabled: add_custom_* calls carry a COMMENT instead.
    disabled_codes = ["C0301"]
