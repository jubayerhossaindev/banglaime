# 06 — Dependency Audit

## Native CMake product

`suborno_engine` source list external library link করে না; Windows TSF/app links Win32/COM system libraries। Khipro MIM ও dictionary runtime assets; Noto Bengali font OFL fileসহ। বর্তমান CMake product-এ package manager manifest নেই—dependency না থাকায় তৎক্ষণাৎ vcpkg/Conan চালু করা প্রয়োজন নয়।

## Legacy dependencies

- `layoutParsers/Common.h` ও `IMapping.h`-এ Boost.Regex include এবং `.vcxproj`-এ `$(BOOST_ROOT)` include directory আছে। Boost version/binary availability এই checkout থেকে pin করা নেই; legacy Windows build **Not Verified**।
- `BornoLite.vbproj` references `Resources\libcpphonetic.dll`; file inventory-তে DLL নেই, `MainUI.vb` runtime `Assembly.LoadFrom` করে। VB build/runtime এ dependency resolution **Not Verified** এবং সম্ভাব্য blocker.
- `My Project/Resources.resx` embeds images/layouts; `Resources/` VB app-এ যুক্ত। Remove/move করলে generated resource references break হতে পারে।
- `assets/entries/ac.json` এবং `assets/dictionaries/ac.json` একই SHA-256; old register batch first, new staging second path ব্যবহার করে।
- দুই Khipro MIM copy hash-identical; legacy `layoutParsers/khipro-port` বনাম canonical `assets/layouts`.
- `LICENSE` এবং `LICENSE.md` hash আলাদা। GPL notices ও font OFL attribution আছে; exact license text reconciliation legal owner-কে করতে হবে।

## সিদ্ধান্ত

এখন dependency manager install নয়। ভবিষ্যৎ third-party library হলে vcpkg manifest mode + exact builtin baseline, Windows/Linux configure tests ও license/SBOM update. Legacy Boost eliminate করার আগে old source parity/compile validate করুন। **Priority P1: missing DLL / unpinned Boost; P2: duplicate data.**

