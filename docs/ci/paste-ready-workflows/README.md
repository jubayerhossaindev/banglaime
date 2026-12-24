> **হালনাগাদ (slice K):** `formatting.yml` ও `security.yml` এখন সরাসরি
> `.github/workflows/`-এ বসানো হয়েছে (আসল gate: clang-format 23.1.8,
> actionlint 1.7.12, gitleaks 8.30.1, flawfinder 2.0.20 — সব pin করা),
> তাই এই ফোল্ডারের ওই দুটি paste-ready কপি মুছে ফেলা হয়েছে।
> নিচের ওই দুটি workflow নিয়ে পুরোনো বর্ণনা (clang-format 20.1.8,
> gitleaks-action) এখন ঐতিহাসিক।
>
> **হালনাগাদ (slice AZ, 2026-12-24):** `static-analysis.yml`-ও এখন
> `.github/workflows/static-analysis.yml`-এ বসানো হয়েছে (pinned
> clang-tidy 20.1.8, KyleMayes/install-llvm-action SHA-pin) এবং এই
> ফোল্ডারের শেষ paste-ready কপিটা মুছে ফেলা হয়েছে। এই ফোল্ডারে আর
> কোনো workflow কপি নেই; নিচের সব বর্ণনা ঐতিহাসিক, canonical উৎস
> শুধু `.github/workflows/`।

# CI gate workflow — paste-ready কপি

এই ফোল্ডারে তিনটি GitHub Actions workflow-এর তৈরি কপি আছে:
`formatting.yml`, `security.yml`, `static-analysis.yml`।

## কেন সরাসরি `.github/workflows/`-এ নেই

আমাদের GitHub token-এ `workflow` scope নেই, তাই `.github/workflows/`
ফোল্ডারের ফাইল push করা যায় না — push করলেই GitHub reject করে।
সেজন্য ফাইলগুলো এখানে paste-ready অবস্থায় রাখা হয়েছে। বসানোর
কাজটা GitHub ওয়েবসাইট থেকে হাতে করতে হবে (নিচে ধাপ দেওয়া আছে),
অথবা `workflow` scope-সহ token পেলে তখন push করা যাবে।

এই ফোল্ডারে থাকা অবস্থায় ফাইলগুলো **চলে না** — GitHub শুধু
`.github/workflows/`-এর ভেতরের ফাইল চালায়। অর্থাৎ এগুলো বসানোর
আগ পর্যন্ত পুরনো (দুর্বল) workflow-গুলোই চলতে থাকবে।

## আগে কী ছিল, এখন কী বদলাল

### formatting.yml — আগে ভুয়া gate, এখন আসল

আগের workflow শুধু `test -f .clang-format` চালাত, অর্থাৎ ফাইলটা
আছে কিনা দেখেই pass দিত। কোড format করা থাকুক বা না থাকুক, সবুজ।

নতুনটায়:

- `clang-format --dry-run --Werror` দিয়ে `src`, `apps`, `tests`,
  `benchmarks`-এর সব `.cpp/.cxx/.cc/.h/.hpp/.hxx` ফাইল যাচাই হয়
  (`tests/upstream_reference/` বাদ — ওটা অন্যের কোড, আমাদের
  `.clang-format-ignore`-ও সেটাই বলে)। একটা ফাইলও format-এর বাইরে
  থাকলে job লাল হবে।
- clang-format-এর version **ঠিক 20.1.8**-এ pin করা, এবং job-এর
  ভেতরেই version মিলিয়ে দেখা হয় (`grep -F "20.1.8"`) — version
  বদলে গেলে চুপচাপ অন্য নিয়মে format না করে job fail করবে।
  20.1.8 বাছা হয়েছে কারণ `windows-clang.yml` ইতিমধ্যে LLVM
  20.1.8 pin করে রেখেছে; সব জায়গায় একই version মানে local,
  Windows, Linux — তিন জায়গায় একই format ফল।
- সঙ্গে `codespell==2.4.3` (`.codespellrc` ব্যবহার করে) আর
  `yamllint==1.38.0` (`.yamllint.yaml` ব্যবহার করে) — দুটোই
  version pin করা, দুটোই এই মুহূর্তে repo-তে clean।

