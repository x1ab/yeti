// Copyright 2015 Google Inc. All rights reserved
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//      http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

// +build ignore

#include "parser.h"

#include <stack>
#include <string_view>
#include <unordered_map>

#include "eval.h"
#include "expr.h"
#include "file.h"
#include "loc.h"
#include "log.h"
#include "stats.h"
#include "stmt.h"
#include "strutil.h"
#include "symtab.h"

class Parser {
  struct IfState {
    // Whether the lines are used, or only skipped.
    bool is_active;
    // No other branch can be used.
    bool is_done;
    bool is_in_else;
  };

  typedef void (Parser::*DirectiveHandler)(std::string_view line,
                                           std::string_view directive);
  typedef std::unordered_map<std::string_view, DirectiveHandler> DirectiveMap;

 public:
  Parser(const Makefile& mk, Evaluator* ev)
      : buf_(mk.buf()),
        parsed_lines_(mk.parsed_lines()),
        ev_(ev),
        loc_(mk.filename().c_str(), 0),
        fixed_lineno_(false) {}

  Parser(std::string_view buf, const Loc& loc, Evaluator* ev)
      : buf_(buf),
        parsed_lines_(NULL),
        ev_(ev),
        loc_(loc),
        fixed_lineno_(true) {}

  void Parse() {
    l_ = 0;

    for (l_ = 0; l_ < buf_.size();) {
      size_t lf_cnt = 0;
      size_t e = FindEndOfLine(&lf_cnt);
      if (!fixed_lineno_)
        loc_.lineno++;
      std::string_view line(buf_.data() + l_, e - l_);
      if (!line.empty() && line.back() == '\r')
        line.remove_suffix(1);
      ParseLine(line);
      if (!fixed_lineno_)
        loc_.lineno += lf_cnt - 1;
      if (e == buf_.size())
        break;

      l_ = e + 1;
    }

    if (!if_stack_.empty())
      ERROR_LOC(Loc(loc_.filename, loc_.lineno + 1), "*** missing `endif'.");
    if (!define_name_.empty())
      ERROR_LOC(Loc(loc_.filename, define_start_line_),
                "*** missing `endef', unterminated `define'.");
  }

 private:
  void Error(const std::string& msg) {
    ev_->set_loc(loc_);
    ev_->Error(msg);
  }

  // Each statement is evaluated before reading the next line, as that can
  // depend on it.
  void Emit(Stmt* stmt) {
    line_stmts_.push_back(stmt);
    LOG("%s", stmt->DebugString().c_str());
    stmt->Eval(ev_);
  }

  // How a line was read.
  enum LineKind { ORDINARY, RECIPE, CONDITION, DEFINITION, NUM_LINE_KINDS };

  size_t LineKey(LineKind kind) const {
    // The `endef' could belong to another `define' the next time.
    size_t pos = kind == DEFINITION ? define_pos_ : l_;
    return pos * NUM_LINE_KINDS + kind;
  }

  const std::vector<Stmt*>* FindParsedLine(LineKind kind) const {
    if (!parsed_lines_)
      return NULL;
    auto found = parsed_lines_->find(LineKey(kind));
    return found == parsed_lines_->end() ? NULL : &found->second;
  }

  // Returns false if this line has not been parsed yet.
  bool EvalParsedLine(LineKind kind) {
    const std::vector<Stmt*>* stmts = FindParsedLine(kind);
    if (!stmts)
      return false;
    for (Stmt* stmt : *stmts) {
      LOG("%s", stmt->DebugString().c_str());
      stmt->Eval(ev_);
    }
    return true;
  }

  // Only called when the line is done, as it can also include its own file.
  void SaveParsedLine(LineKind kind) {
    if (parsed_lines_ && !line_stmts_.empty())
      parsed_lines_->emplace(LineKey(kind), line_stmts_);
    line_stmts_.clear();
  }

  bool IsSkipping() const {
    return !if_stack_.empty() && !if_stack_.top().is_active;
  }

