# Supply-chain pinning ও OSV মূল্যায়ন

তারিখ: ২০২৬-১২-২৩। এই নথি GitHub Actions SHA pinning, Dependabot
configuration এবং OSV-Scanner যোগ করা উচিত কিনা — এই তিনটির প্রমাণভিত্তিক
মূল্যায়ন ও সিদ্ধান্ত লিপিবদ্ধ করে।

## ১. GitHub Actions SHA pinning — করা হয়েছে

আগে সব workflow-তে action গুলো mutable tag দিয়ে ডাকা হতো
(`actions/checkout@v7` ইত্যাদি)। Tag অন্য commit-এর দিকে সরিয়ে দেওয়া যায়,
তাই tag-ভিত্তিক reference immutable নয়। এখন প্রতিটি `uses:` full-length
(৪০ অক্ষরের) commit SHA দিয়ে pin করা, পাশে release version comment সহ,
যাতে মানুষ পড়তে পারে এবং Dependabot SHA ও comment দুটোই update করে
pull request খুলতে পারে।

Pin করা SHA গুলো অনুমান নয়: প্রতিটি বর্তমান tag `git ls-remote` দিয়ে
resolve করে সেই commit-ই বসানো হয়েছে, অর্থাৎ pin করার মুহূর্তে workflow
যে code চালাত, হুবহু সেই code-ই এখন চলবে — আচরণ বদলায়নি। Annotated
tag-এর ক্ষেত্রে dereferenced commit (`^{}`) নেওয়া হয়েছে।

| Action | আগের tag | Pin করা commit | Version comment |
| --- | --- | --- | --- |
| actions/checkout | v7 | `3d3c42e5aac5ba805825da76410c181273ba90b1` | v7.0.1 |
| actions/cache | v4 | `0057852bfaa89a56745cba8c7296529d2fc39830` | v4.3.0 |
| actions/upload-artifact | v7 | `cf430e030ddbb5b0abf93d22962f4752f3646cd9` | v7.0.2 |
| actions/download-artifact | v8 | `9000827ccba6bdab643e8b6fd33ac0654aef8333` | v8.0.2 |
| github/codeql-action (init/autobuild/analyze) | v4 | `536ab0cf61cdc964bbc218ac93b5274e7c297b2c` | v4.39.7 |
| ilammy/msvc-dev-cmd | v1 | `0b201ec74fa43914dc39ae48a89fd1d8cb592756` | v1.13.0 |
| KyleMayes/install-llvm-action | v2 | `ebc0426251bc40c7cd31162802432c68818ab8f0` | v2.0.9 |

মোট ৩১টি `uses:` reference (৯টি workflow file) pin করা হয়েছে; কোনো
unpinned reference বাকি নেই। নতুন action যোগ করলে একই নিয়ম: full SHA +
version comment।

সতর্কতা: SHA-pinned action-এর জন্য Dependabot security alert নাও আসতে
পারে (alert semantic version ধরে তৈরি হয়), তাই Dependabot-এর version
update PR গুলোই patch পাওয়ার পথ — সেগুলো review করে merge করতে হবে,
খোলা ফেলে রাখা যাবে না।

## ২. Dependabot configuration — ঠিক করা হয়েছে

আগের `.github/dependabot.yml`-এ `package-ecosystem: "cmake"` ছিল।
Dependabot-এর supported ecosystem তালিকায় `cmake` নেই, তাই ওই entry
অবৈধ ছিল। এই repo-র C++ dependency manifest হলো `vcpkg.json`, আর
`vcpkg` একটি supported ecosystem — তাই entry-টি `vcpkg` করা হয়েছে।
বর্তমানে `vcpkg.json`-এ dependency শূন্য, তাই এটি মূলত
`vcpkg-configuration.json`-এর baseline হালনাগাদ রাখবে এবং ভবিষ্যতে
dependency যোগ হলে সেগুলো ধরবে।

`github-actions` entry-তে যোগ হয়েছে: সাপ্তাহিক schedule-এর সঙ্গে
৭ দিনের cooldown (নতুন release সঙ্গে সঙ্গে না নিয়ে এক সপ্তাহ অপেক্ষা;
security update-এ cooldown প্রযোজ্য নয়) এবং সব action update একটিমাত্র
grouped PR-এ আনার `groups` block।

## ৩. OSV-Scanner — এখন যোগ করা হয়নি, কারণসহ

OSV-Scanner (Google) lockfile পড়ে known vulnerability খোঁজে। C/C++-এর
জন্য এর supported lockfile হলো `conan.lock` এবং vendored/submodule
commit scanning; `vcpkg.json` বা `CMakeLists.txt` এর supported তালিকায়
নেই। এই repo-তে কোনো supported lockfile নেই (npm/Cargo/Go/Python ইত্যাদি
কোনো manifest-ই নেই), `vcpkg.json`-এ dependency শূন্য, এবং CMake-এ
`FetchContent`/`find_package` দিয়ে বাইরের code আনা হয় না। অর্থাৎ এখন
OSV-Scanner workflow যোগ করলে scan করার মতো কিছুই থাকবে না — শুধু
একটি অতিরিক্ত action (নিজেই supply-chain surface) আর সম্ভাব্য
"no packages found" ব্যর্থতা যোগ হবে।

কখন যোগ করতে হবে: যখনই কোনো supported lockfile আসবে (যেমন Conan
ব্যবহার শুরু হলে `conan.lock`, বা অন্য ecosystem-এর dependency), অথবা
vendored C/C++ dependency commit আকারে ঢুকবে — তখন OSV-Scanner-এর
reusable workflow SHA-pin করে যোগ করা উচিত। ততদিন dependency
vulnerability-র জন্য ভরসা: Dependabot (Actions + vcpkg), CodeQL workflow,
এবং SBOM নথি (`docs/sbom.md`)।

## যাচাই

- সব workflow-তে unpinned `uses:` নেই — script দিয়ে যাচাই করা।
- `actionlint` সব workflow-তে pass (এই পরিবর্তনের সঙ্গে চালানো)।
- YAML syntax parse যাচাই করা।
- আসল CI run-এ workflow চলা এই local যাচাইয়ের বাইরে; push-এর পর CI
  সবুজ দেখেই কেবল "workflow ভাঙেনি" দাবি করা যাবে।