ইচ্ছে করে বসানো হয়নি: `cmake-format`। `.cmake-format.py` config
আছে, কিন্তু এখন সব `CMakeLists.txt`-ই ওই নিয়মে fail করে। ওটা
gate বসাতে হলে আগে সব CMake ফাইল reformat করে আলাদা commit
করতে হবে; না হলে gate প্রথম দিন থেকেই লাল থাকবে আর কেউ গুরুত্ব
দেবে না।

### security.yml — আগে `|| true`, এখন আসল scan

আগের workflow `password|secret|api_key` খুঁজে grep চালাত, কিন্তু
শেষে `|| true` থাকায় যা-ই পাক, সবসময় pass। ওই grep পুরোপুরি
বাদ দেওয়া হয়েছে। নতুনটায় তিনটি job:

1. **gitleaks** (`gitleaks-action@v3`, scanner binary
   `GITLEAKS_VERSION: "8.30.1"`-এ pin করা) — পুরো git history
   scan করে (`fetch-depth: 0`), repo-র নিজের `.gitleaks.toml`
   config ব্যবহার করে। এটা personal account-এর repo, তাই
   `GITLEAKS_LICENSE` secret লাগবে না (ওটা শুধু organization-এর
   repo-র জন্য)। v2 ব্যবহার করা হয়নি কারণ GitHub Node 20 runtime
   সরিয়ে দেওয়ায় v2 আর hosted runner-এ চলে না; v3-ই চলতি।
2. **flawfinder** (`flawfinder==2.0.19` pin করা) —
   `flawfinder --error-level=4 --quiet src apps tests`, ঠিক যেই
   command `docs/static-analysis.md`-তে আগেই লেখা ছিল। Level 4
   বা তার বেশি ঝুঁকির hit থাকলে job লাল হবে।
3. **dependency-review** (শুধু pull request-এ) —
   `actions/dependency-review-action@v5`, high বা তার বেশি
   severity-র দুর্বল dependency যোগ হলে fail।
   **আগে একটা setting চালু করতে হবে:** repo-র
   Settings → Code security → Dependency graph enable না থাকলে
   এই step error দেবে।

### static-analysis.yml — pin + stale path সরানো

- আগে `sudo apt-get install clang-tools` দিয়ে unpinned
  clang-tidy আসত — `ubuntu-latest` image বদলালেই tidy-র version
  বদলে যেত, ফলে একই কোড এক সপ্তাহে pass, পরের সপ্তাহে fail
  হতে পারত, কোড না বদলালেও। এখন clang-tidy **ঠিক 20.1.8**-এ
  pin করা (formatting-এর মতোই, windows-clang-এর সঙ্গে মিলিয়ে),
  version assert-সহ। Runner-ও `ubuntu-latest` থেকে
  `ubuntu-24.04`-এ pin করা, যাতে image হঠাৎ বদলে না যায়।
- **Stale path সরানো হয়েছে:** আগের command-এ
  `src/application` আর `src/infrastructure` ছিল — এই দুই
  directory এই tree-তে নেই-ই (আছে `src/core`, `src/installer`,
  `src/platform`)। `find` ওগুলোতে error দিত, আর file list-টা
  চুপচাপ ভুল/অসম্পূর্ণ হয়ে যেত। এখন file list আসে
  `compile_commands.json` থেকে — অর্থাৎ যেই translation unit
  সত্যিই Linux-এ build হয়, ঠিক সেগুলোই tidy হবে; নেই এমন
  path আসার সুযোগই নেই। List খালি হলে বা ফাইল না থাকলে job
  fail করবে, চুপচাপ pass নয়।
- `--warnings-as-errors='*'` যোগ করা হয়েছে, কারণ
  `.clang-tidy`-তে `WarningsAsErrors: ''` — আগে grep দিয়ে
  `warning:` খুঁজে fail করানো হতো, এখন tidy নিজেই fail করে।
- Duplicate clang-format step সরানো হয়েছে; formatting-এর দায়িত্ব
  শুধু `formatting.yml`-এর।
- সীমাবদ্ধতা (লুকানো নয়): Linux-এর compile database-এ
  `src/core`, `apps/diagnostics`, `tests` আছে। Windows-only কোড
  (`src/platform/windows`, `apps/desktop`) এই job-এ tidy হয় না —
  ওগুলো `windows-msvc.yml`/`windows-clang.yml`-তে build হয়।
  ওই কোড tidy করতে হলে Windows compile database লাগবে, সেটা
  আলাদা কাজ।