  // Only looks for what can end the skipped part.
  void SkipLine(std::string_view line) {
    if (HandleDirective(line, conditional_directives_))
      return;
    std::string_view directive = GetDirective(line);
    while (directive == "override" || directive == "export" ||
           directive == "private") {
      line = TrimLeftSpace(line.substr(directive.size()));
      directive = GetDirective(line);
    }
    if (directive == "define" && !IsAssignedName(line, directive))
      StartDefine(directive);
  }

  size_t FindEndOfLine(size_t* lf_cnt) {
    return ::FindEndOfLine(buf_, l_, lf_cnt);
  }

  // Joins the continued lines, removes the comment, and replaces `\#' with `#'.
  // This is the first step for every line that's not a recipe, so nothing else
  // needs to know about these.
  std::string_view NormalizeLine(std::string_view line) {
    const bool is_directive =
        make_directives_.count(GetDirective(TrimLeftSpace(line)));
    size_t end = FindThreeOutsideParen(line, '#', '=', ';');
    bool has_comment = false;
    if (end == std::string::npos || line[end] != ';' || is_directive) {
      end = FindOutsideParen(line, '#');
      has_comment = end != std::string::npos;
      line = line.substr(0, end);
      end = line.size();
    }
    // Otherwise the rest is a recipe.
    if (line.substr(0, end).find('\\') == std::string_view::npos)
      return line;

    // Like in GNU make 4.2.1, `\#' is not replaced inside $(...) in rules.
    const size_t sep = FindThreeOutsideParen(line, ':', '=', ';');
    const bool replace_in_ref =
        is_directive ||
        (sep != std::string::npos &&
         (line[sep] == '=' || line.substr(sep, 2) == ":=" ||
          line.substr(sep, 3) == "::="));

    std::string buf;
    size_t ref_end = 0;
    for (size_t i = 0; i < end; i++) {
      if (line[i] == '$' && i >= ref_end && i + 1 < end) {
        ref_end = SkipReference(line, i);
        buf += line[i++];
      }
      if (line[i] != '\\') {
        buf += line[i];
        continue;
      }

      size_t next = line.find_first_not_of('\\', i);
      next = std::min(next, end);
      const size_t count = next - i;
      const std::string_view rest = line.substr(next, end - next);
      if (count % 2 && (HasPrefix(rest, "\n") || HasPrefix(rest, "\r\n"))) {
        buf.append(count / 2, '\\');
        buf.resize(TrimRightSpace(buf).size());
        buf += ' ';
        next = line.find_first_not_of(" \t", line.find('\n', next) + 1);
        next = std::min(next, end);
      } else if (count % 2 && HasPrefix(rest, "#") &&
                 (i >= ref_end || replace_in_ref)) {
        buf.append(count / 2, '\\');
        buf += '#';
        next++;
      } else {
        // Before a comment, a backslash is quoted, too.
        buf.append(rest.empty() && has_comment ? count / 2 : count, '\\');
      }
      i = next - 1;
    }
    buf += line.substr(end);
    return Intern(buf).str();
  }

  void ParseLine(std::string_view line) {
    if (!define_name_.empty()) {
      ParseInsideDefine(line);
      return;
    }

    if (line.empty() || (line.size() == 1 && line[0] == '\r'))
      return;

    current_directive_ = AssignDirective::NONE;

    if (line[0] == '\t' && ev_->IsInRule()) {
      if (IsSkipping() || EvalParsedLine(RECIPE))
        return;
      CommandStmt* stmt = new CommandStmt();
      stmt->set_loc(loc_);
      Loc mutable_loc(loc_);
      stmt->expr = ParseRecipe(&mutable_loc, line.substr(1));
      Emit(stmt);
      SaveParsedLine(RECIPE);
      return;
    }

    if (!IsSkipping() && EvalParsedLine(ORDINARY))
      return;

    line = NormalizeLine(line);
    orig_line_with_directives_ = line;
    line = TrimLeftSpace(line);
    if (line.empty())
      return;

    if (IsSkipping()) {
      SkipLine(line);
      return;
    }

    if (!HandleDirective(line, make_directives_))
      ParseRuleOrAssign(line);
    SaveParsedLine(ORDINARY);
  }

