// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
// Derived from BornoTSF khipro-port (Copyright (C) 2026 Jayed Ahsan Saad & Khipro Team)

#include "KhiproEngine.h"
#include "Unicode.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <system_error>

namespace suborno::engine {

namespace {
constexpr size_t kMaxMimSpecBytes = 16U * 1024U * 1024U;
constexpr size_t kMaxMimNestingDepth = 128U;
constexpr size_t kMaxMimNodes = 500000U;

int ParseIntOrDefault(const std::string &s, int fallback) {
  try {
    size_t consumed = 0;
    int v = std::stoi(s, &consumed);
    return consumed == s.size() ? v : fallback;
  } catch (...) {
    return fallback;
  }
}
} // namespace

std::vector<KhiproEngine::Sexp> KhiproEngine::Parser::ParseAll() {
  if (text_.size() > kMaxMimSpecBytes) {
    throw std::runtime_error("MIM spec exceeds the 16 MiB safety limit");
  }

  std::vector<Sexp> out;
  while (SkipWs()) {
    if (text_[idx_] == ')') {
      throw std::runtime_error("Unexpected closing parenthesis in MIM spec");
    }
    out.push_back(ReadExpr(0));
  }
  return out;
}

bool KhiproEngine::Parser::SkipWs() {
  while (idx_ < text_.size()) {
    if (std::isspace(static_cast<unsigned char>(text_[idx_]))) {
      ++idx_;
      continue;
    }
    if (text_[idx_] == ';' && idx_ + 1 < text_.size() && text_[idx_ + 1] == ';') {
      while (idx_ < text_.size() && text_[idx_] != '\n') {
        ++idx_;
      }
      continue;
    }
    return true;
  }
  return false;
}

KhiproEngine::Sexp KhiproEngine::Parser::ReadExpr(size_t depth) {
  if (!SkipWs()) {
    throw std::runtime_error("Unexpected EOF in MIM spec");
  }
  if (depth > kMaxMimNestingDepth) {
    throw std::runtime_error("MIM spec nesting exceeds the safety limit");
  }
  if (++node_count_ > kMaxMimNodes) {
    throw std::runtime_error("MIM spec contains too many syntax nodes");
  }
  if (text_[idx_] == ')') {
    throw std::runtime_error("Unexpected closing parenthesis in MIM spec");
  }
  if (text_[idx_] == '(') {
    ++idx_;
    Sexp list_node;
    list_node.is_atom = false;
    while (SkipWs() && text_[idx_] != ')') {
      list_node.list.push_back(ReadExpr(depth + 1));
    }
    if (idx_ >= text_.size() || text_[idx_] != ')') {
      throw std::runtime_error("Unclosed list in MIM spec");
    }
    ++idx_;
    return list_node;
  }
  if (text_[idx_] == '"') {
    return Sexp{true, ReadString(), {}};
  }
  return Sexp{true, ReadAtom(), {}};
}

std::string KhiproEngine::Parser::ReadString() {
  std::string out;
  ++idx_;
  while (idx_ < text_.size() && text_[idx_] != '"') {
    if (text_[idx_] == '\\') {
      if (idx_ + 1 >= text_.size()) {
        throw std::runtime_error("Incomplete escape sequence in MIM string");
      }
      const char next = text_[idx_ + 1];
      if (next != '\\' && next != '"') {
        throw std::runtime_error("Unsupported escape sequence in MIM string");
      }
      out.push_back(next);
      idx_ += 2;
      continue;
    }
    out.push_back(text_[idx_++]);
  }
  if (idx_ >= text_.size()) {
    throw std::runtime_error("Unterminated string in MIM spec");
  }
  ++idx_;
  return out;
}

std::string KhiproEngine::Parser::ReadAtom() {
  const size_t start = idx_;
  while (idx_ < text_.size() && !std::isspace(static_cast<unsigned char>(text_[idx_])) &&
         text_[idx_] != '(' && text_[idx_] != ')') {
    ++idx_;
  }
  return std::string(text_.substr(start, idx_ - start));
}

bool KhiproEngine::LoadFromFile(const std::string &mimPath) {
  std::filesystem::path fsPath(reinterpret_cast<const char8_t *>(mimPath.data()),
                               reinterpret_cast<const char8_t *>(mimPath.data() + mimPath.size()));
  std::error_code sizeError;
  const std::uintmax_t fileSize = std::filesystem::file_size(fsPath, sizeError);
  if (sizeError || fileSize == 0 || fileSize > kMaxMimSpecBytes) {
    return false;
  }

  std::ifstream in(fsPath, std::ios::binary);
  if (!in.is_open()) {
    return false;
  }

  std::string spec(static_cast<size_t>(fileSize), '\0');
  in.read(spec.data(), static_cast<std::streamsize>(spec.size()));
  if (in.gcount() != static_cast<std::streamsize>(spec.size()) ||
      in.peek() != std::char_traits<char>::eof()) {
    return false;
  }
  return LoadFromSpec(spec);
}

bool KhiproEngine::LoadFromSpec(std::string_view specText) {
  if (specText.empty() || specText.size() > kMaxMimSpecBytes) {
    return false;
  }

  // Load into isolated temporary state. A malformed updated MIM file must not
  // destroy the last known-good rules currently used by the input engine.
  auto previousMaps = std::move(maps_);
  auto previousStates = std::move(states_);
  const bool previousLoaded = loaded_;
  maps_.clear();
  states_.clear();
  loaded_ = false;

  try {
    Parser parser(specText);
    Build(parser.ParseAll());
    loaded_ = !states_.empty();
    if (loaded_) {
      return true;
    }
  } catch (...) {
    // Restore the previous engine state below.
  }

  maps_ = std::move(previousMaps);
  states_ = std::move(previousStates);
  loaded_ = previousLoaded;
  return false;
}

void KhiproEngine::Build(const std::vector<Sexp> &root) {
  for (const auto &node : root) {
    if (node.is_atom || node.list.empty() || !node.list[0].is_atom)
      continue;
    const std::string &head = node.list[0].atom;
    if (head == "map") {
      ParseMaps(std::vector<Sexp>(node.list.begin() + 1, node.list.end()));
    } else if (head == "state") {
      ParseStates(std::vector<Sexp>(node.list.begin() + 1, node.list.end()));
    }
  }
}

void KhiproEngine::ParseMaps(const std::vector<Sexp> &nodes) {
  for (const auto &map_node : nodes) {
    if (map_node.is_atom || map_node.list.empty() || !map_node.list[0].is_atom)
      continue;
    const std::string &map_name = map_node.list[0].atom;
    auto &out_entries = maps_[map_name];
    for (size_t i = 1; i < map_node.list.size(); ++i) {
      const auto &entry = map_node.list[i];
      if (entry.is_atom || entry.list.empty())
        continue;
      std::string key;
      const auto &key_node = entry.list[0];
      if (key_node.is_atom) {
        key = key_node.atom;
      } else if (!key_node.list.empty() && key_node.list[0].is_atom) {
        key = (key_node.list[0].atom == "BackSpace") ? "\b" : key_node.list[0].atom;
      }
      if (key.empty())
        continue;
      MapEntry e;
      e.key = std::move(key);
      std::string output;
      for (size_t j = 1; j < entry.list.size(); ++j) {
        const auto &item = entry.list[j];
        if (item.is_atom) {
          output = item.atom;
          continue;
        }
        bool ok = false;
        Action a = ParseAction(item, &ok);
        if (ok)
          e.actions.push_back(std::move(a));
      }
      if (!output.empty()) {
        Action insert;
        insert.type = ActionType::Insert;
        insert.s1 = std::move(output);
        e.actions.push_back(std::move(insert));
      }
      out_entries.push_back(std::move(e));
    }
    std::sort(out_entries.begin(), out_entries.end(),
              [](const MapEntry &a, const MapEntry &b) { return a.key.size() > b.key.size(); });
  }
}

void KhiproEngine::ParseStates(const std::vector<Sexp> &nodes) {
  for (const auto &state_node : nodes) {
    if (state_node.is_atom || state_node.list.empty() || !state_node.list[0].is_atom)
      continue;
    StateDef def;
    def.name = state_node.list[0].atom;
    for (size_t i = 1; i < state_node.list.size(); ++i) {
      const auto &item = state_node.list[i];
      if (item.is_atom || item.list.empty() || !item.list[0].is_atom)
        continue;
      const std::string &head = item.list[0].atom;
      if (head == "t") {
        for (size_t j = 1; j < item.list.size(); ++j) {
          bool ok = false;
          Action a = ParseAction(item.list[j], &ok);
          if (ok)
            def.entry_actions.push_back(std::move(a));
        }
      } else {
        StateRule rule;
        rule.map_name = head;
        for (size_t j = 1; j < item.list.size(); ++j) {
          bool ok = false;
          Action a = ParseAction(item.list[j], &ok);
          if (ok)
            rule.actions.push_back(std::move(a));
        }
        def.rules.push_back(std::move(rule));
      }
    }
    states_[def.name] = std::move(def);
  }
}

KhiproEngine::Action KhiproEngine::ParseAction(const Sexp &node, bool *ok) const {
  *ok = false;
  Action out;
  if (node.is_atom || node.list.empty() || !node.list[0].is_atom)
    return out;
  const std::string &head = node.list[0].atom;

  if (head == "set" && node.list.size() >= 3 && node.list[1].is_atom && node.list[2].is_atom) {
    out.type = ActionType::Set;
    out.s1 = node.list[1].atom;
    out.s2 = node.list[2].atom;
    *ok = true;
  } else if (head == "insert" && node.list.size() >= 2 && node.list[1].is_atom) {
    out.type = ActionType::Insert;
    out.s1 = node.list[1].atom;
    if (out.s1.size() > 1 && out.s1[0] == '?') {
      out.s1.erase(0, 1);
    }
    *ok = true;
  } else if (head == "delete" && node.list.size() >= 2 && node.list[1].is_atom) {
    out.type = ActionType::Delete;
    const std::string &tok = node.list[1].atom;
    if (tok == "@<") {
      out.n = 1;
      *ok = true;
    } else if (tok.rfind("@-", 0) == 0) {
      const std::string count = tok.substr(2);
      out.n = count.empty() ? 1 : ParseIntOrDefault(count, 1);
      *ok = out.n > 0;
    } else {
      out.n = ParseIntOrDefault(tok, 0);
      *ok = out.n > 0;
    }
  } else if (head == "move" && node.list.size() >= 2 && node.list[1].is_atom) {
    out.type = ActionType::Move;
    const std::string &tok = node.list[1].atom;
    if (tok == "@>") {
      out.flag = true;
      out.n = 0;
      *ok = true;
    } else if (tok == "@<") {
      out.n = -1;
      *ok = true;
    } else if (tok == "@+") {
      out.n = 1;
      *ok = true;
    } else if (tok.rfind("@-", 0) == 0) {
      const std::string count = tok.substr(2);
      out.n = -(count.empty() ? 1 : ParseIntOrDefault(count, 1));
      *ok = true;
    } else {
      out.n = ParseIntOrDefault(tok, 0);
      *ok = true;
    }
  } else if (head == "shift" && node.list.size() >= 2 && node.list[1].is_atom) {
    out.type = ActionType::Shift;
    out.s1 = node.list[1].atom;
    *ok = true;
  } else if (head == "commit") {
    out.type = ActionType::Commit;
    *ok = true;
  } else if (head == "undo") {
    out.type = ActionType::Undo;
    *ok = true;
  } else if (head == "cond" && node.list.size() >= 2) {
    out.type = ActionType::CondBranch;
    for (size_t i = 1; i < node.list.size(); ++i) {
      const auto &bnode = node.list[i];
      if (bnode.is_atom || bnode.list.empty())
        continue;
      CondBranch br;
      if (bnode.list[0].is_atom && bnode.list[0].atom == "1") {
        br.condition.type = ConditionType::Always;
      } else {
        auto cond = ParseCondition(bnode.list[0]);
        if (!cond)
          continue;
        br.condition = *cond;
      }
      for (size_t j = 1; j < bnode.list.size(); ++j) {
        bool sub_ok = false;
        Action a = ParseAction(bnode.list[j], &sub_ok);
        if (sub_ok)
          br.actions.push_back(std::move(a));
      }
      out.branches.push_back(std::move(br));
    }
    *ok = !out.branches.empty();
  }
  return out;
}

std::shared_ptr<KhiproEngine::Condition> KhiproEngine::ParseCondition(const Sexp &node) const {
  if (node.is_atom || node.list.empty() || !node.list[0].is_atom)
    return nullptr;
  auto out = std::make_shared<Condition>();
  const std::string &head = node.list[0].atom;
  if (head == "1") {
    out->type = ConditionType::Always;
    return out;
  }
  if (head == "=" && node.list.size() >= 3 && node.list[1].is_atom && node.list[2].is_atom) {
    out->type = ConditionType::Equals;
    out->variable = node.list[1].atom;
    out->value = ParseIntOrDefault(node.list[2].atom, 0);
    return out;
  }
  if ((head == "&" || head == "|") && node.list.size() >= 3) {
    auto left = ParseCondition(node.list[1]);
    auto right = ParseCondition(node.list[2]);
    if (!left || !right)
      return nullptr;
    out->type = (head == "&") ? ConditionType::And : ConditionType::Or;
    out->left = std::move(left);
    out->right = std::move(right);
    return out;
  }
  return nullptr;
}

std::pair<const KhiproEngine::MapEntry *, const KhiproEngine::StateRule *>
KhiproEngine::FindMatch(const StateDef &state, std::string_view input, size_t index) const {
  const MapEntry *best_entry = nullptr;
  const StateRule *best_rule = nullptr;
  size_t best_len = 0;
  for (const auto &rule : state.rules) {
    auto it = maps_.find(rule.map_name);
    if (it == maps_.end())
      continue;
    for (const auto &entry : it->second) {
      if (entry.key.size() <= best_len)
        continue;
      if (index + entry.key.size() <= input.size() &&
          input.compare(index, entry.key.size(), entry.key) == 0) {
        best_entry = &entry;
        best_rule = &rule;
        best_len = entry.key.size();
      }
    }
  }
  return {best_entry, best_rule};
}

std::string KhiproEngine::Convert(std::string_view input) const {
  if (!loaded_ || input.empty()) {
    return std::string(input);
  }
  EvalState st;
  ApplyEntryActions(st);

  std::u32string out;
  size_t cursor = 0;
  size_t i = 0;
  while (i < input.size()) {
    auto state_it = states_.find(st.current_state);
    if (state_it == states_.end())
      break;

    auto [entry, rule] = FindMatch(state_it->second, input, i);
    if (!entry || !rule) {
      const unsigned char b0 = static_cast<unsigned char>(input[i]);
      size_t len = 1;
      if ((b0 & 0xE0) == 0xC0 && i + 1 < input.size())
        len = 2;
      else if ((b0 & 0xF0) == 0xE0 && i + 2 < input.size())
        len = 3;
      else if ((b0 & 0xF8) == 0xF0 && i + 3 < input.size())
        len = 4;
      std::u32string cp = unicode::Utf8ToUtf32(input.substr(i, len));
      if (!cp.empty()) {
        out.insert(out.begin() + static_cast<std::ptrdiff_t>(cursor), cp[0]);
        ++cursor;
      }
      i += len;
      if (st.current_state != "init") {
        st.current_state = "init";
        ApplyEntryActions(st);
      }
      continue;
    }

    ExecuteActions(entry->actions, st, out, cursor);
    ExecuteActions(rule->actions, st, out, cursor);
    cursor = std::min(cursor, out.size());
    i += entry->key.size();
  }
  return unicode::Utf32ToUtf8(out);
}

void KhiproEngine::ApplyEntryActions(EvalState &st) const {
  auto it = states_.find(st.current_state);
  if (it == states_.end())
    return;
  std::u32string dummy_out;
  size_t dummy_cursor = 0;
  ExecuteActions(it->second.entry_actions, st, dummy_out, dummy_cursor);
}

void KhiproEngine::ExecuteActions(const std::vector<Action> &actions, EvalState &st,
                                  std::u32string &out, size_t &cursor) const {
  for (const auto &action : actions) {
    switch (action.type) {
    case ActionType::Set: {
      int value = ParseIntOrDefault(action.s2, 0);
      if (auto it = st.vars.find(action.s2); it != st.vars.end()) {
        value = it->second;
      }
      st.vars[action.s1] = value;
      break;
    }
    case ActionType::Insert: {
      std::u32string text = unicode::Utf8ToUtf32(action.s1);
      out.insert(out.begin() + static_cast<std::ptrdiff_t>(cursor), text.begin(), text.end());
      cursor += text.size();
      break;
    }
    case ActionType::Delete: {
      if (cursor == 0 || action.n <= 0)
        break;
      const size_t n = static_cast<size_t>(action.n);
      const size_t start = (cursor > n) ? (cursor - n) : 0;
      if (start < cursor && start < out.size()) {
        const size_t end = std::min(cursor, out.size());
        out.erase(out.begin() + static_cast<std::ptrdiff_t>(start),
                  out.begin() + static_cast<std::ptrdiff_t>(end));
        cursor = start;
      }
      break;
    }
    case ActionType::Move: {
      if (action.flag) {
        cursor = out.size();
      } else {
        const int next = static_cast<int>(cursor) + action.n;
        cursor = static_cast<size_t>(std::clamp(next, 0, static_cast<int>(out.size())));
      }
      break;
    }
    case ActionType::Shift: {
      st.current_state = action.s1;
      ApplyEntryActions(st);
      break;
    }
    case ActionType::Commit:
      break;
    case ActionType::Undo: {
      if (cursor > 0 && !out.empty()) {
        const size_t at = cursor - 1;
        out.erase(out.begin() + static_cast<std::ptrdiff_t>(at));
        cursor = at;
      }
      break;
    }
    case ActionType::Cond: {
      if (EvalCond(action.condition, st)) {
        ExecuteActions(action.actions, st, out, cursor);
      }
      break;
    }
    case ActionType::CondBranch: {
      for (const auto &branch : action.branches) {
        if (EvalCond(branch.condition, st)) {
          ExecuteActions(branch.actions, st, out, cursor);
          break;
        }
      }
      break;
    }
    }
  }
}

bool KhiproEngine::EvalCond(const Condition &cond, const EvalState &st) const {
  switch (cond.type) {
  case ConditionType::Always:
    return true;
  case ConditionType::Equals: {
    auto it = st.vars.find(cond.variable);
    return (it != st.vars.end() ? it->second : 0) == cond.value;
  }
  case ConditionType::And:
    return cond.left && cond.right && EvalCond(*cond.left, st) && EvalCond(*cond.right, st);
  case ConditionType::Or:
    return cond.left && cond.right && (EvalCond(*cond.left, st) || EvalCond(*cond.right, st));
  }
  return false;
}

} // namespace suborno::engine
