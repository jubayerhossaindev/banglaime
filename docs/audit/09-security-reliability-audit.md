# 09 — Security & Reliability Audit

> **Archive নোট (২২ ডিসেম্বর ২০২৬):** এই নথি ১৪ ডিসেম্বর ২০২৬-এর audit snapshot। তখনকার tree-তে থাকা legacy প্রকল্প ও নামের উল্লেখ ঐতিহাসিক evidence হিসেবে রাখা হয়েছে; বর্তমান পণ্য **Suborno IME**, এবং এই উল্লেখগুলো বর্তমান architecture, কোডের উৎস বা attribution-এর দাবি নয়। নির্দিষ্ট file path/script নাম যাচাইযোগ্যতার জন্য অপরিবর্তিত; বাধ্যতামূলক license/attribution নথি এই হালনাগাদে ছোঁয়া হয়নি।

> This is a bounded architecture/reliability review, not a penetration test or security certification.

## Findings

| Priority | Evidence | Impact | Recommendation / status |
|---|---|---|---|
| P1 | Legacy `reg_bornoTSF.bat` self-elevates using `mshta` and copies/registers DLLs in `System32`/`SysWOW64`; `unreg_bornoTSF.bat` deletes machine/user dictionary/layout files. | Broad admin surface, difficult rollback, data-loss risk. | Retire only after legacy users have a supported migration; current Inno installer is the intended product path. |
| P1 | Legacy native registration and current Suborno TSF have separate identities and registration workflows. | Wrong DLL/profile cleanup can leave orphan registrations or break upgrades. | Treat CLSID, profile GUIDs, AppId and registry paths as compatibility contracts; add clean VM upgrade/rollback tests. |
| P1 | VB project references `libcpphonetic.dll`, absent from the source inventory; runtime loader uses `Assembly.LoadFrom`. | Missing/incompatible/unsigned binary can block the legacy UI. | Establish license/provenance, architecture and signature; otherwise do not ship the VB app. |
| P2 | `CMakePresets`/workflow resolve tools from runner or package feeds; actions use version tags; Inno Setup installed dynamically. | Builds may vary across time; supply-chain provenance weaker than pinned inputs. | Pin action SHAs, compiler/SDK/CMake/Inno versions; record artifact hashes and signing provenance. |
| P2 | Installer uses admin privileges and registers an in-process COM DLL; install/uninstall E2E exists but latest local diff has not run on Windows. | Incorrect rollback or partial registration affects user input service. | Keep least-scope installer behavior, verify returned HRESULTs, and run failure-injection/upgrade/uninstall tests on Windows. |
| P2 | `LICENSE` and `LICENSE.md` differ; bundled font has OFL file. | Incomplete/ambiguous notices can invalidate release compliance. | Reconcile license provenance and ship notices before release. |

## Not Verified

No Windows registry sandbox, COM fuzzing, static analyzer, code-signing verification, binary provenance audit, or full threat model was run. No vulnerability claim is made. Current CMake JSON parsing has malformed-input tests, but all asset/error paths need continued test coverage.

