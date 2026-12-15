# Build Verification

Environment: Linux, CMake 3.28.3, GCC 13.3.0.

| Check | Result |
|---|---|
| Core CMake configure | Passed |
| Core and diagnostics build | Passed |
| CTest | 4/4 passed |
| Benchmark build | Rerun after include correction |
| Workflow YAML parsing | 7/7 passed |
| Windows presets | Not available on this Linux host |
| Ninja, clang-format, clang-tidy, Inno Setup | Not installed |
