// Copyright (C) 2026 Jubayer Hossain
// SPDX-License-Identifier: GPL-3.0-or-later

#include "BornoPhonetic.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "Dictionary.h"
#include "Unicode.h"

namespace suborno::engine {
namespace {

// Bengali building blocks, written as UTF-8 byte escapes where the glyph
// itself would be invisible or ambiguous in source form.
constexpr std::string_view kHasanta = "\xE0\xA7\x8D";       // U+09CD virama
constexpr std::string_view kJoiner = "\xE2\x80\x8D";        // U+200D zero width joiner
constexpr std::string_view kRa = "\xE0\xA6\xB0";            // র
constexpr std::string_view kO = "\xE0\xA6\x93";             // ও
constexpr std::string_view kRiIndependent = "\xE0\xA6\x8B"; // ঋ
constexpr std::string_view kRiSign = "\xE0\xA7\x83";        // ৃ

// What a recognised key sequence does when it is rendered. The kind also
// fixes the rendering context the following token starts from.
enum class Kind : std::uint8_t {
  Symbol,      // anusvara / khanda-ta / candrabindu / visarga style marks
  Digit,       // Bengali digits, optionally after a decimal point
  Punctuation, // danda, taka sign and friends
  Reph,        // the "rr" sequence
  Diacritic,   // explicit kar / hasanta forms written with ` or ,
  Conjunct,    // precomposed consonant clusters
  Phola,       // য-ফলা / র-ফলা / ব-ফলা formers (y, z, Z, r, w)
  Consonant,   // a single consonant letter
  Vowel,       // independent vowel, or its dependent sign after a consonant
  Rri,         // the "rri" sequence (ঋ / ৃ depending on context)
};

struct Entry {
  std::string_view key;
  Kind kind = Kind::Symbol;
  // Rendered text. For Vowel this is the independent letter; for Phola
  // the letter used inside a cluster.
  std::string_view text;
  // Vowel: the dependent sign. Phola: the standalone letter.
  std::string_view alternate;
};

// Every key sequence the layout recognises, sorted by key so a token can
// be found with binary search. A sequence that plays two roles (for
// example "y" as both a consonant and a phola former) appears once, with
// the role that wins during rendering and the other form in `alternate`.
constexpr auto kEntries = std::to_array<Entry>({
    {.key = "$", .kind = Kind::Punctuation, .text = "৳", .alternate = ""},
    {.key = "$$", .kind = Kind::Punctuation, .text = "$", .alternate = ""},
    {.key = "$%", .kind = Kind::Punctuation, .text = "₹", .alternate = ""},
    {.key = ",", .kind = Kind::Punctuation, .text = ",", .alternate = ""},
    {.key = ",,", .kind = Kind::Diacritic, .text = "\xE0\xA7\x8D", .alternate = ""},
    {.key = ",.", .kind = Kind::Diacritic, .text = "\xE0\xA7\x8D\xE2\x80\x8C", .alternate = ""},
    {.key = ",..", .kind = Kind::Diacritic, .text = "\xE0\xA7\x8D\xE2\x80\x8D", .alternate = ""},
    {.key = ".", .kind = Kind::Punctuation, .text = "।", .alternate = ""},
    {.key = "..", .kind = Kind::Punctuation, .text = "।।", .alternate = ""},
    {.key = "...", .kind = Kind::Punctuation, .text = "...", .alternate = ""},
    {.key = "./", .kind = Kind::Diacritic, .text = "়", .alternate = ""},
    {.key = ".0", .kind = Kind::Digit, .text = ".০", .alternate = ""},
    {.key = ".1", .kind = Kind::Digit, .text = ".১", .alternate = ""},
    {.key = ".2", .kind = Kind::Digit, .text = ".২", .alternate = ""},
    {.key = ".3", .kind = Kind::Digit, .text = ".৩", .alternate = ""},
    {.key = ".4", .kind = Kind::Digit, .text = ".৪", .alternate = ""},
    {.key = ".5", .kind = Kind::Digit, .text = ".৫", .alternate = ""},
    {.key = ".6", .kind = Kind::Digit, .text = ".৬", .alternate = ""},
    {.key = ".7", .kind = Kind::Digit, .text = ".৭", .alternate = ""},
    {.key = ".8", .kind = Kind::Digit, .text = ".৮", .alternate = ""},
    {.key = ".9", .kind = Kind::Digit, .text = ".৯", .alternate = ""},
    {.key = "0", .kind = Kind::Digit, .text = "০", .alternate = ""},
    {.key = "1", .kind = Kind::Digit, .text = "১", .alternate = ""},
    {.key = "2", .kind = Kind::Digit, .text = "২", .alternate = ""},
    {.key = "3", .kind = Kind::Digit, .text = "৩", .alternate = ""},
    {.key = "4", .kind = Kind::Digit, .text = "৪", .alternate = ""},
    {.key = "5", .kind = Kind::Digit, .text = "৫", .alternate = ""},
    {.key = "6", .kind = Kind::Digit, .text = "৬", .alternate = ""},
    {.key = "7", .kind = Kind::Digit, .text = "৭", .alternate = ""},
    {.key = "8", .kind = Kind::Digit, .text = "৮", .alternate = ""},
    {.key = "9", .kind = Kind::Digit, .text = "৯", .alternate = ""},
    {.key = "::", .kind = Kind::Symbol, .text = "ঃ", .alternate = ""},
    {.key = ":`", .kind = Kind::Diacritic, .text = ":", .alternate = ""},
    {.key = "A", .kind = Kind::Vowel, .text = "আ", .alternate = "া"},
    {.key = "D", .kind = Kind::Consonant, .text = "ড", .alternate = ""},
    {.key = "DD", .kind = Kind::Conjunct, .text = "ড্ড", .alternate = ""},
    {.key = "Dh", .kind = Kind::Consonant, .text = "ঢ", .alternate = ""},
    {.key = "E", .kind = Kind::Vowel, .text = "এ", .alternate = "ে"},
    {.key = "G", .kind = Kind::Consonant, .text = "গ", .alternate = ""},
    {.key = "GG", .kind = Kind::Conjunct, .text = "জ্ঞ", .alternate = ""},
    {.key = "GN", .kind = Kind::Conjunct, .text = "গ্ণ", .alternate = ""},
    {.key = "Gdh", .kind = Kind::Conjunct, .text = "গ্ধ", .alternate = ""},
    {.key = "Gg", .kind = Kind::Conjunct, .text = "জ্ঞ", .alternate = ""},
    {.key = "Gh", .kind = Kind::Consonant, .text = "ঘ", .alternate = ""},
    {.key = "Ghn", .kind = Kind::Conjunct, .text = "ঘ্ন", .alternate = ""},
    {.key = "Gl", .kind = Kind::Conjunct, .text = "গ্ল", .alternate = ""},
    {.key = "Gm", .kind = Kind::Conjunct, .text = "গ্ম", .alternate = ""},
    {.key = "Gn", .kind = Kind::Conjunct, .text = "গ্ন", .alternate = ""},
    {.key = "H", .kind = Kind::Consonant, .text = "হ", .alternate = ""},
    {.key = "I", .kind = Kind::Vowel, .text = "ঈ", .alternate = "ী"},
    {.key = "I`", .kind = Kind::Diacritic, .text = "ী", .alternate = ""},
    {.key = "J", .kind = Kind::Consonant, .text = "জ", .alternate = ""},
    {.key = "N", .kind = Kind::Consonant, .text = "ণ", .alternate = ""},
    {.key = "ND", .kind = Kind::Conjunct, .text = "ণ্ড", .alternate = ""},
    {.key = "NDh", .kind = Kind::Conjunct, .text = "ণ্ঢ", .alternate = ""},
    {.key = "NG", .kind = Kind::Conjunct, .text = "ঞ", .alternate = ""},
    {.key = "NGc", .kind = Kind::Conjunct, .text = "ঞ্চ", .alternate = ""},
    {.key = "NGch", .kind = Kind::Conjunct, .text = "ঞ্ছ", .alternate = ""},
    {.key = "NGj", .kind = Kind::Conjunct, .text = "ঞ্জ", .alternate = ""},
    {.key = "NGjh", .kind = Kind::Conjunct, .text = "ঞ্ঝ", .alternate = ""},
    {.key = "NGr", .kind = Kind::Conjunct, .text = "ঞ্র", .alternate = ""},
    {.key = "NN", .kind = Kind::Conjunct, .text = "ণ্ণ", .alternate = ""},
    {.key = "NT", .kind = Kind::Conjunct, .text = "ণ্ট", .alternate = ""},
    {.key = "NTh", .kind = Kind::Conjunct, .text = "ণ্ঠ", .alternate = ""},
    {.key = "Ng", .kind = Kind::Conjunct, .text = "ঙ", .alternate = ""},
    {.key = "Ngg", .kind = Kind::Conjunct, .text = "ঙ্গ", .alternate = ""},
    {.key = "Nggh", .kind = Kind::Conjunct, .text = "ঙ্ঘ", .alternate = ""},
    {.key = "Ngk", .kind = Kind::Conjunct, .text = "ঙ্ক", .alternate = ""},
    {.key = "NgkSh", .kind = Kind::Conjunct, .text = "ঙ্ক্ষ", .alternate = ""},
    {.key = "Ngkh", .kind = Kind::Conjunct, .text = "ঙ্খ", .alternate = ""},
    {.key = "Ngkkh", .kind = Kind::Conjunct, .text = "ঙ্ক্ষ", .alternate = ""},
    {.key = "Ngkx", .kind = Kind::Conjunct, .text = "ঙ্ক্ষ", .alternate = ""},
    {.key = "Ngm", .kind = Kind::Conjunct, .text = "ঙ্ম", .alternate = ""},
    {.key = "Ngr", .kind = Kind::Conjunct, .text = "ঙ্র", .alternate = ""},
    {.key = "Ngx", .kind = Kind::Conjunct, .text = "ঙ্ক্ষ", .alternate = ""},
    {.key = "Nm", .kind = Kind::Conjunct, .text = "ণ্ম", .alternate = ""},
    {.key = "Nn", .kind = Kind::Conjunct, .text = "ণ্ণ", .alternate = ""},
    {.key = "O", .kind = Kind::Vowel, .text = "ও", .alternate = "ো"},
    {.key = "OI", .kind = Kind::Vowel, .text = "ঐ", .alternate = "ৈ"},
    {.key = "OI`", .kind = Kind::Diacritic, .text = "ৈ", .alternate = ""},
    {.key = "OU", .kind = Kind::Vowel, .text = "ঔ", .alternate = "ৌ"},
    {.key = "OU`", .kind = Kind::Diacritic, .text = "ৌ", .alternate = ""},
    {.key = "O`", .kind = Kind::Diacritic, .text = "ো", .alternate = ""},
    {.key = "R", .kind = Kind::Consonant, .text = "ড়", .alternate = ""},
    {.key = "Rg", .kind = Kind::Conjunct, .text = "ড়্গ", .alternate = ""},
    {.key = "Rh", .kind = Kind::Consonant, .text = "ঢ়", .alternate = ""},
    {.key = "S", .kind = Kind::Consonant, .text = "শ", .alternate = ""},
    {.key = "SH", .kind = Kind::Consonant, .text = "ষ", .alternate = ""},
    {.key = "SHN", .kind = Kind::Conjunct, .text = "ষ্ণ", .alternate = ""},
    {.key = "SHT", .kind = Kind::Conjunct, .text = "ষ্ট", .alternate = ""},
    {.key = "SHTh", .kind = Kind::Conjunct, .text = "ষ্ঠ", .alternate = ""},
    {.key = "SHf", .kind = Kind::Conjunct, .text = "ষ্ফ", .alternate = ""},
    {.key = "SHk", .kind = Kind::Conjunct, .text = "ষ্ক", .alternate = ""},
    {.key = "SHm", .kind = Kind::Conjunct, .text = "ষ্ম", .alternate = ""},
    {.key = "SHp", .kind = Kind::Conjunct, .text = "ষ্প", .alternate = ""},
    {.key = "SHph", .kind = Kind::Conjunct, .text = "ষ্ফ", .alternate = ""},
    {.key = "Sc", .kind = Kind::Conjunct, .text = "শ্চ", .alternate = ""},
    {.key = "Sch", .kind = Kind::Conjunct, .text = "শ্ছ", .alternate = ""},
    {.key = "Sh", .kind = Kind::Consonant, .text = "ষ", .alternate = ""},
    {.key = "ShN", .kind = Kind::Conjunct, .text = "ষ্ণ", .alternate = ""},
    {.key = "ShT", .kind = Kind::Conjunct, .text = "ষ্ট", .alternate = ""},
    {.key = "ShTh", .kind = Kind::Conjunct, .text = "ষ্ঠ", .alternate = ""},
    {.key = "Shf", .kind = Kind::Conjunct, .text = "ষ্ফ", .alternate = ""},
    {.key = "Shk", .kind = Kind::Conjunct, .text = "ষ্ক", .alternate = ""},
    {.key = "Shm", .kind = Kind::Conjunct, .text = "ষ্ম", .alternate = ""},
    {.key = "Shp", .kind = Kind::Conjunct, .text = "ষ্প", .alternate = ""},
    {.key = "Shph", .kind = Kind::Conjunct, .text = "ষ্ফ", .alternate = ""},
    {.key = "Sl", .kind = Kind::Conjunct, .text = "শ্ল", .alternate = ""},
    {.key = "Sm", .kind = Kind::Conjunct, .text = "শ্ম", .alternate = ""},
    {.key = "Sn", .kind = Kind::Conjunct, .text = "শ্ন", .alternate = ""},
    {.key = "T", .kind = Kind::Consonant, .text = "ট", .alternate = ""},
    {.key = "TH", .kind = Kind::Symbol, .text = "ৎ", .alternate = ""},
    {.key = "TT", .kind = Kind::Conjunct, .text = "ট্ট", .alternate = ""},
    {.key = "Th", .kind = Kind::Consonant, .text = "ঠ", .alternate = ""},
    {.key = "Tm", .kind = Kind::Conjunct, .text = "ট্ম", .alternate = ""},
    {.key = "U", .kind = Kind::Vowel, .text = "ঊ", .alternate = "ূ"},
    {.key = "U`", .kind = Kind::Diacritic, .text = "ূ", .alternate = ""},
    {.key = "X", .kind = Kind::Symbol, .text = "ৎ", .alternate = ""},
    {.key = "Y", .kind = Kind::Consonant, .text = "য়", .alternate = ""},
    {.key = "Z", .kind = Kind::Phola, .text = "য", .alternate = "য"},
    {.key = "^`", .kind = Kind::Diacritic, .text = "^", .alternate = ""},
    {.key = "`", .kind = Kind::Punctuation, .text = "", .alternate = ""},
    {.key = "``", .kind = Kind::Punctuation, .text = "`", .alternate = ""},
    {.key = "a", .kind = Kind::Vowel, .text = "আ", .alternate = "া"},
    {.key = "a`", .kind = Kind::Diacritic, .text = "া", .alternate = ""},
    {.key = "b", .kind = Kind::Consonant, .text = "ব", .alternate = ""},
    {.key = "bb", .kind = Kind::Conjunct, .text = "ব্ব", .alternate = ""},
    {.key = "bd", .kind = Kind::Conjunct, .text = "ব্দ", .alternate = ""},
    {.key = "bdh", .kind = Kind::Conjunct, .text = "ব্ধ", .alternate = ""},
    {.key = "bh", .kind = Kind::Consonant, .text = "ভ", .alternate = ""},
    {.key = "bhl", .kind = Kind::Conjunct, .text = "ভ্ল", .alternate = ""},
    {.key = "bj", .kind = Kind::Conjunct, .text = "ব্জ", .alternate = ""},
    {.key = "bl", .kind = Kind::Conjunct, .text = "ব্ল", .alternate = ""},
    {.key = "c", .kind = Kind::Consonant, .text = "চ", .alternate = ""},
    {.key = "cNG", .kind = Kind::Conjunct, .text = "চ্ঞ", .alternate = ""},
    {.key = "cc", .kind = Kind::Conjunct, .text = "চ্চ", .alternate = ""},
    {.key = "cch", .kind = Kind::Conjunct, .text = "চ্ছ", .alternate = ""},
    {.key = "ch", .kind = Kind::Consonant, .text = "ছ", .alternate = ""},
    {.key = "d", .kind = Kind::Consonant, .text = "দ", .alternate = ""},
    {.key = "dbh", .kind = Kind::Conjunct, .text = "দ্ভ", .alternate = ""},
    {.key = "dd", .kind = Kind::Conjunct, .text = "দ্দ", .alternate = ""},
    {.key = "ddh", .kind = Kind::Conjunct, .text = "দ্ধ", .alternate = ""},
    {.key = "dg", .kind = Kind::Conjunct, .text = "দ্গ", .alternate = ""},
    {.key = "dgh", .kind = Kind::Conjunct, .text = "দ্ঘ", .alternate = ""},
    {.key = "dh", .kind = Kind::Consonant, .text = "ধ", .alternate = ""},
    {.key = "dhm", .kind = Kind::Conjunct, .text = "ধ্ম", .alternate = ""},
    {.key = "dhn", .kind = Kind::Conjunct, .text = "ধ্ন", .alternate = ""},
    {.key = "dm", .kind = Kind::Conjunct, .text = "দ্ম", .alternate = ""},
    {.key = "dv", .kind = Kind::Conjunct, .text = "দ্ভ", .alternate = ""},
    {.key = "e", .kind = Kind::Vowel, .text = "এ", .alternate = "ে"},
    {.key = "e`", .kind = Kind::Diacritic, .text = "ে", .alternate = ""},
    {.key = "f", .kind = Kind::Consonant, .text = "ফ", .alternate = ""},
    {.key = "fl", .kind = Kind::Conjunct, .text = "ফ্ল", .alternate = ""},
    {.key = "g", .kind = Kind::Consonant, .text = "গ", .alternate = ""},
    {.key = "gG", .kind = Kind::Conjunct, .text = "জ্ঞ", .alternate = ""},
    {.key = "gN", .kind = Kind::Conjunct, .text = "গ্ণ", .alternate = ""},
    {.key = "gdh", .kind = Kind::Conjunct, .text = "গ্ধ", .alternate = ""},
    {.key = "gg", .kind = Kind::Conjunct, .text = "জ্ঞ", .alternate = ""},
    {.key = "gh", .kind = Kind::Consonant, .text = "ঘ", .alternate = ""},
    {.key = "ghn", .kind = Kind::Conjunct, .text = "ঘ্ন", .alternate = ""},
    {.key = "gl", .kind = Kind::Conjunct, .text = "গ্ল", .alternate = ""},
    {.key = "gm", .kind = Kind::Conjunct, .text = "গ্ম", .alternate = ""},
    {.key = "gn", .kind = Kind::Conjunct, .text = "গ্ন", .alternate = ""},
    {.key = "h", .kind = Kind::Consonant, .text = "হ", .alternate = ""},
    {.key = "hN", .kind = Kind::Conjunct, .text = "হ্ণ", .alternate = ""},
    {.key = "hl", .kind = Kind::Conjunct, .text = "হ্ল", .alternate = ""},
    {.key = "hm", .kind = Kind::Conjunct, .text = "হ্ম", .alternate = ""},
    {.key = "hn", .kind = Kind::Conjunct, .text = "হ্ন", .alternate = ""},
    {.key = "i", .kind = Kind::Vowel, .text = "ই", .alternate = "ি"},
    {.key = "i`", .kind = Kind::Diacritic, .text = "ি", .alternate = ""},
    {.key = "j", .kind = Kind::Consonant, .text = "জ", .alternate = ""},
    {.key = "jNG", .kind = Kind::Conjunct, .text = "জ্ঞ", .alternate = ""},
    {.key = "jh", .kind = Kind::Consonant, .text = "ঝ", .alternate = ""},
    {.key = "jj", .kind = Kind::Conjunct, .text = "জ্জ", .alternate = ""},
    {.key = "jjh", .kind = Kind::Conjunct, .text = "জ্ঝ", .alternate = ""},
    {.key = "k", .kind = Kind::Consonant, .text = "ক", .alternate = ""},
    {.key = "kSh", .kind = Kind::Conjunct, .text = "ক্ষ", .alternate = ""},
    {.key = "kShN", .kind = Kind::Conjunct, .text = "ক্ষ্ণ", .alternate = ""},
    {.key = "kShm", .kind = Kind::Conjunct, .text = "ক্ষ্ম", .alternate = ""},
    {.key = "kT", .kind = Kind::Conjunct, .text = "ক্ট", .alternate = ""},
    {.key = "kh", .kind = Kind::Consonant, .text = "খ", .alternate = ""},
    {.key = "kk", .kind = Kind::Conjunct, .text = "ক্ক", .alternate = ""},
    {.key = "kkh", .kind = Kind::Conjunct, .text = "ক্ষ", .alternate = ""},
    {.key = "kkhN", .kind = Kind::Conjunct, .text = "ক্ষ্ণ", .alternate = ""},
    {.key = "kkhm", .kind = Kind::Conjunct, .text = "ক্ষ্ম", .alternate = ""},
    {.key = "kl", .kind = Kind::Conjunct, .text = "ক্ল", .alternate = ""},
    {.key = "km", .kind = Kind::Conjunct, .text = "ক্ম", .alternate = ""},
    {.key = "ks", .kind = Kind::Conjunct, .text = "ক্স", .alternate = ""},
    {.key = "ksh", .kind = Kind::Conjunct, .text = "ক্শ", .alternate = ""},
    {.key = "kt", .kind = Kind::Conjunct, .text = "ক্ত", .alternate = ""},
    {.key = "kx", .kind = Kind::Conjunct, .text = "ক্ষ", .alternate = ""},
    {.key = "kxN", .kind = Kind::Conjunct, .text = "ক্ষ্ণ", .alternate = ""},
    {.key = "kxm", .kind = Kind::Conjunct, .text = "ক্ষ্ম", .alternate = ""},
    {.key = "l", .kind = Kind::Consonant, .text = "ল", .alternate = ""},
    {.key = "lD", .kind = Kind::Conjunct, .text = "ল্ড", .alternate = ""},
    {.key = "lT", .kind = Kind::Conjunct, .text = "ল্ট", .alternate = ""},
    {.key = "lb", .kind = Kind::Conjunct, .text = "ল্ব", .alternate = ""},
    {.key = "lbh", .kind = Kind::Conjunct, .text = "ল্ভ", .alternate = ""},
    {.key = "ldh", .kind = Kind::Conjunct, .text = "ল্ধ", .alternate = ""},
    {.key = "lg", .kind = Kind::Conjunct, .text = "ল্গ", .alternate = ""},
    {.key = "lgh", .kind = Kind::Conjunct, .text = "ল্ঘ", .alternate = ""},
    {.key = "lk", .kind = Kind::Conjunct, .text = "ল্ক", .alternate = ""},
    {.key = "lkh", .kind = Kind::Conjunct, .text = "ল্খ", .alternate = ""},
    {.key = "ll", .kind = Kind::Conjunct, .text = "ল্ল", .alternate = ""},
    {.key = "lm", .kind = Kind::Conjunct, .text = "ল্ম", .alternate = ""},
    {.key = "lp", .kind = Kind::Conjunct, .text = "ল্প", .alternate = ""},
    {.key = "lph", .kind = Kind::Conjunct, .text = "ল্ফ", .alternate = ""},
    {.key = "lv", .kind = Kind::Conjunct, .text = "ল্ভ", .alternate = ""},
    {.key = "m", .kind = Kind::Consonant, .text = "ম", .alternate = ""},
    {.key = "mb", .kind = Kind::Conjunct, .text = "ম্ব", .alternate = ""},
    {.key = "mbh", .kind = Kind::Conjunct, .text = "ম্ভ", .alternate = ""},
    {.key = "mf", .kind = Kind::Conjunct, .text = "ম্ফ", .alternate = ""},
    {.key = "ml", .kind = Kind::Conjunct, .text = "ম্ল", .alternate = ""},
    {.key = "mm", .kind = Kind::Conjunct, .text = "ম্ম", .alternate = ""},
    {.key = "mn", .kind = Kind::Conjunct, .text = "ম্ন", .alternate = ""},
    {.key = "mp", .kind = Kind::Conjunct, .text = "ম্প", .alternate = ""},
    {.key = "mph", .kind = Kind::Conjunct, .text = "ম্ফ", .alternate = ""},
    {.key = "mpl", .kind = Kind::Conjunct, .text = "মপ্ল", .alternate = ""},
    {.key = "mth", .kind = Kind::Conjunct, .text = "ম্থ", .alternate = ""},
    {.key = "mv", .kind = Kind::Conjunct, .text = "ম্ভ", .alternate = ""},
    {.key = "n", .kind = Kind::Consonant, .text = "ন", .alternate = ""},
    {.key = "nD", .kind = Kind::Conjunct, .text = "ন্ড", .alternate = ""},
    {.key = "nT", .kind = Kind::Conjunct, .text = "ন্ট", .alternate = ""},
    {.key = "nTh", .kind = Kind::Conjunct, .text = "ন্ঠ", .alternate = ""},
    {.key = "nc", .kind = Kind::Conjunct, .text = "ঞ্চ", .alternate = ""},
    {.key = "nch", .kind = Kind::Conjunct, .text = "ঞ্ছ", .alternate = ""},
    {.key = "nd", .kind = Kind::Conjunct, .text = "ন্দ", .alternate = ""},
    {.key = "ndh", .kind = Kind::Conjunct, .text = "ন্ধ", .alternate = ""},
    {.key = "ng", .kind = Kind::Symbol, .text = "ং", .alternate = ""},
    {.key = "ngH", .kind = Kind::Conjunct, .text = "ংহ", .alternate = ""},
    {.key = "ngI", .kind = Kind::Conjunct, .text = "ঙ্গী", .alternate = ""},
    {.key = "ngO", .kind = Kind::Conjunct, .text = "ঙ্গো", .alternate = ""},
    {.key = "ngOI", .kind = Kind::Conjunct, .text = "ঙ্গৈ", .alternate = ""},
    {.key = "ngOU", .kind = Kind::Conjunct, .text = "ঙ্গৌ", .alternate = ""},
    {.key = "ngU", .kind = Kind::Conjunct, .text = "ঙ্গূ", .alternate = ""},
    {.key = "nga", .kind = Kind::Conjunct, .text = "ঙ্গা", .alternate = ""},
    {.key = "nge", .kind = Kind::Conjunct, .text = "ঙ্গে", .alternate = ""},
    {.key = "ngh", .kind = Kind::Conjunct, .text = "ঙ্ঘ", .alternate = ""},
    {.key = "ngi", .kind = Kind::Conjunct, .text = "ঙ্গি", .alternate = ""},
    {.key = "ngo", .kind = Kind::Conjunct, .text = "ঙ্গ", .alternate = ""},
    {.key = "ngu", .kind = Kind::Conjunct, .text = "ঙ্গু", .alternate = ""},
    {.key = "nj", .kind = Kind::Conjunct, .text = "ঞ্জ", .alternate = ""},
    {.key = "njh", .kind = Kind::Conjunct, .text = "ঞ্ঝ", .alternate = ""},
    {.key = "nk", .kind = Kind::Conjunct, .text = "ঙ্ক", .alternate = ""},
    {.key = "nkh", .kind = Kind::Conjunct, .text = "ঙ্খ", .alternate = ""},
    {.key = "nm", .kind = Kind::Conjunct, .text = "ন্ম", .alternate = ""},
    {.key = "nn", .kind = Kind::Conjunct, .text = "ন্ন", .alternate = ""},
    {.key = "ns", .kind = Kind::Conjunct, .text = "ন্স", .alternate = ""},
    {.key = "nsh", .kind = Kind::Conjunct, .text = "নশ", .alternate = ""},
    {.key = "nt", .kind = Kind::Conjunct, .text = "ন্ত", .alternate = ""},
    {.key = "nth", .kind = Kind::Conjunct, .text = "ন্থ", .alternate = ""},
    {.key = "o", .kind = Kind::Vowel, .text = "অ", .alternate = ""},
    {.key = "oZ", .kind = Kind::Conjunct, .text = "অ্য", .alternate = ""},
    {.key = "o`", .kind = Kind::Diacritic, .text = "", .alternate = ""},
    {.key = "p", .kind = Kind::Consonant, .text = "প", .alternate = ""},
    {.key = "pT", .kind = Kind::Conjunct, .text = "প্ট", .alternate = ""},
    {.key = "ph", .kind = Kind::Consonant, .text = "ফ", .alternate = ""},
    {.key = "phl", .kind = Kind::Conjunct, .text = "ফ্ল", .alternate = ""},
    {.key = "pl", .kind = Kind::Conjunct, .text = "প্ল", .alternate = ""},
    {.key = "pn", .kind = Kind::Conjunct, .text = "প্ন", .alternate = ""},
    {.key = "pp", .kind = Kind::Conjunct, .text = "প্প", .alternate = ""},
    {.key = "ps", .kind = Kind::Conjunct, .text = "প্স", .alternate = ""},
    {.key = "pt", .kind = Kind::Conjunct, .text = "প্ত", .alternate = ""},
    {.key = "q", .kind = Kind::Consonant, .text = "ক", .alternate = ""},
    {.key = "r", .kind = Kind::Phola, .text = "র", .alternate = "র"},
    {.key = "rr", .kind = Kind::Reph, .text = "র্", .alternate = ""},
    {.key = "rri", .kind = Kind::Rri, .text = "", .alternate = ""},
    {.key = "rri`", .kind = Kind::Diacritic, .text = "ৃ", .alternate = ""},
    {.key = "s", .kind = Kind::Consonant, .text = "স", .alternate = ""},
    {.key = "sT", .kind = Kind::Conjunct, .text = "স্ট", .alternate = ""},
    {.key = "sf", .kind = Kind::Conjunct, .text = "স্ফ", .alternate = ""},
    {.key = "sh", .kind = Kind::Consonant, .text = "শ", .alternate = ""},
    {.key = "shc", .kind = Kind::Conjunct, .text = "শ্চ", .alternate = ""},
    {.key = "shch", .kind = Kind::Conjunct, .text = "শ্ছ", .alternate = ""},
    {.key = "shl", .kind = Kind::Conjunct, .text = "শ্ল", .alternate = ""},
    {.key = "shm", .kind = Kind::Conjunct, .text = "শ্ম", .alternate = ""},
    {.key = "shn", .kind = Kind::Conjunct, .text = "শ্ন", .alternate = ""},
    {.key = "sht", .kind = Kind::Conjunct, .text = "শ্ত", .alternate = ""},
    {.key = "sk", .kind = Kind::Conjunct, .text = "স্ক", .alternate = ""},
    {.key = "skh", .kind = Kind::Conjunct, .text = "স্খ", .alternate = ""},
    {.key = "skl", .kind = Kind::Conjunct, .text = "স্ক্ল", .alternate = ""},
    {.key = "sl", .kind = Kind::Conjunct, .text = "স্ল", .alternate = ""},
    {.key = "sm", .kind = Kind::Conjunct, .text = "স্ম", .alternate = ""},
    {.key = "sn", .kind = Kind::Conjunct, .text = "স্ন", .alternate = ""},
    {.key = "sp", .kind = Kind::Conjunct, .text = "স্প", .alternate = ""},
    {.key = "sph", .kind = Kind::Conjunct, .text = "স্ফ", .alternate = ""},
    {.key = "spl", .kind = Kind::Conjunct, .text = "স্প্ল", .alternate = ""},
    {.key = "st", .kind = Kind::Conjunct, .text = "স্ত", .alternate = ""},
    {.key = "sth", .kind = Kind::Conjunct, .text = "স্থ", .alternate = ""},
    {.key = "t", .kind = Kind::Consonant, .text = "ত", .alternate = ""},
    {.key = "t``", .kind = Kind::Symbol, .text = "ৎ", .alternate = ""},
    {.key = "th", .kind = Kind::Consonant, .text = "থ", .alternate = ""},
    {.key = "tm", .kind = Kind::Conjunct, .text = "ত্ম", .alternate = ""},
    {.key = "tn", .kind = Kind::Conjunct, .text = "ত্ন", .alternate = ""},
    {.key = "tt", .kind = Kind::Conjunct, .text = "ত্ত", .alternate = ""},
    {.key = "tth", .kind = Kind::Conjunct, .text = "ত্থ", .alternate = ""},
    {.key = "u", .kind = Kind::Vowel, .text = "উ", .alternate = "ু"},
    {.key = "u`", .kind = Kind::Diacritic, .text = "ু", .alternate = ""},
    {.key = "v", .kind = Kind::Consonant, .text = "ভ", .alternate = ""},
    {.key = "vl", .kind = Kind::Conjunct, .text = "ভ্ল", .alternate = ""},
    {.key = "w", .kind = Kind::Phola, .text = "ব", .alternate = "ব"},
    {.key = "x", .kind = Kind::Consonant, .text = "ক্স", .alternate = ""},
    {.key = "xx", .kind = Kind::Symbol, .text = "ঁ", .alternate = ""},
    {.key = "y", .kind = Kind::Phola, .text = "য", .alternate = "য়"},
    {.key = "z", .kind = Kind::Phola, .text = "য", .alternate = "য"},
});

constexpr std::size_t kLongestKey = [] {
  std::size_t longest = 0;
  for (const Entry &entry : kEntries) {
    longest = std::max(longest, entry.key.size());
  }
  return longest;
}();
static_assert(kLongestKey == 5);

const Entry *Find(std::string_view key) {
  const auto index = std::ranges::lower_bound(kEntries, key, {}, &Entry::key) - kEntries.begin();
  const auto position = static_cast<std::size_t>(index);
  return (position < kEntries.size() && kEntries[position].key == key) ? &kEntries[position]
                                                                       : nullptr;
}

// Letters whose upper and lower case mean different Bengali letters keep
// their case; every other capital is folded to lower case before the
// text is split into tokens, so "Desh" and "dEsh" differ but "Bhai" and
// "bhai" do not.
std::string FoldCase(std::string_view input) {
  constexpr std::string_view kCaseSensitive = "aAoOiIuUdDgGjJnNrRsStTyYzZhHxX";
  std::string folded(input);
  for (char &c : folded) {
    if (c >= 'A' && c <= 'Z' && !kCaseSensitive.contains(c)) {
      c = static_cast<char>(c - 'A' + 'a');
    }
  }
  return folded;
}

// Splits folded text into the longest recognised key sequences. Two
// sequences are shortened by one letter so a following mark can still
// form: a cluster ending in "r" gives the "r" back when "ri" follows
// (letting "rri" form), and one ending in "T" gives the "T" back when
// "H" follows (letting "TH" form). Unrecognised bytes become
// single-byte tokens and pass through unchanged when rendered.
std::vector<std::string_view> SplitTokens(std::string_view text) {
  std::vector<std::string_view> tokens;
  std::size_t pos = 0;
  while (pos < text.size()) {
    std::size_t length = std::min(kLongestKey, text.size() - pos);
    while (length > 1 && Find(text.substr(pos, length)) == nullptr) {
      --length;
    }
    if (Find(text.substr(pos, length)) != nullptr) {
      const std::string_view candidate = text.substr(pos, length);
      const bool releaseR = length > 2 && candidate.back() == 'r' &&
                            text.substr(pos + length, 2) == "ri" &&
                            Find(candidate.substr(0, length - 1)) != nullptr;
      const bool releaseT = length > 1 && candidate.back() == 'T' && pos + length < text.size() &&
                            text[pos + length] == 'H' &&
                            Find(candidate.substr(0, length - 1)) != nullptr;
      if (releaseR || releaseT) {
        --length;
      }
    }
    tokens.push_back(text.substr(pos, length));
    pos += length;
  }
  return tokens;
}

// The rendering context left behind by the previous token. It decides,
// for instance, whether a vowel becomes a dependent sign, an
// independent letter, or nothing at all.
enum class Context : std::uint8_t { WordStart, Consonant, Vowel, Symbol, Other };

bool IsClusterLetter(const Entry *entry) {
  // Letters that can head a cluster for the য-ফলা joiner rule. "z" is
  // stored as a phola former but also counts as a plain consonant here.
  return entry != nullptr &&
         (entry->kind == Kind::Consonant || entry->kind == Kind::Conjunct || entry->key == "z");
}

// Renders one backslash-free segment of already auto-corrected text.
std::string RenderSegment(std::string_view input) {
  if (input.empty()) {
    return {};
  }
  const std::string folded = FoldCase(input);
  const std::vector<std::string_view> tokens = SplitTokens(folded);

  std::string out;
  out.reserve(folded.size() * 3);
  Context context = Context::WordStart;

  for (std::size_t i = 0; i < tokens.size(); ++i) {
    const std::string_view token = tokens[i];
    const std::string_view next = i + 1 < tokens.size() ? tokens[i + 1] : std::string_view{};
    const std::string_view previous = i > 0 ? tokens[i - 1] : std::string_view{};

    if (token == " ") {
      out += ' ';
      context = Context::WordStart;
      continue;
    }

    // "w" is ব-ফলা after a consonant or symbol, otherwise it starts a
    // syllable with ও and absorbs a following "a" or "e".
    if (token == "w") {
      if (context == Context::Consonant) {
        out += kHasanta;
        out += Find("w")->text;
        context = Context::Consonant;
      } else if (context == Context::Symbol) {
        out += Find("w")->text;
        context = Context::Consonant;
      } else {
        if (next == "a") {
          out += "\xE0\xA6\x93\xE0\xA7\x9F\xE0\xA6\xBE"; // ওয়া
          ++i;
        } else if (next == "e") {
          out += "\xE0\xA6\x93\xE0\xA7\x9F\xE0\xA7\x87"; // ওয়ে
          ++i;
        } else {
          out += kO;
        }
        context = Context::Vowel;
      }
      continue;
    }

    // A lone "x" is এক্স at the start of a word and ক্স elsewhere.
    if (token == "x") {
      out += context == Context::WordStart
                 ? "\xE0\xA6\x8F\xE0\xA6\x95\xE0\xA7\x8D\xE0\xA6\xB8" // এক্স
                 : "\xE0\xA6\x95\xE0\xA7\x8D\xE0\xA6\xB8";            // ক্স
      context = Context::Consonant;
      continue;
    }

    const Entry *entry = Find(token);
    if (entry == nullptr) {
      out += token;
      context = Context::Other;
      continue;
    }

    switch (entry->kind) {
    case Kind::Rri:
      // ঋ on its own, ৃ after a consonant or when a backtick forces the
      // dependent form.
      out += (next == "`" || context == Context::Consonant) ? kRiSign : kRiIndependent;
      context = Context::Vowel;
      break;

    case Kind::Symbol:
      out += entry->text;
      context = Context::Symbol;
      break;

    case Kind::Digit:
    case Kind::Punctuation:
      out += entry->text;
      context = Context::Other;
      break;

    case Kind::Reph:
      if (context == Context::Consonant) {
        out += kHasanta;
        out += kRa;
        out += kRa;
        context = Context::Consonant;
      } else if (!next.empty() && next != "r" && next != "R" &&
                 (Find(next) == nullptr || Find(next)->kind != Kind::Vowel)) {
        // Reph only forms when another consonant-like token follows.
        out += entry->text;
        context = Context::Other;
      } else {
        out += kRa;
        out += kRa;
        context = Context::Consonant;
      }
      break;

    case Kind::Diacritic:
      out += entry->text;
      // The explicit hasanta forms leave a consonant context behind;
      // explicit kar forms leave a vowel context.
      context =
          (token == ",," || token == ",." || token == ",..") ? Context::Consonant : Context::Vowel;
      break;

    case Kind::Conjunct:
    case Kind::Consonant:
      out += entry->text;
      context = Context::Consonant;
      break;

    case Kind::Phola:
      if (context != Context::Consonant) {
        out += entry->alternate;
      } else if (token == "r") {
        // র-ফলা, but a second র after an existing র-ফলা stays a plain র.
        const std::string raPhola = std::string(kHasanta) + std::string(kRa);
        if (out.size() >= raPhola.size() &&
            std::string_view(out).substr(out.size() - raPhola.size()) == raPhola) {
          out += kRa;
        } else {
          out += raPhola;
        }
      } else {
        // য-ফলা. After a lone "r" that does not itself follow a cluster
        // letter, a joiner keeps the ফলা form visible.
        if (previous == "r") {
          const std::string_view beforeRa = i >= 2 ? tokens[i - 2] : std::string_view{};
          const bool headedByCluster = IsClusterLetter(Find(beforeRa)) && beforeRa != "r" &&
                                       beforeRa != "y" && beforeRa != "w" && beforeRa != "x";
          if (!headedByCluster) {
            out += kJoiner;
          }
        }
        out += kHasanta;
        out += entry->text;
      }
      context = Context::Consonant;
      break;

    case Kind::Vowel:
      if (context == Context::Consonant) {
        out += entry->alternate; // dependent sign; empty for "o"
      } else if (context == Context::Vowel && token == "o") {
        out += kO;
      } else {
        out += entry->text;
      }
      context = Context::Vowel;
      break;
    }
  }

  return unicode::NormalizeConsecutiveKarsUtf8(out);
}

} // namespace

std::string BornoPhonetic::Convert(std::string_view input, const AutoCorrectDictionary *dict,
                                   bool autoCorrectEnabled) {
  std::string result;
  std::string pending(input);

  // Each pass auto-corrects the remaining text, then looks for the
  // first backslash run. The run length decides how the text before it
  // is emitted: a single backslash converts it and stays visible, two
  // keep it literal, and longer runs alternate between the two while
  // shedding half of the backslashes into the output. Whatever follows
  // the run is processed again from the top, auto-correct included.
  while (!pending.empty()) {
    std::string corrected;
    if (dict != nullptr && dict->ResolveAutoCorrect(pending, corrected, autoCorrectEnabled)) {
      result += corrected;
      return result;
    }
    if (dict == nullptr) {
      corrected = pending;
    }

    const std::size_t runStart = corrected.find('\\');
    if (runStart == std::string::npos) {
      result += RenderSegment(corrected);
      return result;
    }
    std::size_t runEnd = runStart;
    while (runEnd < corrected.size() && corrected[runEnd] == '\\') {
      ++runEnd;
    }
    const std::size_t runLength = runEnd - runStart;
    const std::string_view head = std::string_view(corrected).substr(0, runStart);

    if (runLength == 1) {
      result += RenderSegment(head);
      result += '\\';
    } else if (runLength == 2) {
      result += head;
    } else if (runLength % 2 == 1) {
      result += head;
      result.append((runLength - 1) / 2, '\\');
    } else {
      result += RenderSegment(head);
      result.append(runLength / 2, '\\');
    }
    pending = corrected.substr(runEnd);
  }
  return result;
}

} // namespace suborno::engine
