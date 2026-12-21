# Suborno IME: Audit সূচি (archive snapshot)

> **Archive নোট (২২ ডিসেম্বর ২০২৬):** এই নথি ১৪ ডিসেম্বর ২০২৬-এর audit snapshot। তখনকার tree-তে থাকা legacy প্রকল্প ও নামের উল্লেখ ঐতিহাসিক evidence হিসেবে রাখা হয়েছে; বর্তমান পণ্য **Suborno IME**, এবং এই উল্লেখগুলো বর্তমান architecture, কোডের উৎস বা attribution-এর দাবি নয়। নির্দিষ্ট file path/script নাম যাচাইযোগ্যতার জন্য অপরিবর্তিত; বাধ্যতামূলক license/attribution নথি এই হালনাগাদে ছোঁয়া হয়নি।

**Audit তারিখ:** ১৪ ডিসেম্বর ২০২৬  
**Scope:** তখনকার checkout-এর tracked ও untracked source/configuration, build graph, resource/runtime references এবং available test evidence।  
**Status:** এটি তখনকার source tree-এর evidence-based audit; Windows host-এ না চালানো ফলাফলকে *Not Verified* বলা হয়েছে।

## প্রতিবেদন

1. [Project overview](01-project-overview.md)
2. [Folder structure audit](02-folder-structure-audit.md)
3. [Architecture review](03-architecture-review.md)
4. [Technology stack review](04-technology-stack-review.md)
5. [Build system audit](05-build-system-audit.md)
6. [Dependency audit](06-dependency-audit.md)
7. [Code quality audit](07-code-quality-audit.md)
8. [Performance audit](08-performance-audit.md)
9. [Security and reliability audit](09-security-reliability-audit.md)
10. [Testing and tooling audit](10-testing-and-tooling-audit.md)
11. [Proposed architecture](11-proposed-architecture.md)
12. [Proposed folder structure](12-proposed-folder-structure.md)
13. [Implementation roadmap](13-implementation-roadmap.md)
14. [Final audit report](FINAL-AUDIT-REPORT.md)

## Evidence convention

- **Verified:** file/reference was inspected or command output was observed.
- **Not Verified:** requires Windows/MSVC/SDK/runtime access, unavailable in this Linux environment.
- Finding priority: **P0** release blocker, **P1** high risk, **P2** maintainability/quality, **P3** optional.
- Audit is not a security certification, full manual line-by-line review, or guarantee that unbuilt legacy projects work.

