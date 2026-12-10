// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
// Derived from BornoTSF khipro-port (Copyright (C) 2026 Jayed Ahsan Saad & Khipro Team)

#pragma once

#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace suborno::engine {

class KhiproEngine {
 public:
  KhiproEngine() = default;
  bool LoadFromFile(const std::string& mimPath);
  bool LoadFromSpec(std::string_view specText);
  bool IsLoaded() const noexcept { return loaded_; }

  std::string Convert(std::string_view input) const;

 private:
  enum class ConditionType { Always, Equals, And, Or };

  struct Condition {
    ConditionType type = ConditionType::Always;
    std::string variable;
    int value = 0;
    std::shared_ptr<Condition> left;
    std::shared_ptr<Condition> right;
  };

  enum class ActionType { Set, Insert, Delete, Move, Shift, Commit, Cond, CondBranch, Undo };

  struct Action;
  struct CondBranch {
    Condition condition;
    std::vector<Action> actions;
  };

  struct Action {
    ActionType type = ActionType::Commit;
    std::string s1;
    std::string s2;
    int n = 0;
    bool flag = false;
    Condition condition;
    std::vector<Action> actions;
    std::vector<CondBranch> branches;
  };

  struct MapEntry {
    std::string key;
    std::vector<Action> actions;
  };

  struct StateRule {
    std::string map_name;
    std::vector<Action> actions;
  };

  struct StateDef {
    std::string name;
    std::vector<Action> entry_actions;
    std::vector<StateRule> rules;
  };

  struct Sexp {
    bool is_atom = true;
    std::string atom;
    std::vector<Sexp> list;
  };

  struct EvalState {
    std::string current_state = "init";
    std::unordered_map<std::string, int> vars;
  };

  class Parser {
   public:
    explicit Parser(std::string_view text) : text_(text) {}
    std::vector<Sexp> ParseAll();

   private:
    bool SkipWs();
    Sexp ReadExpr();
    std::string ReadString();
    std::string ReadAtom();

    static constexpr size_t kMaximumNestingDepth = 128;
    std::string_view text_;
    size_t idx_ = 0;
    size_t depth_ = 0;
  };

  void Build(const std::vector<Sexp>& root);
  void ParseMaps(const std::vector<Sexp>& nodes);
  void ParseStates(const std::vector<Sexp>& nodes);
  Action ParseAction(const Sexp& node, bool* ok) const;
  std::shared_ptr<Condition> ParseCondition(const Sexp& node) const;

  std::pair<const MapEntry*, const StateRule*> FindMatch(const StateDef& state,
                                                         std::string_view input,
                                                         size_t index) const;
  void ApplyEntryActions(EvalState& st) const;
  void ExecuteActions(const std::vector<Action>& actions,
                      EvalState& st,
                      std::u32string& out,
                      size_t& cursor) const;
  bool EvalCond(const Condition& cond, const EvalState& st) const;

  std::unordered_map<std::string, std::vector<MapEntry>> maps_;
  std::unordered_map<std::string, StateDef> states_;
  bool loaded_ = false;
};

}  // namespace suborno::engine
