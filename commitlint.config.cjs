// SPDX-FileCopyrightText: 2026 Suborno IME Authors
// SPDX-License-Identifier: GPL-3.0-or-later
// Suborno IME commit-message gate (commitlint).
//
// Self-contained on purpose: no `extends`, so the check works with a bare
// `npx --yes @commitlint/cli --edit <file>` and never needs a package.json
// or node_modules in this C++23 repo. .gitlint enforces the same shape for
// contributors who prefer gitlint; keep the two files in sync.
//
// Expected shape:  type(optional-scope): short imperative subject
// Example:         ci(tidy): designated initializers everywhere in own code
module.exports = {
  rules: {
    "type-enum": [
      2,
      "always",
      [
        "feat",
        "fix",
        "docs",
        "style",
        "refactor",
        "perf",
        "test",
        "build",
        "ci",
        "chore",
        "revert",
      ],
    ],
    "type-case": [2, "always", "lower-case"],
    "type-empty": [2, "never"],
    "scope-case": [2, "always", "lower-case"],
    "subject-empty": [2, "never"],
    "subject-full-stop": [2, "never", "."],
    "header-max-length": [2, "always", 72],
    "body-leading-blank": [2, "always"],
    "body-max-line-length": [2, "always", 100],
    "footer-leading-blank": [2, "always"],
  },
};
