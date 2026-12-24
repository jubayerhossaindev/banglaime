// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
//
// Clean-room Khipro (.mim) interpreter. The layout data it executes
// (resources/layouts/phonetic/bn-khipro.mim) is MIT-licensed,
// Copyright (c) 2024 rank_coder; see the notice retained in that file.
//
// Pipeline: an iterative scanner builds an arena of syntax nodes, a compiler
// lowers the arena into an immutable Program (per-state key tries plus
// variant-based instructions), and Convert() runs a short-lived session over
// that program. Nothing here is shared with earlier implementations.

#include "KhiproEngine.h"

#include "Unicode.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iosfwd>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

namespace suborno::engine {
namespace {

// Safety bounds for untrusted rule files. A specification beyond any bound is
// rejected as a whole; the previously loaded program keeps serving.
constexpr std::size_t kMaxSpecBytes = std::size_t{16} * 1024U * 1024U;
constexpr std::size_t kMaxNodeDepth = 128U;
constexpr std::size_t kMaxNodeCount = 500000U;
// Execution bounds for one action run. State entry actions can shift
// into another state whose entry actions shift back, so without a
// bound a crafted spec loops forever on a single keystroke, growing
// the frame stack without limit. Legitimate rules nest a handful of
// frames (conditional nesting is already capped by kMaxNodeDepth).
constexpr std::size_t kMaxRunFrames = 1024U;
constexpr std::size_t kMaxRunInstructions = 1000000U;

// Parses a whole-token decimal integer. Anything else (trailing junk, empty,
// out of int range) yields the fallback instead of an error, matching the
// permissive numeric handling the rule format relies on.
int IntegerOr(std::string_view token, int fallback) {
  if (token.empty()) {
    return fallback;
  }
  std::size_t pos = 0;
  bool negative = false;
  if (token[pos] == '+' || token[pos] == '-') {
    negative = token[pos] == '-';
    ++pos;
  }
  if (pos == token.size()) {
    return fallback;
  }
  long long magnitude = 0;
  for (; pos < token.size(); ++pos) {
    const char c = token[pos];
    if (c < '0' || c > '9') {
      return fallback;
    }
    magnitude = (magnitude * 10) + (c - '0');
    if (magnitude > 2147483648LL) {
      return fallback;
    }
  }
  const long long value = negative ? -magnitude : magnitude;
  if (value < -2147483648LL || value > 2147483647LL) {
    return fallback;
  }
  return static_cast<int>(value);
}

// ---------------------------------------------------------------------------
// Syntax arena
//
// Every atom and list becomes one Node in a flat vector; lists reference
// their children by arena index. The scanner is iterative, so hostile nesting
// is bounded by kMaxNodeDepth rather than by the call stack.
// ---------------------------------------------------------------------------

struct Node {
  bool isList = false;
  std::string atom;
  std::vector<std::uint32_t> children;
};

class SpecScanner {
public:
  explicit SpecScanner(std::string_view text) : text_(text) {}

  // Returns the arena indices of the top-level forms. Throws
  // std::runtime_error on any malformed input.
  std::vector<std::uint32_t> Scan() {
    std::vector<std::uint32_t> roots;
    std::vector<std::uint32_t> openLists;
    while (SkipTrivia()) {
      const char c = text_[pos_];
      if (c == ')') {
        if (openLists.empty()) {
          throw std::runtime_error("closing parenthesis without a matching opening one");
        }
        pos_ += 1;
        openLists.pop_back();
        continue;
      }
      // Depth counts enclosing lists: a top-level form sits at depth 0.
      if (openLists.size() > kMaxNodeDepth) {
        throw std::runtime_error("specification nests deeper than the safety limit");
      }
      if (nodes_.size() >= kMaxNodeCount) {
        throw std::runtime_error("specification has more nodes than the safety limit");
      }
      const auto index = static_cast<std::uint32_t>(nodes_.size());
      nodes_.emplace_back();
      if (openLists.empty()) {
        roots.push_back(index);
      } else {
        nodes_[openLists.back()].children.push_back(index);
      }
      if (c == '(') {
        nodes_[index].isList = true;
        pos_ += 1;
        openLists.push_back(index);
      } else if (c == '"') {
        nodes_[index].atom = ReadQuoted();
      } else {
        nodes_[index].atom = ReadBare();
      }
    }
    if (!openLists.empty()) {
      throw std::runtime_error("specification ends inside an unclosed list");
    }
    return roots;
  }

  [[nodiscard]] const std::vector<Node> &Nodes() const {
    return nodes_;
  }

private:
  // Skips whitespace and ";;" line comments. Returns false at end of input.
  bool SkipTrivia() {
    while (pos_ < text_.size()) {
      const char c = text_[pos_];
      if (std::isspace(static_cast<unsigned char>(c)) != 0) {
        pos_ += 1;
        continue;
      }
      if (c == ';' && pos_ + 1 < text_.size() && text_[pos_ + 1] == ';') {
        while (pos_ < text_.size() && text_[pos_] != '\n') {
          pos_ += 1;
        }
        continue;
      }
      return true;
    }
    return false;
  }