  void ParseRuleOrAssign(std::string_view line) {
    size_t sep = FindThreeOutsideParen(line, ':', '=', ';');
    if (sep == std::string::npos || line[sep] == ';') {
      ParseRule(line, std::string::npos);
    } else if (line[sep] == '=') {
      ParseAssign(line, sep);
    } else if (sep + 1 < line.size() && line[sep + 1] == '=') {
      ParseAssign(line, sep + 1);
    } else if (line.substr(sep, 3) == "::=") {
      ParseAssign(line, sep + 2);
    } else if (line[sep] == ':') {
      ParseRule(line, sep);
    } else {
      CHECK(false);
    }
  }

  void ParseRule(std::string_view line, size_t sep) {
    if (current_directive_ != AssignDirective::NONE) {
      if (IsInExport()) {
        CreateExport(line, true);
        return;
      }
      if (sep != std::string::npos) {
        sep += line.data() - orig_line_with_directives_.data();
      }
      line = orig_line_with_directives_;
    }

    line = TrimLeftSpace(line);
    if (line.empty())
      return;

    if (!orig_line_with_directives_.empty() &&
        orig_line_with_directives_[0] == '\t') {
      Error("*** commands commence before first target.");
      return;
    }

    RuleStmt* rule_stmt = new RuleStmt();
    rule_stmt->set_loc(loc_);
    rule_stmt->has_colon = sep != std::string::npos;

    size_t found = FindTwoOutsideParen(line.substr(sep + 1), '=', ';');
    Loc mutable_loc(loc_);
    if (found != std::string::npos) {
      found += sep + 1;
      std::string_view lhs = TrimSpace(line.substr(0, found));
      std::string_view var_name;
      if (line[found] == '=') {
        if (line[sep + 1] == ':')  // A double-colon rule
          sep++;
        var_name = ParseModifiers(line, sep + 1, found, rule_stmt);
      }
      if (!CheckVarName(var_name)) {
        delete rule_stmt;
        return;
      }
      if (line[found] == '=') {
        // Leave out the modifiers and the operator.
        rule_stmt->lhs = Value::NewExpr(
            loc_, ParseExpr(&mutable_loc, line.substr(0, sep + 1)),
            Value::NewLiteral(" "), ParseExpr(&mutable_loc, var_name));
      } else {
        rule_stmt->lhs = ParseExpr(&mutable_loc, lhs);
      }
      if (line[found] == ';') {
        rule_stmt->sep = RuleStmt::SEP_SEMICOLON;
      } else if (line[found] == '=') {
        if (line.size() > (found + 2) && line[found + 1] == '$' &&
            line[found + 2] == '=') {
          rule_stmt->sep = RuleStmt::SEP_FINALEQ;
          found += 2;
        } else {
          rule_stmt->sep = RuleStmt::SEP_EQ;
        }
      }
      std::string_view rhs = TrimLeftSpace(line.substr(found + 1));
      if (rule_stmt->sep == RuleStmt::SEP_SEMICOLON) {
        rule_stmt->rhs = ParseRecipe(&mutable_loc, rhs);
      } else {
        rule_stmt->rhs = ParseExpr(&mutable_loc, rhs);
      }
      rule_stmt->orig_rhs = rhs;
    } else {
      rule_stmt->lhs = ParseExpr(&mutable_loc, line);
      rule_stmt->sep = RuleStmt::SEP_NULL;
      rule_stmt->rhs = NULL;
    }
    Emit(rule_stmt);
  }

  // Removes |word| from the beginning of |s|, if it's followed by another one.
  static bool ConsumeModifier(std::string_view word, std::string_view* s) {
    if (!HasPrefix(*s, word) || s->size() == word.size() ||
        !isspace((*s)[word.size()]))
      return false;
    *s = TrimLeftSpace(s->substr(word.size()));
    return true;
  }

