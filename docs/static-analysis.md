# Static analysis tools

- Clang Static Analyzer: via CodeChecker / clang --analyze in CI.
- MSVC Code Analysis: build with /analyze on Windows CI.
- Flawfinder: flawfinder --error-level=4 src apps tests.
- CodeChecker: config in .codechecker.json.

## More tools (plan/config)

- IWYU: include-what-you-use with compile_commands.json.
- OSV-Scanner: osv-scanner scan source -r .
- REUSE: reuse lint (REUSE.toml + SPDX headers).
- GoogleTest/Mock: unit tests; Google Benchmark: benchmarks/.
- llvm-cov: coverage report in CI.
- Application Verifier + GFlags/PageHeap: Windows heap/debug checks on PC/CI.
- WinDbg: crash dump analysis. WPR/WPA/ETW: performance tracing.
- Accessibility Insights / Inspect: UI accessibility audit.