  // Quoted atoms support exactly two escapes, \\ and \"; any other escape,
  // or running out of input, makes the whole specification invalid.
  std::string ReadQuoted() {
    std::string value;
    pos_ += 1; // opening quote
    while (pos_ < text_.size()) {
      const char c = text_[pos_];
      if (c == '"') {
        pos_ += 1;
        return value;
      }
      if (c == '\\') {
        if (pos_ + 1 >= text_.size()) {
          throw std::runtime_error("quoted atom ends in a dangling escape");
        }
        const char escaped = text_[pos_ + 1];
        if (escaped != '\\' && escaped != '"') {
          throw std::runtime_error("unsupported escape in quoted atom");
        }
        value.push_back(escaped);
        pos_ += 2;
        continue;
      }
      value.push_back(c);
      pos_ += 1;
    }
    throw std::runtime_error("quoted atom is never closed");
  }

  // A bare atom runs until whitespace or a parenthesis. Quote characters in
  // the middle of a bare atom are ordinary characters.
  std::string ReadBare() {
    const std::size_t start = pos_;
    while (pos_ < text_.size()) {
      const char c = text_[pos_];
      if (std::isspace(static_cast<unsigned char>(c)) != 0 || c == '(' || c == ')') {
        break;
      }
      pos_ += 1;
    }
    return std::string(text_.substr(start, pos_ - start));
  }

  std::string_view text_;
  std::size_t pos_ = 0;
  std::vector<Node> nodes_;
};

// ---------------------------------------------------------------------------
// Compiled program
// ---------------------------------------------------------------------------

struct Condition;
using ConditionPtr = std::shared_ptr<const Condition>;

struct AlwaysTrue {};
struct VariableEquals {
  std::string variable;
  int value = 0;
};
struct BothHold {
  ConditionPtr left;
  ConditionPtr right;
};
struct EitherHolds {
  ConditionPtr left;
  ConditionPtr right;
};

struct Condition {
  std::variant<AlwaysTrue, VariableEquals, BothHold, EitherHolds> kind;
};

struct Instruction;
using InstructionList = std::vector<Instruction>;

struct AssignVariable {
  std::string variable;
  // Either an integer literal or the name of another variable to copy; the
  // choice is made at run time, when the variable table is known.
  std::string source;
};
struct InsertText {
  std::u32string text; // decoded once, at compile time
};
struct EraseBeforeCursor {
  int count = 0;
};
struct MoveCursor {
  std::optional<int> delta; // empty means "jump to the end of the text"
};
struct EnterState {
  std::string state;
};
struct CommitText {};
struct UndoLast {};
struct Conditional {
  struct Branch {
    Condition condition;
    InstructionList body;
  };
  std::vector<Branch> branches;
};

struct Instruction {
  std::variant<AssignVariable, InsertText, EraseBeforeCursor, MoveCursor, EnterState, CommitText,
               UndoLast, Conditional>
      kind;
};

// One key binding from a named map, in declaration order.
struct Binding {
  std::string key;
  InstructionList body;
};

// What fires when a key matches inside a state: the binding's own actions,
// then the actions attached to the state rule that referenced its map.
struct MatchTarget {
  const InstructionList *bindingBody = nullptr;
  const InstructionList *ruleBody = nullptr;
  std::size_t keyLength = 0;
};

// Byte-wise trie over every key reachable from one state. Walking the input
// once finds the longest matching key; the first declaration wins ties
// because an occupied terminal is never overwritten.
struct KeyTrie {
  struct Vertex {
    std::unordered_map<char, std::uint32_t> edges;
    std::optional<MatchTarget> terminal;
  };
  std::vector<Vertex> vertices{Vertex{}}; // vertex 0 is the root

  void Add(std::string_view key, MatchTarget target) {
    std::uint32_t at = 0;
    for (const char byte : key) {
      auto [edge, inserted] =
          vertices[at].edges.try_emplace(byte, static_cast<std::uint32_t>(vertices.size()));
      if (inserted) {
        vertices.emplace_back();
      }
      at = edge->second;
    }
    if (!vertices[at].terminal.has_value()) {
      vertices[at].terminal = target;
    }
  }

