// SPDX-FileCopyrightText: 2026 Jubayer Hossain
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Build-time packer for Suborno's own single-file native setup. It
// appends a checksummed payload archive to the already-built setup
// executable. No third-party installer or archive dependency is used.

#include "PayloadArchive.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace {

bool ReadFile(const std::filesystem::path &path, std::vector<std::uint8_t> &data) {
  std::ifstream input(path, std::ios::binary | std::ios::ate);
  if (!input) {
    return false;
  }
  const std::streamoff size = input.tellg();
  if (size < 0) {
    return false;
  }
  data.resize(static_cast<std::size_t>(size));
  input.seekg(0, std::ios::beg);
  return size == 0 || static_cast<bool>(input.read(reinterpret_cast<char *>(data.data()), size));
}

bool WriteFile(const std::filesystem::path &path, const std::vector<std::uint8_t> &data) {
  std::error_code error;
  std::filesystem::create_directories(path.parent_path(), error);
  if (error) {
    return false;
  }
  std::ofstream output(path, std::ios::binary | std::ios::trunc);
  return output && static_cast<bool>(output.write(reinterpret_cast<const char *>(data.data()),
                                                  static_cast<std::streamsize>(data.size())));
}

std::string Trim(const std::string &value) {
  const std::size_t first = value.find_first_not_of(" \t\r\n");
  if (first == std::string::npos) {
    return {};
  }
  const std::size_t last = value.find_last_not_of(" \t\r\n");
  return value.substr(first, last - first + 1U);
}

bool IsX64Pe(const std::vector<std::uint8_t> &data) {
  if (data.size() < 64U || data[0] != 'M' || data[1] != 'Z') {
    return false;
  }
  const std::uint32_t peOffset = static_cast<std::uint32_t>(data[0x3CU]) |
                                 (static_cast<std::uint32_t>(data[0x3DU]) << 8U) |
                                 (static_cast<std::uint32_t>(data[0x3EU]) << 16U) |
                                 (static_cast<std::uint32_t>(data[0x3FU]) << 24U);
  if (peOffset > data.size() || data.size() - peOffset < 6U || data[peOffset] != 'P' ||
      data[peOffset + 1U] != 'E' || data[peOffset + 2U] != 0U || data[peOffset + 3U] != 0U) {
    return false;
  }
  const auto machine =
      static_cast<std::uint16_t>(static_cast<std::uint32_t>(data[peOffset + 4U]) |
                                 (static_cast<std::uint32_t>(data[peOffset + 5U]) << 8U));
  return machine == 0x8664U;
}

bool SourceWithinStaging(const std::filesystem::path &staging,
                         const std::filesystem::path &source) {
  std::error_code error;
  const std::filesystem::path stagingCanonical = std::filesystem::weakly_canonical(staging, error);
  if (error) {
    return false;
  }
  const std::filesystem::path sourceCanonical =
      std::filesystem::weakly_canonical(staging / source, error);
  if (error) {
    return false;
  }
  const std::string stagingText = stagingCanonical.string();
  const std::string sourceText = sourceCanonical.string();
  return sourceText == stagingText ||
         (sourceText.size() > stagingText.size() && sourceText.starts_with(stagingText) &&
          (sourceText[stagingText.size()] == '/' || sourceText[stagingText.size()] == '\\'));
}

bool IsExecutablePath(const std::string &path) {
  return path.ends_with(".exe") || path.ends_with(".dll");
}

bool AddEntry(const std::filesystem::path &source, const std::string &destination,
              std::vector<suborno::installer_payload::InputEntry> &entries) {
  suborno::installer_payload::InputEntry entry;
  entry.path = destination;
  entry.flags =
      IsExecutablePath(destination) ? suborno::installer_payload::kEntryFlagExecutable : 0U;
  if (!ReadFile(source, entry.data)) {
    std::cerr << "cannot read payload source: " << source.string() << '\n';
    return false;
  }
  entries.push_back(std::move(entry));
  return true;
}

} // namespace