  // Finds the modifiers and the operator in a target-specific assignment,
  // between |begin| and the `=' at |equal|. Like in GNU make, they can't come
  // from a variable. Returns the rest of the name.
  static std::string_view ParseModifiers(std::string_view line,
                                         size_t begin,
                                         size_t equal,
                                         RuleStmt* stmt) {
    std::string_view name;
    if (begin == equal)
      return name;
    std::string_view rhs;
    ParseAssignStatement(line.substr(begin), equal - begin, &name, &rhs,
                         &stmt->op);
    while (true) {
      if (ConsumeModifier("override", &name))
        stmt->is_override = true;
      else if (ConsumeModifier("export", &name))
        stmt->is_export = true;
      else if (ConsumeModifier("private", &name))
        stmt->is_private = true;
      else
        return name;
    }
  }

  // Only literal spaces are invalid, expanded ones are OK.
  bool CheckVarName(std::string_view name) {
    if (FindTwoOutsideParen(name, ' ', '\t') == std::string::npos)
      return true;
    Error("*** invalid variable name '" + std::string(name) + "'.");
    return false;
  }

  void ParseAssign(std::string_view line, size_t separator_pos) {
    if (separator_pos == 0) {
      Error("*** empty variable name ***");
      return;
    }
    std::string_view lhs;
    std::string_view rhs;
    AssignOp op;
    ParseAssignStatement(line, separator_pos, &lhs, &rhs, &op);

    // `export' accepts a list of names.
    if (!IsInExport() && !CheckVarName(lhs))
      return;

    // If rhs starts with '$=', this is 'final assignment',
    // e.g., a combination of the assignment and
    //  .KATI_READONLY := <lhs>
    // statement. Note that we assume that ParseAssignStatement
    // trimmed the left
    bool is_final = (rhs.size() >= 2 && rhs[0] == '$' && rhs[1] == '=');
    if (is_final) {
      rhs = TrimLeftSpace(rhs.substr(2));
    }

    AssignStmt* stmt = new AssignStmt();
    Loc mutable_loc(loc_);
    stmt->set_loc(loc_);
    stmt->lhs = ParseExpr(&mutable_loc, lhs);
    stmt->rhs = ParseExpr(&mutable_loc, rhs);
    stmt->orig_rhs = rhs;
    stmt->op = op;
    stmt->directive = current_directive_;
    stmt->is_final = is_final;
    Emit(stmt);
  }

  void ParseInclude(std::string_view line, std::string_view directive) {
    IncludeStmt* stmt = new IncludeStmt();
    stmt->set_loc(loc_);
    Loc mutable_loc(loc_);
    stmt->expr = ParseExpr(&mutable_loc, line);
    stmt->should_exist = directive[0] == 'i';
    Emit(stmt);
  }

  void ParseDefine(std::string_view line, std::string_view) {
    // An optional assignment operator can follow the name (GNU make 3.82+).
    define_op_ = AssignOp::EQ;
    size_t sep = FindOutsideParen(line, '=');
    if (sep == 0) {
      line = std::string_view();
    } else if (sep != std::string::npos) {
      std::string_view rest;
      ParseAssignStatement(line, sep, &line, &rest, &define_op_);
      if (!line.empty() && line.back() == ':') {
        Error("*** unsupported assignment operator in `define' directive.");
      }
      if (!rest.empty()) {
        WARN_LOC(loc_, "extraneous text after `define' directive");
      }
    }
    if (line.empty()) {
      Error("*** empty variable name.");
      return;
    }
    StartDefine(line);
  }

  void StartDefine(std::string_view name) {
    define_name_ = name;
    define_pos_ = l_;
    num_define_nest_ = 1;
    define_start_ = 0;
    define_start_line_ = loc_.lineno;
  }