সব workflow-তেই `permissions: contents: read` (সবচেয়ে কম
অনুমতি), `timeout-minutes`, আর একই branch-এ নতুন push এলে পুরনো
run বাতিল করার `concurrency` দেওয়া আছে। `actions/checkout`
SHA দিয়ে pin করা (`# v7.0.1`), আর প্রতিটা ফাইলের মাথায় SPDX
header আছে — দুটোই repo-তে চলমান convention-এর সঙ্গে মিলিয়ে।
বাকি action-গুলো (`install-llvm-action@v2`,
`gitleaks-action@v3`, `dependency-review-action@v5`) এখনো major
version-এ আছে; ওগুলোও SHA pin করা উচিত, dependabot
(`.github/dependabot.yml`-এ github-actions আছে) bump-এর PR দেবে।

## বসানোর আগে জানা থাকা দরকার: প্রথম run-এ লাল আসতে পারে

Gate আসল মানেই এখনকার কোডের ঘাটতি ধরা পড়বে। Local-এ যাচাই করে
পাওয়া গেছে (2026-12-23, clang-format 20.1.8 ও flawfinder 2.0.19
দিয়ে):

- **Formatting লাল হবে** — ২টি ফাইল এখনো format-এর বাইরে:
  `src/installer/SubornoTsfCleanup.cpp` আর
  `tests/integration/test_ime_engine.cpp`।
  ঠিক করা সহজ: clang-format 20.1.8 দিয়ে ওই দুই ফাইলে
  `clang-format -i` চালিয়ে commit করা।
- **Flawfinder লাল হবে** — level-4 hit আছে ৩টি:
  `apps/desktop/ThemeDraw.h:34` (`lstrcpynW`),
  `src/platform/windows/tsf/display/CandidateWindow.cpp:183`
  (`lstrcpynW`),
  `src/platform/windows/tsf/Register.cpp:156` (`swprintf`)।
  প্রতিটা হয় ঠিক করতে হবে, নয়তো যাচাই করে সত্যিই নিরাপদ হলে
  কারণসহ `// flawfinder: ignore` মন্তব্য দিতে হবে। চোখ বন্ধ করে
  ignore দেওয়া যাবে না।
- **Gitleaks আর clang-tidy-র ফল local-এ যাচাই করা হয়নি** —
  gitleaks binary আর clang-tidy 20.1.8 এই machine-এ নেই।
  প্রথম CI run-ই ওগুলোর প্রমাণ; লাল এলে সেটাই আসল তথ্য, gate-এর
  দোষ নয়।
- codespell আর yamllint local-এ clean পাওয়া গেছে।

অর্থাৎ workflow বসানোর পর লাল দেখলে সেটা প্রত্যাশিত — উপরের
তালিকা ধরে ঠিক করলেই সবুজ হবে। Gate দুর্বল করে সবুজ বানানো
যাবে না।

## GitHub ওয়েবসাইট থেকে বসানোর ধাপ

প্রতিটা ফাইলের জন্য একই কাজ তিনবার:

1. GitHub-এ repo খুলুন, `.github/workflows/` ফোল্ডারে যান।
2. যেই ফাইল বদলাবেন (যেমন `formatting.yml`) সেটা খুলুন, ডানদিকে
   পেন্সিল (Edit) বোতামে click করুন।
3. পুরনো লেখা সব মুছে এই ফোল্ডারের একই নামের ফাইলের পুরো লেখা
   paste করুন।
4. নিচে commit message লিখে (যেমন
   `ci: real formatting gate, clang-format pinned to 20.1.8`)
   সরাসরি branch-এ commit করুন, অথবা pull request বানান।
5. `security.yml` আর `static-analysis.yml`-এর জন্যও একই ধাপ।
   Security বসানোর আগে Settings → Code security → Dependency
   graph enable করে নিন।

তিনটাই বসানো হয়ে গেলে এই `docs/ci/paste-ready-workflows/`
ফোল্ডারটা মুছে ফেলা উচিত, নাহলে দুই জায়গায় দুই রকম কপি থেকে
drift হবে।

## আরও একটা stale উল্লেখ (এই কাজের বাইরে, জানিয়ে রাখা)

`docs/TESTING.md`-তেও `src/application`, `src/infrastructure`,
`src/presentation` লেখা আছে, যেগুলো এই tree-তে নেই। ওটা workflow
নয় বলে এই ধাপে ছোঁয়া হয়নি; docs ঠিক করার সময় ওই লাইনটা
`src/core`, `src/installer`, `src/platform` দিয়ে বদলাতে হবে।
