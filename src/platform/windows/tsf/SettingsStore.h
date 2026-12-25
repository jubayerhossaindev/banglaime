// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#ifndef SUBORNO_PLATFORM_WINDOWS_TSF_SETTINGS_STORE_H
#define SUBORNO_PLATFORM_WINDOWS_TSF_SETTINGS_STORE_H

#include "../../../core/common/Types.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

namespace suborno::tsf {

// Settings persist as 36 separate registry values, so a plain sequential
// Load/Save pair has two cross-process hazards:
//
//  1. Torn read: a Load running while another process Saves can observe a
//     mix of the old and new state.
//  2. Whole-state lost update: Save takes a whole SettingsState, so a caller
//     holding a stale snapshot overwrites fields another process changed
//     after that snapshot was loaded, even fields the caller never touched.
//
// The helpers below are the portable core of the mitigation implemented in
// SettingsStore.cpp; they live in the header (no <windows.h>) so the Linux
// unit tests can exercise them directly. This complements, and does not
// replace, the BUG-027 write transaction (SettingsTransaction.h): the
// transaction rolls a failed Save's fields back, the revision protocol
// below keeps concurrent readers from mistaking any intermediate state
// (writing, or rolling back) for a stable one.
//
// Revision protocol (seqlock-style, stored in the SettingsRevision value):
//   * Even revision = stable, fully written state. Odd = a writer is in the
//     middle of Save (or crashed during one).
//   * Save order is fixed: write the odd "begin" revision FIRST, then every
//     field, then the even "end" revision LAST. Readers therefore never
//     mistake a half-written state for a stable one.
//   * Load reads revision -> fields -> revision and retries while the
//     revision is odd or changed under it (bounded; see
//     LoadSettingsWithBoundedRetry below).
//   * Writers are additionally serialized across processes with a named
//     mutex so two Saves cannot interleave their field writes or collide on
//     revision parity.
//   * The revision still only ever moves forward (by 2 per published Save,
//     never restored to its pre-Save value), so the per-keystroke
//     "revision unchanged => settings unchanged" fast path in
//     SubornoTSF::ReloadSettings stays sound: an unchanged Save that is
//     skipped does not move the revision, and also does not change any
//     field, so a cached revision remains a correct proof.
namespace settings_detail {

// Every persisted SettingsState field, listed once so diff/merge/equality
// can never drift apart. Adding a persisted field means adding it here, to
// the registry read/write code in SettingsStore.cpp, and nowhere else.
// (PendingEnglish*, WelcomeShown and PreviousLangBar* are separate
// registry values, not SettingsState fields, and are deliberately absent.)
// Member pointers, not an X-macro: the same single list drives diff
// and merge through std::apply, with full type checking per field.
using suborno::engine::SettingsState;
inline constexpr auto kSettingsStateFields = std::make_tuple(
    &SettingsState::currentLayout, &SettingsState::typingStyle, &SettingsState::phoneticAutoCorrect,
    &SettingsState::imeEnabled, &SettingsState::enabledLayouts, &SettingsState::rememberLastLayout,
    &SettingsState::hideLanguageIndicator, &SettingsState::startAs, &SettingsState::switchingMode,
    &SettingsState::theme, &SettingsState::showCandidateWindow, &SettingsState::nextWordPrediction,
    &SettingsState::suggestionCandidates, &SettingsState::orientation, &SettingsState::fixedHeight,
    &SettingsState::useOsDefaultBanglaFont, &SettingsState::enableSlidingEffect,
    &SettingsState::followMousePointer, &SettingsState::rememberTopbarPosition,
    &SettingsState::topbarVisible, &SettingsState::topbarX, &SettingsState::topbarY,
    &SettingsState::enableIdleDimming, &SettingsState::idleOpacityPercent,
    &SettingsState::idleTimeSeconds, &SettingsState::layoutShortcut,
    &SettingsState::disableEncodingShortcut, &SettingsState::mapNumpadToBanglaNumbers,
    &SettingsState::changeLocaleToBnBD, &SettingsState::ignoreCapsLock,
    &SettingsState::selectCandidateWithNumbers, &SettingsState::defaultLayout,
    &SettingsState::candidateCount, &SettingsState::oskSizePercent, &SettingsState::largeText,
    &SettingsState::reduceAnimation, &SettingsState::hideTaskbarIndicatorExperimental);

using SettingsRevision = std::uint32_t;

constexpr bool IsStableSettingsRevision(SettingsRevision revision) noexcept {
  return (revision & 1U) == 0U;
}

// Odd revision a writer publishes before touching any field. From a stable
// (even) revision this is revision + 1. From an odd revision left behind by
// a crashed writer it is revision + 2, so the new write phase is still odd
// and distinguishable from the crashed one. Wraps modulo 2^32; parity is
// preserved across the wrap.
constexpr SettingsRevision SettingsRevisionWriteBegin(SettingsRevision revision) noexcept {
  return IsStableSettingsRevision(revision) ? revision + 1U : revision + 2U;
}

// Even revision published after every field is written (or rolled back).
constexpr SettingsRevision SettingsRevisionWriteEnd(SettingsRevision writeBegin) noexcept {
  return writeBegin + 1U;
}

// A Load snapshot is consistent only if the revision was stable and did not
// move while the fields were being read.
constexpr bool SettingsRevisionReadIsConsistent(SettingsRevision before,
                                                SettingsRevision after) noexcept {
  return before == after && IsStableSettingsRevision(before);
}

// A per-instance revision cache (SubornoTSF::ReloadSettings fast path) may
// only remember a revision that was present, stable (even), and unchanged
// across the Load it describes. Caching an odd revision observed before
// Load froze a possibly torn snapshot: a writer that crashed mid-Save
// leaves that odd revision in place forever, so every later fast-path
// check matched it and the torn state was never re-read. Caching before
// Load had the same shape for a Save landing during the Load.
constexpr bool SettingsRevisionCacheIsSound(bool existsBefore, SettingsRevision before,
                                            bool existsAfter, SettingsRevision after) noexcept {
  return existsBefore && existsAfter && SettingsRevisionReadIsConsistent(before, after);
}

// The revision fast path proves nothing about a writer that bypasses
// SettingsStore::Save and writes the typing-critical DWORDs directly
// (older host, external tool, test harness): CurrentLayout/ImeEnabled
// change while SettingsRevision stands still, the registry watcher
// fires, ReloadSettings no-ops on the revision match, and an
// already-open app keeps typing the stale layout (CI 51693205779:
// Chrome stayed on Borno layout=1 through Avro and Khipro selections;
// `baxla ` typed বাক্সলা instead of বাংলা). The fast path therefore
// also compares those two DWORDs against memory. An absent DWORD means
// Load would return the SettingsState default, so it matches only when
// memory already holds that default; a present-but-unknown layout value
// never matches, forcing a full Load that sanitizes it.
constexpr bool ExternalLayoutModeMatchesMemory(bool layoutExists, std::uint32_t layoutValue,
                                               bool modeExists, std::uint32_t modeValue,
                                               suborno::engine::LayoutId memoryLayout,
                                               bool memoryImeEnabled) noexcept {
  const suborno::engine::SettingsState defaults{};
  // A saved Borno value (1, no longer offered) migrates to Avro in
  // ClampSettings; treat the raw value as matching migrated Avro memory
  // so the per-keystroke fast path does not fall back to a full Load
  // until some other field change rewrites the registry value.
  const bool layoutMatches =
      layoutExists
          ? (layoutValue == static_cast<std::uint32_t>(memoryLayout) ||
             (layoutValue == static_cast<std::uint32_t>(suborno::engine::LayoutId::BornoPhonetic) &&
              memoryLayout == suborno::engine::LayoutId::AvroPhonetic))
          : memoryLayout == defaults.currentLayout;
  const bool modeMatches =
      modeExists ? (modeValue != 0U) == memoryImeEnabled : memoryImeEnabled == defaults.imeEnabled;
  return layoutMatches && modeMatches;
}

inline int SettingsFieldDiffCount(const SettingsState &a, const SettingsState &b) {
  int diff = 0;
  std::apply([&](const auto... field) { ((diff += (a.*field == b.*field) ? 0 : 1), ...); },
             kSettingsStateFields);
  return diff;
}

inline bool SettingsStatesEqual(const suborno::engine::SettingsState &a,
                                const suborno::engine::SettingsState &b) {
  return SettingsFieldDiffCount(a, b) == 0;
}

// Three-way merge that mitigates whole-state lost updates: fields the caller
// actually changed relative to the snapshot it loaded (incoming != baseline)
// are applied; fields it never touched keep the value currently persisted
// (current), preserving another process's newer change instead of reverting
// it to the caller's stale copy.
inline SettingsState MergeSettingsUpdate(const SettingsState &baseline,
                                         const SettingsState &incoming,
                                         const SettingsState &current) {
  SettingsState merged = current;
  const auto mergeField = [](const auto &baselineField, const auto &incomingField,
                             auto &mergedField) {
    if (!(incomingField == baselineField)) {
      mergedField = incomingField;
    }
  };
  std::apply(
      [&](const auto... field) {
        (mergeField(baseline.*field, incoming.*field, merged.*field), ...);
      },
      kSettingsStateFields);
  return merged;
}

struct SettingsSnapshot {
  suborno::engine::SettingsState state;
  SettingsRevision revision = 0;
  // True only when this process's own Save published (or, on the
  // unchanged-Save skip path, confirmed) this exact state. A snapshot
  // remembered by Load proves only that some caller in this process saw
  // the state; it must not turn another caller's stale Save into a
  // whole-state write (see ResolveSettingsMerge).
  bool savedByThisProcess = false;
};

// A Save whose state differs from every remembered snapshot in more fields
// than this is treated as unrelated to them (e.g. a state built without a
// prior Load in this process) and written whole, as before.
inline constexpr int kMaxBaselineFieldDiff = 20;

// Picks the remembered snapshot the incoming state was most plausibly derived
// from: fewest differing fields, most recent on a tie. Returns std::nullopt
// when no snapshot is close enough to trust as the merge baseline.
inline std::optional<std::size_t>
SelectSettingsBaseline(const std::vector<SettingsSnapshot> &snapshots,
                       const suborno::engine::SettingsState &incoming,
                       int maxFieldDiff = kMaxBaselineFieldDiff) {
  std::optional<std::size_t> best;
  int bestDiff = maxFieldDiff + 1;
  std::size_t index = 0;
  for (const SettingsSnapshot &snapshot : snapshots) {
    const int diff = SettingsFieldDiffCount(snapshot.state, incoming);
    if (diff <= maxFieldDiff && diff <= bestDiff) {
      best = index;
      bestDiff = diff;
    }
    ++index;
  }
  return best;
}

// Decides what a Save actually persists, given the snapshots this process
// remembers, the caller's incoming state, and the state/revision currently
// persisted (re-read under the writer lock).
//
// Rollback case first: if this process's own Save published exactly the
// currently persisted state at exactly the current revision, then the
// intervening Save was this process's own (e.g. a layout candidate that
// persisted but whose activation then failed, or whose indicator apply
// failed after persisting). A following Save(previousSettings) is then a
// deliberate revert, not a stale copy, and must be written whole; merging
// it against the older baseline would silently keep the candidate while
// reporting success. Merely Loading the current state does not qualify:
// the snapshot cache is shared by every caller in the process, so an
// unrelated foreground/reload Load would otherwise bless a stale caller's
// whole-state write and revert another process's newer fields.
//
// Otherwise the incoming state is merged against the closest remembered
// snapshot (stale-Save lost-update mitigation), or written whole when no
// snapshot is close enough to be its baseline.
inline suborno::engine::SettingsState ResolveSettingsMerge(
    const std::vector<SettingsSnapshot> &snapshots, const suborno::engine::SettingsState &incoming,
    const suborno::engine::SettingsState &current, SettingsRevision currentRevision) {
  for (const SettingsSnapshot &snapshot : std::views::reverse(snapshots)) {
    if (snapshot.savedByThisProcess && snapshot.revision == currentRevision &&
        SettingsStatesEqual(snapshot.state, current)) {
      return incoming;
    }
  }
  if (const auto baseline = SelectSettingsBaseline(snapshots, incoming)) {
    return MergeSettingsUpdate(snapshots[*baseline].state, incoming, current);
  }
  return incoming;
}

// A Save that would persist exactly what is already persisted is skipped so
// the revision does not churn on every layout click / Save(Load()). Two
// exceptions must still write: a missing revision value (legacy or fresh
// install: publishing one is what enables the revision fast path, and the
// field values themselves may not exist yet), and an odd revision left by
// a crashed writer (the rewrite republishes a stable even revision).
inline bool ShouldSkipSettingsWrite(bool revisionExists, SettingsRevision revision,
                                    const suborno::engine::SettingsState &merged,
                                    const suborno::engine::SettingsState &current) {
  return revisionExists && IsStableSettingsRevision(revision) &&
         SettingsStatesEqual(merged, current);
}

// One revision -> fields -> revision read attempt.
struct SettingsReadAttempt {
  suborno::engine::SettingsState state;
  SettingsRevision revisionBefore = 0;
  SettingsRevision revisionAfter = 0;
};

struct SettingsLoadResult {
  suborno::engine::SettingsState state;
  // Set only when the snapshot is proven consistent; only then may it be
  // remembered as a merge baseline. A bounded-fallback (possibly torn)
  // snapshot must never become a baseline.
  std::optional<SettingsRevision> consistentRevision;
};

// A Save writes ~31 registry values; 8 attempts covers a concurrent writer
// finishing, without hanging if one crashed mid-Save leaving an odd
// revision. `readAttempt` returns std::nullopt when no settings are
// persisted at all (registry key absent): the defaults are returned and
// there is nothing to retry. `pause` runs between attempts only.
inline constexpr int kMaxSettingsLoadAttempts = 8;

template <typename ReadAttempt, typename Pause>
SettingsLoadResult LoadSettingsWithBoundedRetry(ReadAttempt readAttempt, Pause pause) {
  SettingsLoadResult result;
  for (int attempt = 0; attempt < kMaxSettingsLoadAttempts; ++attempt) {
    std::optional<SettingsReadAttempt> read = readAttempt();
    if (!read.has_value()) {
      return result;
    }
    result.state = std::move(read->state);
    if (SettingsRevisionReadIsConsistent(read->revisionBefore, read->revisionAfter)) {
      result.consistentRevision = read->revisionAfter;
      return result;
    }
    // A writer is mid-Save (odd revision) or finished one while we read
    // (revision moved): the fields above may mix old and new, so retry.
    if (attempt + 1 < kMaxSettingsLoadAttempts) {
      pause();
    }
  }
  // Bounded fallback: a writer crashed mid-Save leaving an odd revision, or
  // saves are arriving faster than we can read. Return the last snapshot
  // rather than hang an IME host process; the next Save republishes an even
  // revision and repairs the state.
  return result;
}

// --- Pending deliberate-English choice (portable core) ---
//
// One pending choice is one registry value (PendingEnglishChoice,
// REG_BINARY, four DWORDs: pid, tickLow, generation, checksum), never the
// old PendingEnglishPid + PendingEnglishTick pair: two DWORDs could be
// read torn (new pid with the previous choice's tick, or a half-cleared
// pair) and an unconditional clear could erase a newer choice that landed
// between the reader's snapshot and its clear (lost update). The
// generation distinguishes successive choices from the same process in
// the same tick, so clear is a compare-and-swap on the whole token:
// ClearPendingEnglishChoice(expected) removes the value only if it still
// equals the snapshot the caller resolved. Generation 0 is reserved
// invalid (absent/legacy), so a zeroed or pre-upgrade value never reads
// as a live choice. The checksum only rejects corrupt/foreign bytes; it
// is not a security boundary.
struct PendingEnglishChoice {
  std::uint32_t processId = 0;
  std::uint32_t tickLow = 0;
  std::uint32_t generation = 0;
  constexpr bool operator==(const PendingEnglishChoice &) const noexcept = default;
};

constexpr bool IsValidPendingEnglishChoice(const PendingEnglishChoice &choice) noexcept {
  return choice.processId != 0 && choice.generation != 0;
}

// Next generation for a new choice, skipping the reserved 0 on wrap and
// starting at 1 when no valid choice exists yet.
constexpr std::uint32_t NextPendingEnglishGeneration(std::uint32_t generation) noexcept {
  return generation == 0xFFFFFFFFU ? 1U : generation + 1U;
}

// Age in milliseconds under 32-bit tick wraparound (the pending window is
// seconds, far below the 49.7-day wrap, so unsigned subtraction is exact).
constexpr std::uint32_t PendingEnglishAgeMs(const PendingEnglishChoice &choice,
                                            std::uint32_t nowTickLow) noexcept {
  return nowTickLow - choice.tickLow;
}

inline constexpr std::uint32_t kPendingEnglishChecksumSalt = 0x5355424FU; // "SUBO"
using PendingEnglishChoiceWords = std::array<std::uint32_t, 4>;

constexpr PendingEnglishChoiceWords
PackPendingEnglishChoice(const PendingEnglishChoice &choice) noexcept {
  return {
      choice.processId,
      choice.tickLow,
      choice.generation,
      choice.processId ^ choice.tickLow ^ choice.generation ^ kPendingEnglishChecksumSalt,
  };
}

constexpr std::optional<PendingEnglishChoice>
UnpackPendingEnglishChoice(const PendingEnglishChoiceWords &words) noexcept {
  const PendingEnglishChoice choice{
      .processId = words[0],
      .tickLow = words[1],
      .generation = words[2],
  };
  if (!IsValidPendingEnglishChoice(choice) || PackPendingEnglishChoice(choice)[3] != words[3]) {
    return std::nullopt;
  }
  return choice;
}

// --- Target-thread ready barrier token (portable core) ---
//
// Host-thread GetActiveProfile success proves only the host thread;
// it never proves the target app's TSF thread finished ActivateEx
// with a live key sink. So the target thread itself publishes this
// token at the END of a successful ActivateEx (after the key sink
// and keyboard open/close compartment are live), and the host waits
// on it with a bounded chain instead of blindly re-activating at
// fixed delays. One token is one registry value (REG_BINARY, five
// DWORDs: pid, tid, tickLow, generation, checksum) under a subkey,
// so publishing never fires the settings RegNotify watcher. The
// generation distinguishes successive activations of the same
// thread, so Deactivate's compare-and-swap clear of its own token
// can never erase a newer activation's proof; a deactivated thread
// therefore never reads as ready. Generation 0 is reserved invalid.
// The checksum only rejects corrupt/foreign bytes; it is not a
// security boundary. Single slot: with several TSF threads live,
// the last publisher wins and a mismatch simply means "not proven
// ready", never "ready".
struct TargetReadyToken {
  std::uint32_t processId = 0;
  std::uint32_t threadId = 0;
  std::uint32_t tickLow = 0;
  std::uint32_t generation = 0;
  constexpr bool operator==(const TargetReadyToken &) const noexcept = default;
};

constexpr bool IsValidTargetReadyToken(const TargetReadyToken &token) noexcept {
  return token.processId != 0 && token.threadId != 0 && token.generation != 0;
}

// Next generation for a new publish, skipping the reserved 0 on wrap
// and starting at 1 when no valid token exists yet.
constexpr std::uint32_t NextTargetReadyGeneration(std::uint32_t generation) noexcept {
  return generation == 0xFFFFFFFFU ? 1U : generation + 1U;
}

// Ready is exact: this process AND this thread finished ActivateEx.
// Same pid on another thread, or a recycled tid in another process,
// is not proof for the foreground target.
constexpr bool IsTargetReady(const TargetReadyToken &token, std::uint32_t processId,
                             std::uint32_t threadId) noexcept {
  return IsValidTargetReadyToken(token) && processId != 0 && threadId != 0 &&
         token.processId == processId && token.threadId == threadId;
}

inline constexpr std::uint32_t kTargetReadyChecksumSalt = 0x52445921U; // "RDY!"
using TargetReadyTokenWords = std::array<std::uint32_t, 5>;

constexpr TargetReadyTokenWords PackTargetReadyToken(const TargetReadyToken &token) noexcept {
  return {
      token.processId,
      token.threadId,
      token.tickLow,
      token.generation,
      token.processId ^ token.threadId ^ token.tickLow ^ token.generation ^
          kTargetReadyChecksumSalt,
  };
}

constexpr std::optional<TargetReadyToken>
UnpackTargetReadyToken(const TargetReadyTokenWords &words) noexcept {
  const TargetReadyToken token{
      .processId = words[0],
      .threadId = words[1],
      .tickLow = words[2],
      .generation = words[3],
  };
  if (!IsValidTargetReadyToken(token) || PackTargetReadyToken(token)[4] != words[4]) {
    return std::nullopt;
  }
  return token;
}

// --- Learnt-choices TSV bounds / parse / serialize (portable core) ---
// learnt_choices.tsv is written by every host process that records a
// candidate choice, so SettingsStore.cpp serializes its
// read-modify-write under a named mutex and replaces the file
// atomically; the helpers below are the portable half: bounded,
// corrupt-row-tolerant parsing and deterministic bounded serialization.
// Bounds are generous for real data (a raw-keys word and its chosen
// Bengali word) and exist so a corrupt or hand-grown file can never
// make activation allocate or rewrite without limit on a 4 GB PC.
inline constexpr std::size_t kMaxLearntChoiceRows = 4096;
inline constexpr std::size_t kMaxLearntChoiceFieldBytes = 256;
inline constexpr std::size_t kMaxLearntChoicesFileBytes =
    kMaxLearntChoiceRows * ((2 * kMaxLearntChoiceFieldBytes) + 2);

using LearntChoicesMap = std::unordered_map<std::string, std::string>;

// One row is "<storageKey>\t<chosen>"; neither side may contain the
// row's own separators or exceed the field bound, or the row would
// split into a different key (or grow without limit) on the next load.
inline bool IsPersistableLearntChoiceField(std::string_view field) noexcept {
  return !field.empty() && field.size() <= kMaxLearntChoiceFieldBytes &&
         field.find_first_of("\t\r\n") == std::string_view::npos;
}

// Parse TSV content, skipping corrupt rows (no tab, empty/oversized
// field, extra tab inside the chosen text) instead of failing the
// whole store. Legacy unscoped rows are returned verbatim: binding
// them to a layout is the engine's migration step, not the parser's.
// Duplicate keys keep the last row, as before. At most
// kMaxLearntChoiceRows distinct rows are kept.
inline LearntChoicesMap ParseLearntChoicesTsv(std::string_view content) {
  LearntChoicesMap out;
  std::size_t pos = 0;
  while (pos < content.size()) {
    const std::size_t newline = content.find('\n', pos);
    std::string_view line = content.substr(
        pos, newline == std::string_view::npos ? std::string_view::npos : newline - pos);
    pos = newline == std::string_view::npos ? content.size() : newline + 1;
    if (!line.empty() && line.back() == '\r') {
      line.remove_suffix(1); // CRLF: the CR is line ending, not chosen text
    }
    const std::size_t tab = line.find('\t');
    if (tab == std::string_view::npos) {
      continue;
    }
    const std::string_view key = line.substr(0, tab);
    const std::string_view chosen = line.substr(tab + 1);
    if (!IsPersistableLearntChoiceField(key) || !IsPersistableLearntChoiceField(chosen)) {
      continue;
    }
    if (out.size() >= kMaxLearntChoiceRows && !out.contains(std::string(key))) {
      continue; // bounded: later new keys never grow the store past the cap
    }
    out[std::string(key)] = std::string(chosen);
  }
  return out;
}

// Drop non-persistable rows and cap the row count deterministically
// (smallest storage keys win), except that `priorityKey` -- the row a
// SaveLearntChoice just recorded -- is always kept, so saving into a
// full store never silently drops the choice the user just made.
inline LearntChoicesMap BoundLearntChoices(const LearntChoicesMap &map,
                                           std::string_view priorityKey = {}) {
  std::vector<std::string> keys;
  keys.reserve(map.size());
  for (const auto &[key, chosen] : map) {
    if (IsPersistableLearntChoiceField(key) && IsPersistableLearntChoiceField(chosen)) {
      keys.push_back(key);
    }
  }
  std::ranges::sort(keys);
  LearntChoicesMap out;
  const auto keep = [&](const std::string &key) {
    if (out.size() < kMaxLearntChoiceRows) {
      out.emplace(key, map.at(key));
    }
  };
  if (const auto it = map.find(std::string(priorityKey));
      !priorityKey.empty() && it != map.end() && IsPersistableLearntChoiceField(it->first) &&
      IsPersistableLearntChoiceField(it->second)) {
    keep(it->first);
  }
  for (const std::string &key : keys) {
    keep(key);
  }
  return out;
}

// Deterministic (sorted by storage key) bounded serialization, so
// migration rewrites and support diffs are stable across saves.
inline std::string SerializeLearntChoicesTsv(const LearntChoicesMap &map,
                                             std::string_view priorityKey = {}) {
  const LearntChoicesMap bounded = BoundLearntChoices(map, priorityKey);
  std::vector<std::string> keys;
  keys.reserve(bounded.size());
  for (const auto &[key, chosen] : bounded) {
    keys.push_back(key);
  }
  std::ranges::sort(keys);
  std::string out;
  for (const std::string &key : keys) {
    out += key;
    out += '\t';
    out += bounded.at(key);
    out += '\n';
  }
  return out;
}

} // namespace settings_detail

class SettingsStore {
public:
  // Consistent snapshot: retries while a concurrent Save is in flight (see
  // the revision protocol above), bounded so a crashed writer that left an
  // odd revision cannot hang the caller.
  static suborno::engine::SettingsState Load();
  // Serialized against other writers; publishes the odd revision before any
  // field and the even revision after all fields, rolling the fields back
  // on failure (BUG-027) while still publishing the even end revision.
  // When the state was derived from a snapshot this process loaded, fields
  // the caller did not change keep their currently persisted values
  // (lost-update mitigation); a deliberate revert after this process's own
  // Save is still written whole (see ResolveSettingsMerge).
  static bool Save(const suborno::engine::SettingsState &state);
  // Normal-startup seed: publish a stable SettingsRevision when none
  // exists yet (fresh/legacy install) or repair an odd one left by a
  // crashed writer, without changing any field. This is Save() itself:
  // its skip path already refuses to skip exactly those two states, and
  // skips the write entirely when a stable revision already matches, so
  // calling it on every host startup is cheap and cannot churn the
  // revision. Before this, only the installer's --provision-input path
  // seeded, so an ordinary autostart with no mode change left the
  // revision missing and every TSF thread paid a full Load per keystroke.
  static bool EnsureSettingsRevisionSeeded(const suborno::engine::SettingsState &state);
  static void NotifySettingsChanged();