  [[nodiscard]] std::optional<MatchTarget> LongestMatch(std::string_view input,
                                                        std::size_t from) const {
    std::optional<MatchTarget> best;
    std::uint32_t at = 0;
    for (std::size_t i = from; i < input.size(); ++i) {
      const auto edge = vertices[at].edges.find(input[i]);
      if (edge == vertices[at].edges.end()) {
        break;
      }
      at = edge->second;
      if (vertices[at].terminal.has_value()) {
        best = vertices[at].terminal;
      }
    }
    return best;
  }
};

struct StateRule {
  std::string mapName;
  InstructionList body;
};

struct State {
  InstructionList onEntry;
  std::vector<StateRule> rules;
  KeyTrie keys; // built once every map is known
};

} // namespace

struct khipro_detail::Program {
  std::unordered_map<std::string, std::vector<Binding>> maps;
  std::unordered_map<std::string, State> states;
};

namespace {

// ---------------------------------------------------------------------------
// Compiler: arena -> Program. Unrecognised shapes are skipped rather than
// rejected, exactly as the format's tolerant reading requires; only scanner
// errors and a specification with no states at all fail a load.
// ---------------------------------------------------------------------------

class Compiler {
public:
  // Non-owning pointers (never null: both come from references) rather than
  // reference members, so the compiler stays assignable.
  Compiler(const std::vector<Node> &nodes, khipro_detail::Program &program)
      : nodes_(&nodes), program_(&program) {}

  void Compile(const std::vector<std::uint32_t> &roots) {
    for (const std::uint32_t root : roots) {
      const Node &node = (*nodes_)[root];
      const std::string *head = HeadAtom(node);
      if (head == nullptr) {
        continue;
      }
      if (*head == "map") {
        CompileMaps(node);
      } else if (*head == "state") {
        CompileStates(node);
      }
      // Other top-level forms (input-method, description, title, ...) are
      // metadata for other consumers and carry no conversion behaviour.
    }
    LinkStateKeys();
  }

private:
  // The leading atom of a list, or nullptr when the node is an atom, an empty
  // list, or a list headed by another list.
  [[nodiscard]] const std::string *HeadAtom(const Node &node) const {
    if (!node.isList || node.children.empty()) {
      return nullptr;
    }
    const Node &head = (*nodes_)[node.children.front()];
    return head.isList ? nullptr : &head.atom;
  }

  [[nodiscard]] const Node &Child(const Node &node, std::size_t index) const {
    return (*nodes_)[node.children[index]];
  }

  void CompileMaps(const Node &mapBlock) {
    for (std::size_t i = 1; i < mapBlock.children.size(); ++i) {
      const Node &mapNode = Child(mapBlock, i);
      const std::string *name = HeadAtom(mapNode);
      if (name == nullptr) {
        continue;
      }
      // Repeated blocks for one map accumulate bindings in order.
      std::vector<Binding> &bindings = program_->maps[*name];
      for (std::size_t j = 1; j < mapNode.children.size(); ++j) {
        if (std::optional<Binding> binding = CompileBinding(Child(mapNode, j))) {
          bindings.push_back(std::move(*binding));
        }
      }
    }
  }

  [[nodiscard]] std::optional<Binding> CompileBinding(const Node &entry) const {
    if (!entry.isList || entry.children.empty()) {
      return std::nullopt;
    }
    Binding binding;
    const Node &keyNode = Child(entry, 0);
    if (!keyNode.isList) {
      binding.key = keyNode.atom;
    } else if (const std::string *keyHead = HeadAtom(keyNode)) {
      // A parenthesised key names a special key; only BackSpace is bound to
      // a control character, everything else matches its literal name.
      binding.key = (*keyHead == "BackSpace") ? std::string("\b") : *keyHead;
    }
    if (binding.key.empty()) {
      return std::nullopt;
    }
    // Bare atoms after the key are output text; the last one wins and is
    // emitted after every action, wherever it was written. Parenthesised
    // items are actions and run in written order.
    std::string output;
    for (std::size_t i = 1; i < entry.children.size(); ++i) {
      const Node &item = Child(entry, i);
      if (!item.isList) {
        output = item.atom;
      } else if (std::optional<Instruction> action = CompileAction(item)) {
        binding.body.push_back(std::move(*action));
      }
    }
    if (!output.empty()) {
      binding.body.push_back(Instruction{InsertText{unicode::Utf8ToUtf32(output)}});
    }
    return binding;
  }

  void CompileStates(const Node &stateBlock) {
    for (std::size_t i = 1; i < stateBlock.children.size(); ++i) {
      const Node &stateNode = Child(stateBlock, i);
      const std::string *name = HeadAtom(stateNode);
      if (name == nullptr) {
        continue;
      }
      State state;
      for (std::size_t j = 1; j < stateNode.children.size(); ++j) {
        const Node &item = Child(stateNode, j);
        const std::string *head = HeadAtom(item);
        if (head == nullptr) {
          continue;
        }
        if (*head == "t") {
          state.onEntry = CompileActionList(item, 1);
        } else {
          state.rules.push_back(StateRule{.mapName = *head, .body = CompileActionList(item, 1)});
        }
      }
      // A later definition of the same state replaces the earlier one.
      program_->states[*name] = std::move(state);
    }
  }