int main(int argc, char *argv[]) {
  std::filesystem::path setupPath;
  std::filesystem::path outputPath;
  std::filesystem::path stagingPath;
  std::filesystem::path manifestPath;
  std::string version;
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    const auto valueAfter = [&](const char *prefix) -> std::string {
      const std::string key = prefix;
      return arg.starts_with(key) ? arg.substr(key.size()) : std::string{};
    };
    if (const std::string setupValue = valueAfter("--setup="); !setupValue.empty()) {
      setupPath = setupValue;
    } else if (const std::string outputValue = valueAfter("--output="); !outputValue.empty()) {
      outputPath = outputValue;
    } else if (const std::string stagingValue = valueAfter("--staging="); !stagingValue.empty()) {
      stagingPath = stagingValue;
    } else if (const std::string manifestValue = valueAfter("--manifest=");
               !manifestValue.empty()) {
      manifestPath = manifestValue;
    } else if (const std::string versionValue = valueAfter("--version="); !versionValue.empty()) {
      version = versionValue;
    } else {
      std::cerr << "unknown argument: " << arg << '\n';
      return 2;
    }
  }
  if (setupPath.empty() || outputPath.empty() || stagingPath.empty() || manifestPath.empty() ||
      version.empty()) {
    std::cerr << "usage: suborno_payload_pack --setup=<exe> --output=<exe> "
                 "--staging=<dir> --manifest=<file> --version=<x.y.z>\n";
    return 2;
  }

  std::ifstream manifest(manifestPath);
  if (!manifest) {
    std::cerr << "cannot read payload manifest: " << manifestPath.string() << '\n';
    return 1;
  }
  std::vector<suborno::installer_payload::InputEntry> entries;
  std::string line;
  while (std::getline(manifest, line)) {
    line = Trim(line);
    if (line.empty() || line.starts_with('#')) {
      continue;
    }
    const std::size_t tab = line.find('\t');
    if (tab == std::string::npos) {
      std::cerr << "payload manifest line lacks TAB: " << line << '\n';
      return 1;
    }
    const std::string source = Trim(line.substr(0, tab));
    const std::string destination = Trim(line.substr(tab + 1U));
    if (!SourceWithinStaging(stagingPath, source)) {
      std::cerr << "payload source escapes staging directory: " << source << '\n';
      return 1;
    }
    if (source.ends_with("/*.ico")) {
      const std::filesystem::path directory = stagingPath / source.substr(0, source.size() - 6U);
      std::vector<std::filesystem::path> icons;
      std::error_code error;
      for (const auto &item : std::filesystem::directory_iterator(directory, error)) {
        if (!error && item.is_regular_file(error) &&
            (item.path().extension() == ".ico" || item.path().extension() == ".ICO")) {
          icons.push_back(item.path());
        }
      }
      if (error || icons.empty()) {
        std::cerr << "no payload icons found in: " << directory.string() << '\n';
        return 1;
      }
      std::ranges::sort(icons);
      for (const auto &icon : icons) {
        if (!AddEntry(icon, destination + icon.filename().string(), entries)) {
          return 1;
        }
      }
    } else if (!AddEntry(stagingPath / source, destination, entries)) {
      return 1;
    }
  }

  std::vector<std::uint8_t> executable;
  if (!ReadFile(setupPath, executable)) {
    std::cerr << "cannot read setup executable: " << setupPath.string() << '\n';
    return 1;
  }
  if (!IsX64Pe(executable)) {
    std::cerr << "setup executable is not an x64 PE file: " << setupPath.string() << '\n';
    return 1;
  }
  suborno::installer_payload::Archive existingArchive;
  std::string existingError;
  if (suborno::installer_payload::ParseArchive(executable, existingArchive, existingError)) {
    std::cerr << "setup executable already contains a payload; refusing to pack twice\n";
    return 1;
  }
  std::vector<std::uint8_t> output;
  std::string error;
  if (!suborno::installer_payload::AppendPayload(executable, entries, version, output, error)) {
    std::cerr << "payload pack failed: " << error << '\n';
    return 1;
  }
  suborno::installer_payload::Archive archive;
  if (!suborno::installer_payload::ParseArchive(output, archive, error) ||
      !suborno::installer_payload::VerifyArchive(output, archive, error)) {
    std::cerr << "packed payload self-verification failed: " << error << '\n';
    return 1;
  }
  if (!WriteFile(outputPath, output)) {
    std::cerr << "cannot write setup output: " << outputPath.string() << '\n';
    return 1;
  }
  std::cout << "packed " << entries.size() << " payload files into " << outputPath.string() << " ("
            << output.size() << " bytes)\n";
  return 0;
}