  // Pending deliberate-English choice: foreground Deactivate cannot
  // distinguish Win+Space-to-English from app close (CI proof: both
  // show the English layout active). The DLL records one packed token
  // (pid+tick+generation, see settings_detail above); the host resolves
  // it on the next foreground event -- same pid foreground again means
  // the user switched input in that app (persist English), a different
  // pid means the app closed (keep Bangla). Write and clear run under a
  // named mutex so the generation increment and the compare-and-swap
  // clear are atomic across processes; a timed-out lock fails the write
  // instead of proceeding unlocked. Clear only ever removes the exact
  // token the caller read: if a newer choice superseded it, clear
  // returns false and the caller must not resolve the stale snapshot.
  // Display/state writes never touch ImeEnabled here.
  using PendingEnglishChoice = settings_detail::PendingEnglishChoice;
  static bool WritePendingEnglishChoice(unsigned long processId);
  static bool ReadPendingEnglishChoice(PendingEnglishChoice &choice);
  static bool ClearPendingEnglishChoice(const PendingEnglishChoice &expected);

  // Target-thread ready barrier (see settings_detail above): the
  // target TSF thread publishes at the end of ActivateEx; the host
  // reads it to bound its wait instead of blind re-activation.
  // Publish and clear run under a named mutex so the generation
  // increment and the compare-and-swap clear are atomic across
  // processes; a timed-out lock fails instead of writing unlocked.
  // Clear removes only the exact token read back for this pid+tid:
  // a newer activation's token survives an older Deactivate.
  using TargetReadyToken = settings_detail::TargetReadyToken;
  static bool PublishTargetReady(unsigned long processId, unsigned long threadId);
  static bool ReadTargetReady(TargetReadyToken &token);
  static bool ClearTargetReadyIfOwnThread(unsigned long processId, unsigned long threadId);