  [[nodiscard]] InstructionList CompileActionList(const Node &node, std::size_t firstChild) const {
    InstructionList actions;
    for (std::size_t i = firstChild; i < node.children.size(); ++i) {
      if (std::optional<Instruction> action = CompileAction(Child(node, i))) {
        actions.push_back(std::move(*action));
      }
    }
    return actions;
  }

  // Reads an atom child, or nullptr when absent or not an atom.
  [[nodiscard]] const std::string *AtomChild(const Node &node, std::size_t index) const {
    if (index >= node.children.size()) {
      return nullptr;
    }
    const Node &child = Child(node, index);
    return child.isList ? nullptr : &child.atom;
  }

  [[nodiscard]] bool IsConditionalAction(const Node &node) const {
    const std::string *head = HeadAtom(node);
    return head != nullptr && *head == "cond" && node.children.size() >= 2;
  }

  // Compiles one action. A "cond" action nests branch bodies that may
  // themselves hold "cond" actions; an explicit frame stack walks that
  // nesting instead of recursing, so depth lives on the heap (bounded by the
  // scanner's node limit) rather than on the call stack. Branches and body
  // actions are compiled in exactly the written order, an unreadable guard
  // drops its whole branch, and a "cond" with no surviving branch is not an
  // action at all.
  [[nodiscard]] std::optional<Instruction> CompileAction(const Node &node) const {
    if (!IsConditionalAction(node)) {
      return CompileLeafAction(node);
    }
    // One frame per open "cond" (accumulating its branches) or per open
    // branch (accumulating its body). A branch frame always sits directly
    // above the "cond" frame that opened it, and a nested "cond" frame
    // directly above the branch frame whose body it belongs to.
    struct Frame {
      const Node *node = nullptr;
      std::size_t nextChild = 0;
      bool isConditional = false;
      Conditional conditional;
      Conditional::Branch branch;
    };
    std::vector<Frame> stack;
    stack.push_back(Frame{
        .node = &node,
        .nextChild = 1,
        .isConditional = true,
        .conditional = {},
        .branch = {},
    });
    while (!stack.empty()) {
      Frame &frame = stack.back();
      if (frame.isConditional) {
        if (frame.nextChild >= frame.node->children.size()) {
          std::optional<Instruction> completed;
          if (!frame.conditional.branches.empty()) {
            completed = Instruction{std::move(frame.conditional)};
          }
          stack.pop_back();
          if (stack.empty()) {
            return completed;
          }
          if (completed.has_value()) {
            stack.back().branch.body.push_back(std::move(*completed));
          }
          continue;
        }
        const Node &branchNode = Child(*frame.node, frame.nextChild);
        frame.nextChild += 1;
        if (!branchNode.isList || branchNode.children.empty()) {
          continue;
        }
        std::optional<Condition> condition;
        const Node &guard = Child(branchNode, 0);
        if (!guard.isList && guard.atom == "1") {
          condition = Condition{AlwaysTrue{}};
        } else if (const ConditionPtr parsed = CompileCondition(guard)) {
          condition = *parsed;
        } else {
          continue; // an unreadable guard drops the whole branch
        }
        Frame branchFrame{
            .node = &branchNode,
            .nextChild = 1,
            .isConditional = false,
            .conditional = {},
            .branch = {},
        };
        branchFrame.branch.condition = std::move(*condition);
        stack.push_back(std::move(branchFrame));
        continue;
      }
      // Branch frame: compile its body actions in written order.
      if (frame.nextChild >= frame.node->children.size()) {
        Conditional::Branch completed = std::move(frame.branch);
        stack.pop_back();
        stack.back().conditional.branches.push_back(std::move(completed));
        continue;
      }
      const Node &item = Child(*frame.node, frame.nextChild);
      frame.nextChild += 1;
      if (IsConditionalAction(item)) {
        stack.push_back(Frame{
            .node = &item,
            .nextChild = 1,
            .isConditional = true,
            .conditional = {},
            .branch = {},
        });
      } else if (std::optional<Instruction> action = CompileLeafAction(item)) {
        frame.branch.body.push_back(std::move(*action));
      }
    }
    return std::nullopt; // unreachable: the root frame returns above
  }