  void ParseInsideDefine(std::string_view line) {
    line = TrimLeftSpace(line);
    std::string_view directive = GetDirective(line);
    if (directive == "define")
      num_define_nest_++;
    else if (directive == "endef")
      num_define_nest_--;
    if (num_define_nest_ > 0) {
      if (define_start_ == 0)
        define_start_ = l_;
      return;
    }

    const std::string_view name = define_name_;
    define_name_ = std::string_view();
    if (IsSkipping() || EvalParsedLine(DEFINITION))
      return;

    std::string_view rest = TrimRightSpace(
        TrimLeftSpace(NormalizeLine(line).substr(sizeof("endef") - 1)));
    if (!rest.empty()) {
      WARN_LOC(loc_, "extraneous text after `endef' directive");
    }

    AssignStmt* stmt = new AssignStmt();
    stmt->set_loc(Loc(loc_.filename, define_start_line_));
    Loc mutable_loc(stmt->loc());
    stmt->lhs = ParseExpr(&mutable_loc, name);
    mutable_loc.lineno++;
    std::string_view rhs;
    if (define_start_)
      rhs = buf_.substr(define_start_, l_ - define_start_ - 1);
    stmt->rhs = ParseExpr(&mutable_loc, rhs);
    stmt->orig_rhs = rhs;
    stmt->op = define_op_;
    stmt->directive = current_directive_;
    Emit(stmt);
    SaveParsedLine(DEFINITION);
  }

  void EnterIf(IfStmt* stmt) {
    if (parsed_lines_)
      parsed_lines_->emplace(LineKey(CONDITION),
                             std::vector<Stmt*>{stmt});
    bool is_true = ev_->EvalIf(stmt);
    if_stack_.push({is_true, is_true, false});
  }

  // Returns false if the condition has to be parsed.
  bool EnterKnownIf() {
    if (IsSkipping()) {
      if_stack_.push({false, true, false});
      return true;
    }
    const std::vector<Stmt*>* stmts = FindParsedLine(CONDITION);
    if (!stmts)
      return false;
    EnterIf(static_cast<IfStmt*>(stmts->front()));
    return true;
  }

  void ParseIfdef(std::string_view line, std::string_view directive) {
    if (EnterKnownIf())
      return;
    IfStmt* stmt = new IfStmt();
    stmt->set_loc(loc_);
    stmt->op = directive[2] == 'n' ? CondOp::IFNDEF : CondOp::IFDEF;
    Loc mutable_loc(loc_);
    stmt->lhs = ParseExpr(&mutable_loc, line);
    stmt->rhs = NULL;
    EnterIf(stmt);
  }

  bool ParseIfEqCond(std::string_view s, IfStmt* stmt) {
    if (s.empty()) {
      return false;
    }

    Loc mutable_loc(loc_);
    if (s[0] == '(' && s[s.size() - 1] == ')') {
      s = s.substr(1, s.size() - 2);
      char terms[] = {',', '\0'};
      size_t n;
      stmt->lhs =
          ParseExprImpl(&mutable_loc, s, terms, ParseExprOpt::NORMAL, &n, true);
      if (n >= s.size() || s[n] != ',')
        return false;
      s = TrimLeftSpace(s.substr(n + 1));
      stmt->rhs =
          ParseExprImpl(&mutable_loc, s, NULL, ParseExprOpt::NORMAL, &n);
      s = TrimLeftSpace(s.substr(std::min(n, s.size())));
    } else {
      for (int i = 0; i < 2; i++) {
        if (s.empty())
          return false;
        char quote = s[0];
        if (quote != '\'' && quote != '"')
          return false;
        size_t end = s.find(quote, 1);
        if (end == std::string::npos)
          return false;
        Value* v =
            ParseExpr(&mutable_loc, s.substr(1, end - 1), ParseExprOpt::NORMAL);
        if (i == 0)
          stmt->lhs = v;
        else
          stmt->rhs = v;
        s = TrimLeftSpace(s.substr(end + 1));
      }
    }
    if (!s.empty()) {
      WARN_LOC(loc_, "extraneous text after `ifeq' directive");
      return true;
    }
    return true;
  }

  void ParseIfeq(std::string_view line, std::string_view directive) {
    if (EnterKnownIf())
      return;
    IfStmt* stmt = new IfStmt();
    stmt->set_loc(loc_);
    stmt->op = directive[2] == 'n' ? CondOp::IFNEQ : CondOp::IFEQ;

    if (!ParseIfEqCond(line, stmt)) {
      Error("*** invalid syntax in conditional.");
      return;
    }

    EnterIf(stmt);
  }

