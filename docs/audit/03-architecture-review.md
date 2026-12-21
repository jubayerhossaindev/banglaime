# 03 — Architecture Review

> **Archive নোট (২২ ডিসেম্বর ২০২৬):** এই নথি ১৪ ডিসেম্বর ২০২৬-এর audit snapshot। তখনকার tree-তে থাকা legacy প্রকল্প ও নামের উল্লেখ ঐতিহাসিক evidence হিসেবে রাখা হয়েছে; বর্তমান পণ্য **Suborno IME**, এবং এই উল্লেখগুলো বর্তমান architecture, কোডের উৎস বা attribution-এর দাবি নয়। নির্দিষ্ট file path/script নাম যাচাইযোগ্যতার জন্য অপরিবর্তিত; বাধ্যতামূলক license/attribution নথি এই হালনাগাদে ছোঁয়া হয়নি।

## বিকল্পের মূল্যায়ন

- **Modular Monolith — নির্বাচিত:** একই installer/product ও release process রেখে engine, TSF adapter, UI এবং tests-কে আলাদা build targets করা যায়। IME-এর deployment/use case-এর সঙ্গে মেলে।
- **Clean Architecture — selective:** engine-কে Windows headers/COM/Registry থেকে বিচ্ছিন্ন রাখুন; boundary-তে interfaces রাখুন, domain model-এ framework নয়।
- **Hexagonal — selective:** TSF key/session adapter ও config/asset ports engine-এর বাইরে। এখনকার engine ইতিমধ্যে portable, তাই নতুন adapter framework বানানো নয়।
- **Layered — dependency rule:** portable text engine → Windows platform adapter → app/package; dependency উল্টো দিকে নয়।
- **Component-based — internal only:** CMake targets ও typed interfaces হিসেবে উপকারী; runtime component ABI দরকার নেই।
- **Plugin architecture — প্রত্যাখ্যাত:** layout সংখ্যা সীমিত; runtime third-party plugin ABI, trust, versioning ও deployment burden-এর প্রয়োজন প্রমাণিত নয়।
- **Microservices — অপ্রাসঙ্গিক:** per-keystroke TSF input path-এর জন্য process/network boundary latency ও reliability কমাবে।

## বর্তমান সীমা

বর্তমান CMake codebase modular-এর দিকে: `suborno_engine`, `SubornoTSF`, `Suborno` targets। কিন্তু engine API `src/` include root-এ, app TSF private source/header ব্যবহার করে; legacy TSF/VB parallel implementation। Legacy solution ফাইল দুটি (`BornoTSF.slnx`, `BornoLite.sln`) আলাদা product graph।

## নির্বাচিত boundary

1. `engine`: pure C++23, Unicode/layout/composition; Win32-free.
2. `platform/windows/tsf`: TSF/COM lifecycle, sinks, profile/registration, Registry adapter.
3. `apps/suborno`: Win32 UI/controller; TSF-private implementation নয় এমন সীমিত integration interface.
4. `tests`: portable unit/golden, Windows TSF integration, packaging/E2E.
5. `legacy`: behavior parity ও Windows build confirm না হওয়া পর্যন্ত untouched legacy projects.

**Priority P1.** CLSID, profile GUID, product AppId, data paths ও keyboard behavior external compatibility contracts—refactor-এ অপরিবর্তিত রাখতে হবে।

