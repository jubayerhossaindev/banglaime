# SBOM — Suborno IME

SBOM (Software Bill of Materials) হলো software-এর ভেতরে কী কী অংশ
(library, font, tool) আছে তার তালিকা: নাম, version, license, checksum।

## Format

- **SPDX 2.3 JSON** (`sbom.spdx.json`) — মূল format, release asset হিসেবে যায়।
- **CycloneDX JSON** (`sbom.cyclonedx.json`) — security tool-এর জন্য।

## Local-এ বানানো

```sh
. ~/workspace/tools/env.sh   # syft PATH-এ (local machine)
scripts/generate_sbom.sh            # পুরো repo scan
scripts/generate_sbom.sh dist/staging-x64   # শুধু release staging
```

Windows: `pwsh scripts/generate_sbom.ps1 -ScanDir dist\staging-x64`

## Release-এ

`release.yml`-এর বিদ্যমান SPDX ধাপ staging (`dist\staging-x64`) থেকে
file-level SBOM বানায় ও validate করে; paste-ready সংস্করণে Syft দিয়ে
CycloneDX-ও যোগ হয়। Workflow file GitHub App push করতে পারে না —
web-এ paste করতে হয়।

## সীমা

- vcpkg dependencies খালি (`vcpkg.json`: `"dependencies": []`), তাই
  package তালিকা ছোট — মূলত নিজের code, font ও notices।
- Font license: `docs/FONT_LICENSES.md`,
  third-party: `docs/THIRD_PARTY_NOTICES.md`।