  void ParseElse(std::string_view line, std::string_view) {
    if (!CheckIfStack("else"))
      return;
    IfState& st = if_stack_.top();
    if (st.is_in_else) {
      Error("*** only one `else' per conditional.");
      return;
    }

    std::string_view next_if = TrimLeftSpace(line);
    if (else_if_directives_.count(GetDirective(next_if))) {
      if (st.is_done) {
        st.is_active = false;
      } else {
        // The next condition takes the place of this.
        if_stack_.pop();
        HandleDirective(next_if, else_if_directives_);
      }
      return;
    }
    if (!next_if.empty())
      WARN_LOC(loc_, "extraneous text after `else' directive");
    st.is_in_else = true;
    st.is_active = !st.is_done;
    st.is_done = true;
  }

  void ParseEndif(std::string_view line, std::string_view) {
    if (!CheckIfStack("endif"))
      return;
    if (!line.empty()) {
      Error("extraneous text after `endif` directive");
      return;
    }
    if_stack_.pop();
  }

  bool IsInExport() const {
    return (static_cast<int>(current_directive_) &
            static_cast<int>(AssignDirective::EXPORT));
  }

  void CreateExport(std::string_view line, bool is_export) {
    ExportStmt* stmt = new ExportStmt;
    stmt->set_loc(loc_);
    Loc mutable_loc(loc_);
    stmt->expr = ParseExpr(&mutable_loc, line);
    stmt->is_export = is_export;
    Emit(stmt);
  }

  void ParseOverride(std::string_view line, std::string_view) {
    current_directive_ = static_cast<AssignDirective>(
        (static_cast<int>(current_directive_) |
         static_cast<int>(AssignDirective::OVERRIDE)));
    if (HandleDirective(line, assign_directives_))
      return;
    ParseRuleOrAssign(line);
  }

  void ParseExport(std::string_view line, std::string_view) {
    current_directive_ = static_cast<AssignDirective>(
        (static_cast<int>(current_directive_) |
         static_cast<int>(AssignDirective::EXPORT)));
    if (HandleDirective(line, assign_directives_))
      return;
    // The assignment also exports it.
    ParseRuleOrAssign(line);
  }

  void ParseUnexport(std::string_view line, std::string_view) {
    CreateExport(line, false);
  }
  bool CheckIfStack(const char* keyword) {
    if (if_stack_.empty()) {
      Error(StringPrintf("*** extraneous `%s'.", keyword));
      return false;
    }
    return true;
  }

  std::string_view GetDirective(std::string_view line) {
    if (line.size() < shortest_directive_len_)
      return std::string_view();
    std::string_view prefix = line.substr(0, longest_directive_len_ + 1);
    size_t space_index = prefix.find_first_of(" \t#");
    return prefix.substr(0, space_index);
  }

  // Like in GNU make, anything can be a variable name if there's an assignment
  // operator after it.
  static bool IsAssignedName(std::string_view line, std::string_view name) {
    std::string_view rest = TrimLeftSpace(line.substr(name.size()));
    for (const char* op : {"=", ":=", "::=", "+=", "?=", "!="}) {
      if (HasPrefix(rest, op))
        return true;
    }
    return false;
  }

  bool HandleDirective(std::string_view line,
                       const DirectiveMap& directive_map) {
    std::string_view directive = GetDirective(line);
    auto found = directive_map.find(directive);
    if (found == directive_map.end() || IsAssignedName(line, directive))
      return false;

    std::string_view rest = TrimLeftSpace(line.substr(directive.size()));
    // After these, it can be the end of a value.
    if (directive != "override" && directive != "export")
      rest = TrimRightSpace(rest);
    (this->*found->second)(rest, directive);
    return true;
  }

  std::string_view buf_;
  size_t l_;
  Makefile::ParsedLines* parsed_lines_;
  std::vector<Stmt*> line_stmts_;
  Evaluator* ev_;