  // Every action except "cond", which CompileAction's frame stack handles.
  [[nodiscard]] std::optional<Instruction> CompileLeafAction(const Node &node) const {
    const std::string *head = HeadAtom(node);
    if (head == nullptr) {
      return std::nullopt;
    }
    const std::string *arg = AtomChild(node, 1);

    if (*head == "set") {
      const std::string *value = AtomChild(node, 2);
      if (arg == nullptr || value == nullptr) {
        return std::nullopt;
      }
      return Instruction{AssignVariable{.variable = *arg, .source = *value}};
    }
    if (*head == "insert") {
      if (arg == nullptr) {
        return std::nullopt;
      }
      std::string_view text = *arg;
      if (text.size() > 1 && text.front() == '?') {
        text.remove_prefix(1); // ?X denotes the literal character X
      }
      return Instruction{InsertText{unicode::Utf8ToUtf32(text)}};
    }
    if (*head == "delete") {
      if (arg == nullptr) {
        return std::nullopt;
      }
      const std::optional<int> count = DeleteCount(*arg);
      if (!count.has_value()) {
        return std::nullopt;
      }
      return Instruction{EraseBeforeCursor{*count}};
    }
    if (*head == "move") {
      if (arg == nullptr) {
        return std::nullopt;
      }
      return Instruction{MoveCursor{MoveDelta(*arg)}};
    }
    if (*head == "shift") {
      if (arg == nullptr) {
        return std::nullopt;
      }
      return Instruction{EnterState{*arg}};
    }
    if (*head == "commit") {
      return Instruction{CommitText{}};
    }
    if (*head == "undo") {
      return Instruction{UndoLast{}};
    }
    return std::nullopt;
  }

  // "@<" erases one character, "@-N" erases N (a bare "@-" means one, and a
  // non-numeric tail also falls back to one); a plain number is taken as-is.
  // Non-positive results are not actions at all.
  static std::optional<int> DeleteCount(std::string_view token) {
    int count = 0;
    if (token == "@<") {
      count = 1;
    } else if (token.starts_with("@-")) {
      const std::string_view tail = token.substr(2);
      count = tail.empty() ? 1 : IntegerOr(tail, 1);
    } else {
      count = IntegerOr(token, 0);
    }
    if (count <= 0) {
      return std::nullopt;
    }
    return count;
  }

  // "@>" jumps to the end, "@<"/"@+" step one character, "@-N" steps back N;
  // anything else is read as a signed step, defaulting to no movement.
  static std::optional<int> MoveDelta(std::string_view token) {
    if (token == "@>") {
      return std::nullopt;
    }
    if (token == "@<") {
      return -1;
    }
    if (token == "@+") {
      return 1;
    }
    if (token.starts_with("@-")) {
      const std::string_view tail = token.substr(2);
      const long long steps = tail.empty() ? 1 : IntegerOr(tail, 1);
      return static_cast<int>(std::clamp<long long>(-steps, -2147483647LL, 2147483647LL));
    }
    return IntegerOr(token, 0);
  }

  // Compiles a guard tree ("&"/"|" nodes over "1" and "=" leaves) with an
  // explicit stack instead of recursion. Both operands of a node are always
  // compiled, and an unreadable operand drops the whole guard, exactly as a
  // recursive reading would.
  [[nodiscard]] ConditionPtr CompileCondition(const Node &node) const {
    struct Frame {
      const Node *node = nullptr;
      std::size_t stage = 0; // 0: enter, 1: left operand done, 2: right done
      bool isBoth = false;
      ConditionPtr left;
    };
    std::vector<Frame> stack;
    stack.push_back(Frame{.node = &node, .stage = 0, .isBoth = false, .left = nullptr});
    ConditionPtr completed;
    while (!stack.empty()) {
      Frame &frame = stack.back();
      const std::string *head = HeadAtom(*frame.node);
      if (frame.stage == 0) {
        if (head != nullptr && (*head == "&" || *head == "|") && frame.node->children.size() >= 3) {
          const Node *leftNode = &Child(*frame.node, 1);
          frame.stage = 1;
          frame.isBoth = *head == "&";
          stack.push_back(Frame{.node = leftNode, .stage = 0, .isBoth = false, .left = nullptr});
          continue;
        }
        completed = nullptr;
        if (head != nullptr && *head == "1") {
          completed = std::make_shared<const Condition>(Condition{AlwaysTrue{}});
        } else if (head != nullptr && *head == "=") {
          const std::string *variable = AtomChild(*frame.node, 1);
          const std::string *value = AtomChild(*frame.node, 2);
          if (variable != nullptr && value != nullptr) {
            completed = std::make_shared<const Condition>(
                Condition{VariableEquals{.variable = *variable, .value = IntegerOr(*value, 0)}});
          }
        }
        stack.pop_back();
        continue;
      }
      if (frame.stage == 1) {
        frame.left = completed;
        const Node *rightNode = &Child(*frame.node, 2);
        frame.stage = 2;
        stack.push_back(Frame{.node = rightNode, .stage = 0, .isBoth = false, .left = nullptr});
        continue;
      }
      const ConditionPtr right = completed;
      completed = nullptr;
      if (frame.left != nullptr && right != nullptr) {
        if (frame.isBoth) {
          completed = std::make_shared<const Condition>(
              Condition{BothHold{.left = frame.left, .right = right}});
        } else {
          completed = std::make_shared<const Condition>(
              Condition{EitherHolds{.left = frame.left, .right = right}});
        }
      }
      stack.pop_back();
    }
    return completed;
  }