  // Applies the Windows language-indicator visibility choice. Hiding
  // saves the previous Windows state first (once) so turning the choice
  // off, or uninstalling, can restore exactly what was there before.
  // Save() calls this after persisting; it is also safe to call at
  // startup. Returns false only when the Windows state could not be
  // read or written.
  // force re-asserts the Windows state even when it already matches
  // (startup). Save() passes false so a layout switch does not pay a
  // SPIF_SENDCHANGE broadcast on every click.
  static bool ApplyLanguageIndicatorSetting(bool hide, bool force = false);

  // Learnt words & candidate choice persistence under %APPDATA%\Suborno.
  // Learnt-choice keys are layout-scoped storage keys
  // ("layout=<id>:<rawKeys>", built by
  // suborno::engine::LearntChoiceStorageKey) and are stored verbatim:
  // persistence must never key a row by raw keys alone, or a choice
  // learnt in one layout would be promoted in every layout after a
  // restart. LoadLearntChoices returns rows as stored, including any
  // legacy unscoped rows from before layout isolation; the engine binds
  // those to the load layout and the caller rewrites the store through
  // SaveLearntChoices so the binding is persisted exactly once.
  // All learnt-choices access is serialized across threads/processes
  // (named mutex) and writes replace the file atomically, so a reader
  // never sees a torn store and concurrent Save/Remove cannot
  // lost-update each other. A writer that cannot acquire the mutex in
  // time skips its write rather than writing unlocked. Load is bounded
  // and skips corrupt rows (see settings_detail helpers above).
  static std::unordered_map<std::string, std::string> LoadLearntChoices();
  // Save one choice under its scoped storage key. An unscoped key is
  // rejected rather than written back as a leaking legacy row; saving a
  // scoped row also drops any legacy unscoped row for the same raw keys,
  // which the scoped row supersedes.
  static void SaveLearntChoice(const std::string &storageKeyUtf8, const std::string &chosenUtf8);
  // Migration rewrite of the whole store. Rows whose key is not a
  // scoped storage key, or that contain TSV separators, are dropped.
  // Under the writer lock the current file is re-read and rows another
  // process saved after the caller's snapshot are merged back in, so
  // the rewrite cannot lost-update a concurrent choice; a legacy
  // unscoped row superseded by a scoped row in the rewrite is dropped.
  static void
  SaveLearntChoices(const std::unordered_map<std::string, std::string> &choicesByStorageKey);
  // Delete one row by storage key. A scoped key also deletes any legacy
  // unscoped row for the same raw keys, so a pruned choice cannot be
  // resurrected from a legacy row on the next load.
  static void RemoveLearntChoice(const std::string &storageKeyUtf8);
  // Returns false when the store could not be cleared (lock timeout or
  // delete failure) so callers must not announce a clear that never
  // happened. A successful clear also bumps the revision values below:
  // every TSF instance watches them in ReloadSettings and drops its
  // in-memory learnt state, otherwise deleting the file alone left
  // already-open apps promoting cleared words until restart.
  static bool ClearLearntWords();
  static bool ClearCandidateChoices();
  // Registry DWORDs under HKCU\Software\Suborno, bumped under the
  // learnt-choices lock on every learnt-store write (choices) and on
  // every next-word clear (words). Readers compare, never interpret.
  static constexpr std::wstring_view kLearntChoicesRevisionValue = L"LearntChoicesRevision";
  static constexpr std::wstring_view kLearntWordsClearRevisionValue = L"LearntWordsClearRevision";
};

} // namespace suborno::tsf

#endif // SUBORNO_PLATFORM_WINDOWS_TSF_SETTINGS_STORE_H