  std::string_view define_name_;
  AssignOp define_op_ = AssignOp::EQ;
  int num_define_nest_ = 0;
  size_t define_pos_;
  size_t define_start_;
  int define_start_line_;

  std::string_view orig_line_with_directives_;
  AssignDirective current_directive_;

  std::stack<IfState> if_stack_;

  Loc loc_;
  bool fixed_lineno_;

  const static DirectiveMap make_directives_;
  const static DirectiveMap conditional_directives_;
  const static DirectiveMap else_if_directives_;
  const static DirectiveMap assign_directives_;
  const static size_t shortest_directive_len_;
  const static size_t longest_directive_len_;
};

void EvalMakefile(const Makefile& mk, Evaluator* ev) {
  Evaluator::ScopedRead read(ev);
  Parser(mk, ev).Parse();
}

void EvalText(std::string_view buf, const Loc& loc, Evaluator* ev) {
  Evaluator::ScopedRead read(ev);
  Parser(buf, loc, ev).Parse();
}

const Parser::DirectiveMap Parser::make_directives_ = {
    {"include", &Parser::ParseInclude},   {"-include", &Parser::ParseInclude},
    {"sinclude", &Parser::ParseInclude},  {"define", &Parser::ParseDefine},
    {"ifdef", &Parser::ParseIfdef},       {"ifndef", &Parser::ParseIfdef},
    {"ifeq", &Parser::ParseIfeq},         {"ifneq", &Parser::ParseIfeq},
    {"else", &Parser::ParseElse},         {"endif", &Parser::ParseEndif},
    {"override", &Parser::ParseOverride}, {"export", &Parser::ParseExport},
    {"unexport", &Parser::ParseUnexport}};

const Parser::DirectiveMap Parser::conditional_directives_ = {
    {"ifdef", &Parser::ParseIfdef}, {"ifndef", &Parser::ParseIfdef},
    {"ifeq", &Parser::ParseIfeq},   {"ifneq", &Parser::ParseIfeq},
    {"else", &Parser::ParseElse},   {"endif", &Parser::ParseEndif}};

const Parser::DirectiveMap Parser::else_if_directives_ = {
    {"ifdef", &Parser::ParseIfdef},
    {"ifndef", &Parser::ParseIfdef},
    {"ifeq", &Parser::ParseIfeq},
    {"ifneq", &Parser::ParseIfeq},
};

const Parser::DirectiveMap Parser::assign_directives_ = {
    {"define", &Parser::ParseDefine},
    {"export", &Parser::ParseExport},
    {"override", &Parser::ParseOverride},
};

const size_t Parser::shortest_directive_len_ = []() {
  size_t result = 9999;
  for (auto p : Parser::make_directives_) {
    size_t len = p.first.size();
    result = std::min(len, result);
  }
  return result;
}();

const size_t Parser::longest_directive_len_ = []() {
  size_t result = 0;
  for (auto p : Parser::make_directives_) {
    size_t len = p.first.size();
    result = std::max(len, result);
  }
  return result;
}();

void ParseAssignStatement(std::string_view line,
                          size_t sep,
                          std::string_view* lhs,
                          std::string_view* rhs,
                          AssignOp* op) {
  CHECK(sep != 0);
  *op = AssignOp::EQ;
  size_t lhs_end = sep;
  switch (line[sep - 1]) {
    case ':':
      lhs_end--;
      if (lhs_end > 0 && line[lhs_end - 1] == ':')  // `::=' is the same as `:=', as in GNU make (#25)
        lhs_end--;
      *op = AssignOp::COLON_EQ;
      break;
    case '+':
      lhs_end--;
      *op = AssignOp::PLUS_EQ;
      break;
    case '?':
      lhs_end--;
      *op = AssignOp::QUESTION_EQ;
      break;
    case '!':
      lhs_end--;
      *op = AssignOp::SHELL_EQ;
      break;
  }
  *lhs = TrimSpace(line.substr(0, lhs_end));
  *rhs = TrimLeftSpace(line.substr(std::min(sep + 1, line.size())));
}