  // Resolves every state's rules against the final maps. Rules are linked in
  // written order, so for an identical key the earliest rule wins.
  void LinkStateKeys() {
    for (auto &[name, state] : program_->states) {
      (void)name;
      for (const StateRule &rule : state.rules) {
        const auto map = program_->maps.find(rule.mapName);
        if (map == program_->maps.end()) {
          continue;
        }
        for (const Binding &binding : map->second) {
          state.keys.Add(binding.key, MatchTarget{
                                          .bindingBody = &binding.body,
                                          .ruleBody = &rule.body,
                                          .keyLength = binding.key.size(),
                                      });
        }
      }
    }
  }

  const std::vector<Node> *nodes_;
  khipro_detail::Program *program_;
};

// ---------------------------------------------------------------------------
// Session: one Convert() call over an immutable program.
// ---------------------------------------------------------------------------

struct Session {
  // Non-owning and never null (set from the loaded program); a pointer
  // rather than a reference member keeps the session assignable.
  const khipro_detail::Program *program = nullptr;
  std::string state = "init";
  std::unordered_map<std::string, int> variables;
  std::u32string text;
  std::size_t cursor = 0;
};

// Evaluates a guard tree with an explicit stack instead of recursion,
// keeping the original short-circuiting: a missing operand makes the whole
// node false, "&" stops at a false left operand, "|" at a true one.
bool Holds(const Condition &condition, const Session &session) {
  struct Frame {
    const Condition *condition;
    std::size_t stage; // 0: enter, 1: left operand done, 2: right done
    bool isBoth;
    const Condition *right;
  };
  std::vector<Frame> stack;
  stack.push_back(Frame{.condition = &condition, .stage = 0, .isBoth = false, .right = nullptr});
  bool completed = false;
  while (!stack.empty()) {
    Frame &frame = stack.back();
    const auto *both = std::get_if<BothHold>(&frame.condition->kind);
    const auto *either = std::get_if<EitherHolds>(&frame.condition->kind);
    if (frame.stage == 0) {
      if (both == nullptr && either == nullptr) {
        if (const auto *equals = std::get_if<VariableEquals>(&frame.condition->kind)) {
          const auto found = session.variables.find(equals->variable);
          const int current = found == session.variables.end() ? 0 : found->second;
          completed = current == equals->value;
        } else {
          completed = true; // AlwaysTrue, the only remaining alternative
        }
        stack.pop_back();
        continue;
      }
      const Condition *left = both != nullptr ? both->left.get() : either->left.get();
      const Condition *right = both != nullptr ? both->right.get() : either->right.get();
      if (left == nullptr || right == nullptr) {
        completed = false;
        stack.pop_back();
        continue;
      }
      frame.stage = 1;
      frame.isBoth = both != nullptr;
      frame.right = right;
      stack.push_back(Frame{.condition = left, .stage = 0, .isBoth = false, .right = nullptr});
      continue;
    }
    if (frame.stage == 1) {
      if ((frame.isBoth && !completed) || (!frame.isBoth && completed)) {
        stack.pop_back(); // short-circuited; the left result stands
        continue;
      }
      const Condition *right = frame.right;
      frame.stage = 2;
      stack.push_back(Frame{.condition = right, .stage = 0, .isBoth = false, .right = nullptr});
      continue;
    }
    // The left operand did not decide the node, so the right operand's
    // result, already in `completed`, is the node's result.
    stack.pop_back();
  }
  return completed;
}

// One open instruction list on the session's explicit stack. Conditional
// bodies and state entry actions become new frames instead of recursive
// calls, in exactly the order recursion would have run them. Entry frames
// run against their own scratch buffer: their variable assignments and
// state changes persist, but any text they insert or erase is discarded.
struct RunFrame {
  const InstructionList *actions = nullptr;
  std::size_t next = 0;
  std::u32string *text = nullptr;
  std::size_t *cursor = nullptr;
  std::u32string scratchText;
  std::size_t scratchCursor = 0;
};

// Queues the current state's entry actions, or nothing when the state is
// undefined. Frames live in a deque so that references to them, and an entry
// frame's pointers to its own scratch buffer, stay valid when nested frames
// are pushed.
void PushEntryFrame(std::deque<RunFrame> &stack, const Session &session) {
  if (stack.size() >= kMaxRunFrames) {
    return; // entry-action shift cycle: the state stands, entry is skipped
  }
  const auto state = session.program->states.find(session.state);
  if (state == session.program->states.end()) {
    return;
  }
  stack.push_back(RunFrame{
      .actions = &state->second.onEntry,
      .next = 0,
      .text = nullptr,
      .cursor = nullptr,
      .scratchText = {},
      .scratchCursor = 0,
  });
  RunFrame &frame = stack.back();
  frame.text = &frame.scratchText;
  frame.cursor = &frame.scratchCursor;
}

void RunFrameStack(std::deque<RunFrame> &stack, Session &session) {
  std::size_t budget = kMaxRunInstructions;
  while (!stack.empty()) {
    if (budget == 0) {
      return; // shift cycle or runaway rule: stop, keep text so far
    }
    --budget;
    RunFrame &frame = stack.back();
    if (frame.next >= frame.actions->size()) {
      stack.pop_back();
      continue;
    }
    const Instruction &instruction = (*frame.actions)[frame.next];
    frame.next += 1;
    std::u32string &text = *frame.text;
    std::size_t &cursor = *frame.cursor;
    if (const auto *assign = std::get_if<AssignVariable>(&instruction.kind)) {
      int value = IntegerOr(assign->source, 0);
      if (const auto found = session.variables.find(assign->source);
          found != session.variables.end()) {
        value = found->second;
      }
      session.variables[assign->variable] = value;
    } else if (const auto *insert = std::get_if<InsertText>(&instruction.kind)) {
      text.insert(text.begin() + static_cast<std::ptrdiff_t>(cursor), insert->text.begin(),
                  insert->text.end());
      cursor += insert->text.size();
    } else if (const auto *erase = std::get_if<EraseBeforeCursor>(&instruction.kind)) {
      if (cursor != 0 && erase->count > 0) {
        const auto count = static_cast<std::size_t>(erase->count);
        const std::size_t from = cursor > count ? cursor - count : 0;
        const std::size_t to = std::min(cursor, text.size());
        if (from < to) {
          text.erase(text.begin() + static_cast<std::ptrdiff_t>(from),
                     text.begin() + static_cast<std::ptrdiff_t>(to));
          cursor = from;
        }
      }
    } else if (const auto *move = std::get_if<MoveCursor>(&instruction.kind)) {
      if (!move->delta.has_value()) {
        cursor = text.size();
      } else {
        const long long wanted = static_cast<long long>(cursor) + *move->delta;
        cursor = static_cast<std::size_t>(
            std::clamp<long long>(wanted, 0, static_cast<long long>(text.size())));
      }
    } else if (const auto *enter = std::get_if<EnterState>(&instruction.kind)) {
      session.state = enter->state;
      PushEntryFrame(stack, session);
    } else if (std::get_if<CommitText>(&instruction.kind) != nullptr) {
      // Composition is already materialised in the session text.
    } else if (std::get_if<UndoLast>(&instruction.kind) != nullptr) {
      if (cursor > 0 && !text.empty()) {
        text.erase(text.begin() + static_cast<std::ptrdiff_t>(cursor - 1));
        cursor -= 1;
      }
    } else if (const auto *conditional = std::get_if<Conditional>(&instruction.kind)) {
      for (const Conditional::Branch &branch : conditional->branches) {
        if (Holds(branch.condition, session)) {
          if (stack.size() >= kMaxRunFrames) {
            break;
          }
          stack.push_back(RunFrame{
              .actions = &branch.body,
              .next = 0,
              .text = &text,
              .cursor = &cursor,
              .scratchText = {},
              .scratchCursor = 0,
          });
          break;
        }
      }
    }
  }
}

void RunEntryActions(Session &session) {
  std::deque<RunFrame> stack;
  PushEntryFrame(stack, session);
  RunFrameStack(stack, session);
}

void RunActions(const InstructionList &actions, Session &session, std::u32string &text,
                std::size_t &cursor) {
  std::deque<RunFrame> stack;
  stack.push_back(RunFrame{
      .actions = &actions,
      .next = 0,
      .text = &text,
      .cursor = &cursor,
      .scratchText = {},
      .scratchCursor = 0,
  });
  RunFrameStack(stack, session);
}

// A program Convert() can actually run: an "init" state exists (the
// session starts there; without it every input was silently dropped)
// and every shift names a defined state (shifting into an undefined
// state dropped the rest of the input). Checked over map bindings,
// state entry actions and state rules, conditional branches included.
bool ProgramIsRunnable(const khipro_detail::Program &program) {
  if (!program.states.contains("init")) {
    return false;
  }
  std::vector<const InstructionList *> pending;
  for (const auto &[name, bindings] : program.maps) {
    (void)name;
    for (const Binding &binding : bindings) {
      pending.push_back(&binding.body);
    }
  }
  for (const auto &[name, state] : program.states) {
    (void)name;
    pending.push_back(&state.onEntry);
    for (const StateRule &rule : state.rules) {
      pending.push_back(&rule.body);
    }
  }
  while (!pending.empty()) {
    const InstructionList *actions = pending.back();
    pending.pop_back();
    for (const Instruction &instruction : *actions) {
      if (const auto *enter = std::get_if<EnterState>(&instruction.kind)) {
        if (!program.states.contains(enter->state)) {
          return false;
        }
      } else if (const auto *conditional = std::get_if<Conditional>(&instruction.kind)) {
        for (const Conditional::Branch &branch : conditional->branches) {
          pending.push_back(&branch.body);
        }
      }
    }
  }
  return true;
}

// Length of the UTF-8 unit starting at `from`, judged by its lead byte and
// by how much input remains. Continuation bytes are not inspected here; the
// decoder substitutes U+FFFD for anything malformed.
std::size_t Utf8UnitLength(std::string_view input, std::size_t from) {
  const auto lead = static_cast<unsigned char>(input[from]);
  const std::size_t remaining = input.size() - from;
  if ((lead & 0xE0U) == 0xC0U && remaining > 1) {
    return 2;
  }
  if ((lead & 0xF0U) == 0xE0U && remaining > 2) {
    return 3;
  }
  if ((lead & 0xF8U) == 0xF0U && remaining > 3) {
    return 4;
  }
  return 1;
}

} // namespace

KhiproEngine::KhiproEngine() = default;
KhiproEngine::~KhiproEngine() = default;
KhiproEngine::KhiproEngine(const KhiproEngine &other) = default;
KhiproEngine &KhiproEngine::operator=(const KhiproEngine &other) = default;
KhiproEngine::KhiproEngine(KhiproEngine &&other) noexcept = default;
KhiproEngine &KhiproEngine::operator=(KhiproEngine &&other) noexcept = default;

bool KhiproEngine::LoadFromFile(const std::string &mimPath) {
  // The path arrives as UTF-8; going through char8_t keeps non-ASCII install
  // locations intact on Windows instead of reinterpreting them as ANSI.
  const std::filesystem::path path(
      reinterpret_cast<const char8_t *>(mimPath.data()),
      reinterpret_cast<const char8_t *>(mimPath.data() + mimPath.size()));
  std::error_code sizeError;
  const std::uintmax_t fileSize = std::filesystem::file_size(path, sizeError);
  if (sizeError || fileSize == 0 || fileSize > kMaxSpecBytes) {
    return false;
  }
  std::ifstream stream(path, std::ios::binary);
  if (!stream.is_open()) {
    return false;
  }
  std::string spec(static_cast<std::size_t>(fileSize), '\0');
  stream.read(spec.data(), static_cast<std::streamsize>(spec.size()));
  const bool readWholeFile = stream.gcount() == static_cast<std::streamsize>(spec.size()) &&
                             stream.peek() == std::char_traits<char>::eof();
  if (!readWholeFile) {
    return false;
  }
  return LoadFromSpec(spec);
}

bool KhiproEngine::LoadFromSpec(std::string_view specText) {
  if (specText.empty() || specText.size() > kMaxSpecBytes) {
    return false;
  }
  try {
    SpecScanner scanner(specText);
    const std::vector<std::uint32_t> roots = scanner.Scan();
    auto candidate = std::make_shared<khipro_detail::Program>();
    Compiler compiler(scanner.Nodes(), *candidate);
    compiler.Compile(roots);
    if (!ProgramIsRunnable(*candidate)) {
      return false; // no init state, or a shift into an undefined state
    }
    program_ = std::move(candidate);
    return true;
  } catch (...) {
    return false; // malformed spec or allocation failure: keep the old program
  }
}

std::string KhiproEngine::Convert(std::string_view input) const {
  if (program_ == nullptr || input.empty()) {
    return std::string(input);
  }
  Session session{
      .program = program_.get(),
      .state = "init",
      .variables = {},
      .text = {},
      .cursor = 0,
  };
  RunEntryActions(session);

  std::size_t pos = 0;
  while (pos < input.size()) {
    const auto state = program_->states.find(session.state);
    if (state == program_->states.end()) {
      break; // shifted into an undefined state: remaining input is dropped
    }
    const std::optional<MatchTarget> match = state->second.keys.LongestMatch(input, pos);
    if (!match.has_value()) {
      // Unbound input passes through one UTF-8 unit at a time, inserted at
      // the cursor, and the machine falls back to the initial state.
      const std::size_t length = Utf8UnitLength(input, pos);
      const std::u32string decoded = unicode::Utf8ToUtf32(input.substr(pos, length));
      if (!decoded.empty()) {
        session.text.insert(session.text.begin() + static_cast<std::ptrdiff_t>(session.cursor),
                            decoded.front());
        session.cursor += 1;
      }
      pos += length;
      if (session.state != "init") {
        session.state = "init";
        RunEntryActions(session);
      }
      continue;
    }
    RunActions(*match->bindingBody, session, session.text, session.cursor);
    RunActions(*match->ruleBody, session, session.text, session.cursor);
    session.cursor = std::min(session.cursor, session.text.size());
    pos += match->keyLength;
  }
  return unicode::Utf32ToUtf8(session.text);
}

} // namespace suborno::engine
