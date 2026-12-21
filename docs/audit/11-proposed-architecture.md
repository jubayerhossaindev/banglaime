# 11 — Proposed Architecture

> **Archive নোট (২২ ডিসেম্বর ২০২৬):** এই নথি ১৪ ডিসেম্বর ২০২৬-এর audit snapshot। তখনকার tree-তে থাকা legacy প্রকল্প ও নামের উল্লেখ ঐতিহাসিক evidence হিসেবে রাখা হয়েছে; বর্তমান পণ্য **Suborno IME**, এবং এই উল্লেখগুলো বর্তমান architecture, কোডের উৎস বা attribution-এর দাবি নয়। নির্দিষ্ট file path/script নাম যাচাইযোগ্যতার জন্য অপরিবর্তিত; বাধ্যতামূলক license/attribution নথি এই হালনাগাদে ছোঁয়া হয়নি।

## Selected: modular monolith + ports/adapters at seams

```text
Win32 host ─┐
            ├── portable C++23 engine
Windows TSF ┘
       │
       ├── Windows Registry/settings + registered-message adapter
       └── filesystem assets (dictionary/layout/font)

Inno Setup packages the host, TSF DLL and versioned runtime assets.
Legacy VB.NET and old legacy TSF sources stay isolated until retirement/migration is proven.
```

### Dependency rules

1. Engine includes only standard C++ headers and public engine headers; no `windows.h`, COM, Registry, file dialog or UI dependency.
2. TSF adapter owns `ITf*`, COM lifetime, key/edit-session and registration behavior. It calls engine public API.
3. Host owns Win32 UI and settings/controller behavior; do not make it compile TSF implementation sources just to reuse internal globals.
4. Windows configuration/asset adapters own Registry, paths and cross-process notifications. Expose a narrow typed interface to UI/TSF.
5. Installer and tests consume targets/artifacts; they do not compile duplicate engine implementations.
6. Existing CLSID/profile GUIDs, product AppId, user settings paths, layouts, shortcuts and text output remain compatibility contracts.

## Native / managed boundary

Current product already has native `Suborno.exe`; it is the default UI recommendation and avoids a managed runtime. If legacy VB-only functionality is required, reimplement feature-by-feature first. If retained, use a separate SDK-style VB WinForms app targeting supported `net10.0-windows` LTS; keep UI/resource model separate and expose native calls only via documented C ABI/P/Invoke or Windows messages. TSF DLL remains OS-loaded COM server; do not expose engine C++ classes as a COM automation API.

## Deliberately excluded

No microservices, runtime layout plugins, C++ modules, C++/CLI bridge, duplicate CMake/MSBuild native graph, or mandatory dependency manager. These add compatibility/supply-chain costs without an evidenced requirement.

