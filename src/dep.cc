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

#include "dep.h"

#include <algorithm>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <unordered_map>
#include <unordered_set>

#include "eval.h"
#include "fileutil.h"
#include "flags.h"
#include "log.h"
#include "rule.h"
#include "stats.h"
#include "stringprintf.h"
#include "strutil.h"
#include "symtab.h"
#include "timeutil.h"
#include "var.h"

namespace {

static std::vector<std::unique_ptr<DepNode>> g_dep_node_pool;

// The value of a target-specific variable set with +=: the old value, which can
// be inherited from a parent target, and the appended one. Both are expanded
// only when the variable is used.
class AppendedValue : public Value {
 public:
  // Does not take ownership of |old_var| and |v|.
  AppendedValue(const Loc& loc, const Var* old_var, const Value* v)
      : Value(loc), old_var_(old_var), v_(v) {}

  virtual bool IsFunc(Evaluator* ev) const override {
    return old_var_->IsFunc(ev) || v_->IsFunc(ev);
  }

  virtual void Eval(Evaluator* ev, std::string* s) const override {
    ev->CheckStack();
    const size_t orig_size = s->size();
    old_var_->Eval(ev, s);
    if (s->size() > orig_size)
      *s += ' ';
    v_->Eval(ev, s);
  }

  virtual std::string DebugString_() const override {
    return StringPrintf("AppendedValue(%s, %s)",
                        old_var_->DebugString().c_str(),
                        DebugString(v_).c_str());
  }

 private:
  const Var* old_var_;
  const Value* v_;
};

static Symbol ReplaceSuffix(Symbol s, Symbol newsuf) {
  std::string r{StripExt(s.str())};
  r += '.';
  r += newsuf.str();
  return Intern(r);
}

void ApplyOutputPattern(const Rule& r,
                        Symbol output,
                        const std::vector<Symbol>& inputs,
                        std::vector<Symbol>* out_inputs) {
  if (inputs.empty())
    return;
  if (r.is_suffix_rule) {
    for (Symbol input : inputs) {
      out_inputs->push_back(ReplaceSuffix(output, input));
    }
    return;
  }
  if (r.output_patterns.empty()) {
    copy(inputs.begin(), inputs.end(), back_inserter(*out_inputs));
    return;
  }
  CHECK(r.output_patterns.size() == 1);
  Pattern pat(r.output_patterns[0].str());
  for (Symbol input : inputs) {
    std::string buf;
    pat.AppendSubst(output.str(), input.str(), &buf);
    out_inputs->push_back(Intern(buf));
  }
}

// One of the targets of an implicit rule.
struct ImplicitRuleTarget {
  const Rule* rule;
  Symbol pattern;
  size_t index;  // In the order of the definitions.
};

// Whether an implicit rule like |rule|, but defined later, is a replacement for
// it, like in GNU make. (For that, it can only have that single target, but it
// doesn't matter which prerequisites are order-only.)
static bool IsReplacedBy(const Rule& rule, const Rule& later) {
  if (rule.output_patterns.size() != 1)
    return false;
  auto all_inputs = [](const Rule& r) {
    std::vector<Symbol> inputs(r.inputs);
    inputs.insert(inputs.end(), r.order_only_inputs.begin(),
                  r.order_only_inputs.end());
    return inputs;
  };
  return all_inputs(rule) == all_inputs(later);
}

class RuleTrie {
  struct Entry {
    ImplicitRuleTarget target;
    std::string_view suffix;
  };

 public:
  RuleTrie() {}
  ~RuleTrie() {
    for (auto& p : children_)
      delete p.second;
  }

  // Also removes what |target| replaces. A rule without a recipe does only that.
  void Add(std::string_view name, const ImplicitRuleTarget& target) {
    if (name.empty() || name[0] == '%') {
      rules_.erase(std::remove_if(rules_.begin(), rules_.end(),
                                  [&](const Entry& ent) {
                                    return ent.target.pattern ==
                                               target.pattern &&
                                           IsReplacedBy(*ent.target.rule,
                                                        *target.rule);
                                  }),
                   rules_.end());
      if (!target.rule->cmds.empty())
        rules_.push_back({target, name});
      return;
    }
    const char c = name[0];
    auto p = children_.emplace(c, nullptr);
    if (p.second) {
      p.first->second = new RuleTrie();
    }
    p.first->second->Add(name.substr(1), target);
  }

  void Get(std::string_view name,
           std::vector<ImplicitRuleTarget>* targets) const {
    for (const Entry& ent : rules_) {
      if ((ent.suffix.empty() && name.empty()) ||
          HasSuffix(name, ent.suffix.substr(1))) {
        targets->push_back(ent.target);
      }
    }
    if (name.empty())
      return;
    auto found = children_.find(name[0]);
    if (found != children_.end()) {
      found->second->Get(name.substr(1), targets);
    }
  }

  size_t size() const {
    size_t r = rules_.size();
    for (const auto& c : children_)
      r += c.second->size();
    return r;
  }

 private:
  std::vector<Entry> rules_;
  std::unordered_map<char, RuleTrie*> children_;
};

bool IsSuffixRule(Symbol output) {
  if (output.empty() || !IsSpecialTarget(output))
    return false;
  const std::string_view rest = std::string_view(output.str()).substr(1);
  size_t dot_index = rest.find('.');
  // If there is only a single dot or the third dot, this is not a
  // suffix rule.
  if (dot_index == std::string::npos ||
      rest.substr(dot_index + 1).find('.') != std::string::npos) {
    return false;
  }
  return true;
}

struct RuleMerger {
  std::vector<const Rule*> rules;
  std::vector<std::pair<Symbol, RuleMerger*>> implicit_outputs;
  std::vector<Symbol> validations;
  const Rule* primary_rule;
  const RuleMerger* parent;
  Symbol parent_sym;
  Loc parent_loc;
  bool is_double_colon;

  RuleMerger()
      : primary_rule(nullptr), parent(nullptr), is_double_colon(false) {}

  void AddImplicitOutput(Symbol output, RuleMerger* merger) {
    implicit_outputs.push_back(std::make_pair(output, merger));
  }

  void AddValidation(Symbol validation) { validations.push_back(validation); }

  // |recipe| is that of |merger|, which can be an implicit rule.
  void SetImplicitOutput(Symbol output,
                         Symbol p,
                         const RuleMerger* merger,
                         const Rule* recipe) {
    if (!recipe) {
      ERROR("*** implicit output `%s' on phony target `%s'", output.c_str(),
            p.c_str());
    }
    if (parent) {
      ERROR_LOC(recipe->cmd_loc(),
                "*** implicit output `%s' of `%s' was already defined by `%s' "
                "at %s:%d",
                output.c_str(), p.c_str(), parent_sym.c_str(),
                LOCF(parent_loc));
    }
    if (primary_rule) {
      ERROR_LOC(primary_rule->cmd_loc(),
                "*** implicit output `%s' may not have commands",
                output.c_str());
    }
    parent = merger;
    parent_sym = p;
    parent_loc = recipe->cmd_loc();
  }

  void AddRule(Symbol output, const Rule* r) {
    if (rules.empty()) {
      is_double_colon = r->is_double_colon;
    } else if (is_double_colon != r->is_double_colon) {
      ERROR_LOC(r->loc, "*** target file `%s' has both : and :: entries.",
                output.c_str());
    }

    if (primary_rule && !r->cmds.empty() && !IsSuffixRule(output) &&
        !r->is_double_colon) {
      if (g_flags.werror_overriding_commands) {
        ERROR_LOC(r->cmd_loc(),
                  "*** overriding commands for target `%s', previously defined "
                  "at %s:%d",
                  output.c_str(), LOCF(primary_rule->cmd_loc()));
      } else {
        WARN_LOC(r->cmd_loc(), "warning: overriding commands for target `%s'",
                 output.c_str());
        WARN_LOC(primary_rule->cmd_loc(),
                 "warning: ignoring old commands for target `%s'",
                 output.c_str());
      }
      primary_rule = r;
    }
    if (!primary_rule && !r->cmds.empty()) {
      primary_rule = r;
    }

    rules.push_back(r);
  }

  void FillDepNodeFromRule(Symbol output, const Rule* r, DepNode* n) const {
    if (is_double_colon)
      copy(r->cmds.begin(), r->cmds.end(), back_inserter(n->cmds));

    ApplyOutputPattern(*r, output, r->inputs, &n->actual_inputs);
    ApplyOutputPattern(*r, output, r->order_only_inputs,
                       &n->actual_order_only_inputs);

    if (r->output_patterns.size() >= 1) {
      CHECK(r->output_patterns.size() == 1);
      n->output_pattern = r->output_patterns[0];
    }
  }

  void FillDepNodeLoc(const Rule* r, DepNode* n) const {
    n->loc = r->loc;
    if (!r->cmds.empty() && r->cmd_lineno)
      n->loc.lineno = r->cmd_lineno;
  }

  void FillDepNode(Symbol output, const Rule* pattern_rule, DepNode* n) const {
    if (primary_rule) {
      CHECK(!pattern_rule);
      FillDepNodeFromRule(output, primary_rule, n);
      FillDepNodeLoc(primary_rule, n);
      n->cmds = primary_rule->cmds;
    } else if (pattern_rule) {
      FillDepNodeFromRule(output, pattern_rule, n);
      FillDepNodeLoc(pattern_rule, n);
      n->cmds = pattern_rule->cmds;
    }

    for (const Rule* r : rules) {
      if (r == primary_rule)
        continue;
      FillDepNodeFromRule(output, r, n);
      if (n->loc.filename == NULL)
        n->loc = r->loc;
    }

    SymbolSet all_outputs = SymbolSet();
    all_outputs.insert(output);

    for (auto& implicit_output : implicit_outputs) {
      n->implicit_outputs.push_back(implicit_output.first);
      all_outputs.insert(implicit_output.first);
      for (const Rule* r : implicit_output.second->rules) {
        FillDepNodeFromRule(output, r, n);
      }
    }

    for (auto& validation : validations) {
      n->actual_validations.push_back(validation);
    }
  }
};

}  // namespace

DepNode::DepNode(Symbol o, bool p, bool r, bool s)
    : output(o),
      has_rule(false),
      is_default_target(false),
      is_phony(p),
      is_restat(r),
      is_sandboxed(s),
      rule_vars(NULL),
      depfile_var(NULL),
      ninja_pool_var(NULL),
      tags_var(NULL) {}

class DepBuilder {
 public:
  DepBuilder(Evaluator* ev,
             const std::vector<const Rule*>& rules,
             const std::unordered_map<Symbol, Vars*>& rule_vars)
      : ev_(ev),
        rule_vars_(rule_vars),
        pattern_assigns_(ev->pattern_assigns()),
        implicit_rules_(new RuleTrie()),
        depfile_var_name_(Intern(".KATI_DEPFILE")),
        implicit_outputs_var_name_(Intern(".KATI_IMPLICIT_OUTPUTS")),
        ninja_pool_var_name_(Intern(".KATI_NINJA_POOL")),
        validations_var_name_(Intern(".KATI_VALIDATIONS")),
        tags_var_name_(Intern(".KATI_TAGS")) {
    std::stable_sort(pattern_assigns_.begin(), pattern_assigns_.end(),
                     [](const TargetAssign& a, const TargetAssign& b) {
                       return a.target.str().size() < b.target.str().size();
                     });
    ScopedTimeReporter tr("make dep (populate)");
    PopulateRules(rules);
    // TODO?
    // LOG_STAT("%zu variables", ev->mutable_vars()->size());
    LOG_STAT("%zu explicit rules", rules_.size());
    LOG_STAT("%zu implicit rules", implicit_rules_->size());
    LOG_STAT("%zu suffix rules", suffix_rules_.size());

    HandleSpecialTargets();
  }

  void HandleSpecialTargets() {
    Loc loc;
    std::vector<Symbol> targets;

    if (GetRuleInputs(Intern(".PHONY"), &targets, &loc)) {
      for (Symbol t : targets)
        phony_.insert(t);
    }
    if (GetRuleInputs(Intern(".KATI_RESTAT"), &targets, &loc)) {
      for (Symbol t : targets)
        restat_.insert(t);
    }
    if (GetRuleInputs(Intern(".KATI_SANDBOXED"), &targets, &loc)) {
      for (Symbol t : targets)
        sandboxed_.insert(t);
    }
    if (GetRuleInputs(Intern(".SUFFIXES"), &targets, &loc)) {
      if (targets.empty()) {
        suffix_rules_.clear();
      } else {
        WARN_LOC(loc, "kati doesn't support .SUFFIXES with prerequisites");
      }
    }

    // Note we can safely ignore .DELETE_ON_ERROR for --ninja mode.
    static const char* kUnsupportedBuiltinTargets[] = {".DEFAULT",
                                                       ".PRECIOUS",
                                                       ".INTERMEDIATE",
                                                       ".SECONDARY",
                                                       ".SECONDEXPANSION",
                                                       ".IGNORE",
                                                       ".LOW_RESOLUTION_TIME",
                                                       ".SILENT",
                                                       ".EXPORT_ALL_VARIABLES",
                                                       ".NOTPARALLEL",
                                                       ".ONESHELL",
                                                       NULL};
    for (const char** p = kUnsupportedBuiltinTargets; *p; p++) {
      if (GetRuleInputs(Intern(*p), &targets, &loc)) {
        WARN_LOC(loc, "kati doesn't support %s", *p);
      }
    }
  }

  ~DepBuilder() {}

  void Build(std::vector<Symbol> targets, std::vector<NamedDepNode>* nodes) {
    if (!first_rule_.IsValid()) {
      ERROR("*** No targets.");
    }

    if (!g_flags.gen_all_targets && targets.empty()) {
      targets.push_back(first_rule_);
    }
    if (g_flags.gen_all_targets) {
      SymbolSet non_root_targets;
      for (const auto& p : rules_) {
        if (IsSpecialTarget(p.first))
          continue;
        for (const Rule* r : p.second.rules) {
          for (Symbol t : r->inputs)
            non_root_targets.insert(t);
          for (Symbol t : r->order_only_inputs)
            non_root_targets.insert(t);
        }
      }

      for (const auto& p : rules_) {
        Symbol t = p.first;
        if (!non_root_targets.exists(t) && !IsSpecialTarget(t)) {
          targets.push_back(p.first);
        }
      }
    }

    // TODO: LogStats?

    for (Symbol target : targets) {
      cur_rule_vars_.reset(new Vars);
      ev_->set_current_scope(cur_rule_vars_.get());
      DepNode* n = BuildPlan(target, Intern(""));
      nodes->push_back({target, n});
      ev_->set_current_scope(NULL);
      cur_rule_vars_.reset(NULL);
    }
  }

 private:
  bool Exists(Symbol target) {
    if (rules_.find(target) != rules_.end() || phony_.exists(target) ||
        ::Exists(target.str()))
      return true;
    auto found = graph_outputs_.find(target);
    return found != graph_outputs_.end() && found->second > 0;
  }

  bool GetRuleInputs(Symbol s, std::vector<Symbol>* o, Loc* l) {
    auto found = rules_.find(s);
    if (found == rules_.end())
      return false;

    o->clear();
    CHECK(!found->second.rules.empty());
    *l = found->second.rules.front()->loc;
    for (const Rule* r : found->second.rules) {
      for (Symbol i : r->inputs)
        o->push_back(i);
    }
    return true;
  }

  void PopulateRules(const std::vector<const Rule*>& rules) {
    for (const Rule* rule : rules) {
      if (rule->outputs.empty()) {
        PopulateImplicitRule(rule);
      } else {
        PopulateExplicitRule(rule);
      }
    }
    for (auto& p : suffix_rules_) {
      reverse(p.second.begin(), p.second.end());
    }
    PopulateGraphVars();
  }

  // A target with variables that change the dependency graph.
  struct GraphTarget {
    explicit GraphTarget(Symbol t) : node(t, false, false, false) {}

    // Only has what the variables can depend on.
    DepNode node;
    const Rule* recipe = nullptr;
    std::shared_ptr<Rule> pattern_rule;
    std::vector<Symbol> implicit_outputs;
    std::vector<Symbol> validations;
  };

  // Handles the variables that change the dependency graph.
  void PopulateGraphVars() {
    std::vector<GraphTarget> targets;
    for (const auto& [target, vars] : rule_vars_) {
      if (vars->Lookup(implicit_outputs_var_name_)->IsDefined() ||
          vars->Lookup(validations_var_name_)->IsDefined())
        targets.emplace_back(target);
    }
    std::sort(targets.begin(), targets.end(),
              [](const GraphTarget& a, const GraphTarget& b) {
                return a.node.output.str() < b.node.output.str();
              });
    // Those with their own recipes don't depend on the others.
    std::stable_partition(
        targets.begin(), targets.end(), [this](const GraphTarget& t) {
          const RuleMerger* merger = LookupRuleMerger(t.node.output);
          return merger && merger->primary_rule;
        });

    // The implicit outputs of a target can change which implicit rule is used
    // for another one, and so its implicit outputs, too. So, nothing is final
    // until all of them agree. Without a loop, each round settles at least one.
    size_t num_rounds = 0;
    for (bool changed = true; changed; num_rounds++) {
      changed = false;
      for (GraphTarget& t : targets) {
        if (!UpdateGraphTarget(&t))
          continue;
        changed = true;
        if (num_rounds > targets.size()) {
          ERROR("*** the rule for `%s' depends on its own implicit outputs",
                t.node.output.c_str());
        }
      }
    }
    // PickRule() may have marked the other outputs of implicit rules.
    done_.clear();
    chained_rules_.clear();
    graph_outputs_.clear();

    for (GraphTarget& t : targets) {
      const Symbol target = t.node.output;
      if (!t.recipe) {
        // It can still have validations, if there's a rule for it.
        const RuleMerger* merger = LookupRuleMerger(target);
        if (!merger)
          continue;
        merger->FillDepNode(target, NULL, &t.node);
        EvalGraphVars(&t);
      }
      RuleMerger& merger = rules_[target];
      for (Symbol output : t.implicit_outputs) {
        rules_[output].SetImplicitOutput(output, target, &merger, t.recipe);
        merger.AddImplicitOutput(output, &rules_[output]);
      }
      for (Symbol validation : t.validations)
        merger.AddValidation(validation);
    }
  }

  // Finds the recipe of a target with the currently known implicit outputs, and
  // evaluates the variables if it's a new one. Returns whether that changed.
  bool UpdateGraphTarget(GraphTarget* t) {
    // Its own recipe is final.
    if (t->recipe && !t->pattern_rule)
      return false;

    const Symbol target = t->node.output;
    GraphTarget found(target);
    chained_rules_.clear();  // May have changed since the last search.
    const RuleMerger* merger;
    std::vector<Vars*> unused;
    if (PickRule(target, &found.node, &merger, &found.pattern_rule, &unused)) {
      found.recipe =
          found.pattern_rule ? found.pattern_rule.get() : merger->primary_rule;
    }
    if (found.recipe) {
      (merger ? *merger : RuleMerger())
          .FillDepNode(target, found.pattern_rule.get(), &found.node);
    }

    const DepNode& a = t->node;
    const DepNode& b = found.node;
    if (!t->recipe == !found.recipe && a.cmds == b.cmds &&
        a.output_pattern == b.output_pattern &&
        a.actual_inputs == b.actual_inputs &&
        a.actual_order_only_inputs == b.actual_order_only_inputs)
      return false;

    if (found.recipe)
      EvalGraphVars(&found);
    CountGraphOutputs(*t, -1);
    *t = std::move(found);
    CountGraphOutputs(*t, 1);
    return true;
  }

  // What exists only because of |t|, while the others aren't final.
  void CountGraphOutputs(const GraphTarget& t, int diff) {
    if (!t.recipe)
      return;
    graph_outputs_[t.node.output] += diff;
    for (Symbol output : t.implicit_outputs)
      graph_outputs_[output] += diff;
  }

  void EvalGraphVars(GraphTarget* t) {
    const Symbol target = t->node.output;
    Vars* vars = LookupRuleVars(target);
    std::string implicit_outputs;
    std::string validations;
    // These change the graph, so the variables that would be inherited from a
    // parent target aren't known yet, only the target's own ones.
    {
      cur_rule_vars_.reset(new Vars);
      ev_->set_current_scope(cur_rule_vars_.get());
      ScopedVars sv;
      std::vector<Vars*> layers{vars};
      AddPatternVars(target, &layers);
      DepNode n(t->node);
      ApplyRuleVars(layers, false, NULL, &n, &sv);
      n.rule_vars = cur_rule_vars_.get();
      ScopedTarget scoped_target(ev_, n);
      vars->Lookup(implicit_outputs_var_name_)->Eval(ev_, &implicit_outputs);
      vars->Lookup(validations_var_name_)->Eval(ev_, &validations);
      RestoreVars(&sv);
    }
    ev_->set_current_scope(NULL);
    cur_rule_vars_.reset(NULL);

    for (std::string_view output : WordScanner(implicit_outputs))
      t->implicit_outputs.push_back(Intern(TrimLeadingCurdir(output)));
    for (std::string_view validation : WordScanner(validations))
      t->validations.push_back(Intern(TrimLeadingCurdir(validation)));
  }

  bool PopulateSuffixRule(const Rule* rule, Symbol output) {
    if (!IsSuffixRule(output))
      return false;

    if (g_flags.werror_suffix_rules) {
      ERROR_LOC(rule->loc, "*** suffix rules are obsolete: %s", output.c_str());
    } else if (g_flags.warn_suffix_rules) {
      WARN_LOC(rule->loc, "warning: suffix rules are deprecated: %s",
               output.c_str());
    }

    const std::string_view rest = std::string_view(output.str()).substr(1);
    size_t dot_index = rest.find('.');

    std::string_view input_suffix = rest.substr(0, dot_index);
    std::string_view output_suffix = rest.substr(dot_index + 1);
    std::shared_ptr<Rule> r = std::make_shared<Rule>(*rule);
    r->inputs.clear();
    r->inputs.push_back(Intern(input_suffix));
    r->is_suffix_rule = true;
    // Only for $*: the inputs are from the suffixes, see ApplyOutputPattern().
    r->output_patterns.push_back(Intern("%." + std::string(output_suffix)));
    suffix_rules_[output_suffix].push_back(r);
    return true;
  }

  void PopulateExplicitRule(const Rule* rule) {
    for (Symbol output : rule->outputs) {
      if (!first_rule_.IsValid() && !IsSpecialTarget(output)) {
        first_rule_ = output;
      }
      rules_[output].AddRule(output, rule);
      PopulateSuffixRule(rule, output);
    }
  }

  static bool IsIgnorableImplicitRule(const Rule* rule) {
    // As kati doesn't have RCS/SCCS related default rules, we can
    // safely ignore suppression for them.
    if (rule->inputs.size() != 1)
      return false;
    if (!rule->order_only_inputs.empty())
      return false;
    if (!rule->cmds.empty())
      return false;
    const std::string& i = rule->inputs[0].str();
    return (i == "RCS/%,v" || i == "RCS/%" || i == "%,v" || i == "s.%" ||
            i == "SCCS/s.%");
  }

  void PopulateImplicitRule(const Rule* rule) {
    for (Symbol output_pattern : rule->output_patterns) {
      if (output_pattern.str() != "%" || !IsIgnorableImplicitRule(rule)) {
        if (g_flags.werror_implicit_rules) {
          ERROR_LOC(rule->loc, "*** implicit rules are obsolete: %s",
                    output_pattern.c_str());
        } else if (g_flags.warn_implicit_rules) {
          WARN_LOC(rule->loc, "warning: implicit rules are deprecated: %s",
                   output_pattern.c_str());
        }

        implicit_rules_->Add(
            output_pattern.str(),
            {rule, output_pattern, num_implicit_rule_targets_++});
      }
    }
  }

  const RuleMerger* LookupRuleMerger(Symbol o) {
    auto found = rules_.find(o);
    if (found != rules_.end()) {
      return &found->second;
    }
    return nullptr;
  }

  Vars* LookupRuleVars(Symbol o) {
    auto found = rule_vars_.find(o);
    if (found != rule_vars_.end())
      return found->second;
    return nullptr;
  }

  // Implicit rule search
  //
  // Finds the pattern or suffix rule to make a target with, in two passes:
  // first accepting only rules whose prerequisites exist (or are targets of
  // explicit rules), then also those whose missing prerequisites can be made by
  // further implicit rules (i.e. chaining). The search itself has no effect on
  // the dependency graph: the rules selected for the chained prerequisites are
  // recorded in chained_rules_, to be used when BuildPlan() gets to them. Those
  // recorded for a candidate rule that fails later are dropped.

  struct ImplicitRuleMatch {
    std::shared_ptr<Rule> suffix_rule;
    // For pattern rules:
    const Rule* pattern_rule = nullptr;
    Symbol output_pattern;
  };

  // An implicit rule being tried, for a target that needs chaining.
  struct ChainLink {
    Symbol target;
    const Rule* rule;
  };

  bool FindImplicitRule(Symbol output, ImplicitRuleMatch* match) {
    auto found = chained_rules_.find(output);
    if (found != chained_rules_.end()) {
      *match = found->second;
      return true;
    }
    if (TryImplicitRules(output, false, match))
      return true;
    if (phony_.exists(output))
      return false;
    unchainable_.clear();
    bool ok = TryImplicitRules(output, true, match);
    tentative_.clear();  // What's left there is in use now.
    return ok;
  }

  // Whether a missing prerequisite can be made by implicit rules.
  bool CanChain(Symbol target) {
    if (chained_rules_.find(target) != chained_rules_.end())
      return true;
    if (unchainable_.find(target) != unchainable_.end())
      return false;
    size_t outer_blocker = blocker_;
    blocker_ = chain_.size();
    ImplicitRuleMatch match;
    bool ok = TryImplicitRules(target, false, &match) ||
              TryImplicitRules(target, true, &match);
    // If it was blocked by something before TARGET in the chain, then it may
    // still be possible to make it in another chain.
    bool is_final = blocker_ >= chain_.size();
    blocker_ = std::min(blocker_, outer_blocker);
    if (!ok) {
      if (is_final)
        unchainable_.insert(target);
      return false;
    }
    chained_rules_.emplace(target, match);
    tentative_.push_back(target);
    // This may have been what the failed ones were missing.
    unchainable_.clear();
    return true;
  }

  bool TryImplicitRules(Symbol output,
                        bool chaining,
                        ImplicitRuleMatch* match) {
    std::vector<ImplicitRuleTarget> irules = LookupImplicitRules(output);
    const std::vector<std::shared_ptr<Rule>>* srules = LookupSuffixRules(output);

    bool is_chained = !chain_.empty();
    bool has_specific_rule =
        chaining && (srules || (!irules.empty() &&
                                irules.front().pattern.str() != "%"));
    for (const ImplicitRuleTarget& irule : irules) {
      const Rule* rule = irule.rule;
      if (!IsUsableInChain(rule, irule.pattern, chaining, has_specific_rule))
        continue;
      if (AreInputsAvailable(output, rule, GetAllInputs(irule, output),
                             chaining)) {
        match->pattern_rule = rule;
        match->output_pattern = irule.pattern;
        return true;
      }
    }

    if (!srules)
      return false;
    for (const std::shared_ptr<Rule>& irule : *srules) {
      CHECK(irule->inputs.size() == 1);
      if ((chaining || is_chained) && irule->cmds.empty())
        continue;  // Can't make anything.
      if (AreInputsAvailable(output, irule.get(),
                             {ReplaceSuffix(output, irule->inputs[0])},
                             chaining)) {
        match->suffix_rule = irule;
        return true;
      }
    }
    return false;
  }

  bool AreInputsAvailable(Symbol output,
                          const Rule* rule,
                          const std::vector<Symbol>& inputs,
                          bool chaining) {
    // A rule can only be used once in a chain.
    if (IsBlocked([&](const ChainLink& link) { return link.rule == rule; }))
      return false;
    if (chaining)
      chain_.push_back({output, rule});
    size_t num_tentative = tentative_.size();
    bool ok = true;
    for (Symbol input : inputs) {
      if (IsBlocked([&](const ChainLink& l) { return l.target == input; }) ||
          !(Exists(input) || (chaining && CanChain(input)))) {
        ok = false;
        break;
      }
    }
    if (chaining)
      chain_.pop_back();
    if (!ok) {
      for (; tentative_.size() > num_tentative; tentative_.pop_back())
        chained_rules_.erase(tentative_.back());
    }
    return ok;
  }

  // Whether a link of the chain matches COND. Also keeps track of the first one
  // that did, in blocker_.
  template <typename Cond>
  bool IsBlocked(Cond cond) {
    auto found = std::find_if(chain_.begin(), chain_.end(), cond);
    if (found == chain_.end())
      return false;
    blocker_ = std::min<size_t>(blocker_, found - chain_.begin());
    return true;
  }

  // Extra restrictions for pattern rules when chaining (as in GNU make). Those
  // used without chaining, for a target that isn't chained either, have none.
  bool IsUsableInChain(const Rule* rule,
                       Symbol output_pattern,
                       bool chaining,
                       bool has_specific_rule) const {
    bool is_chained = !chain_.empty();
    if (!chaining && !is_chained)
      return true;
    // The prerequisites of a terminal rule (`%::') must exist.
    if (rule->is_double_colon)
      return !chaining;
    // Other match-anything rules can't make intermediate files, or anything
    // that a more specific rule also matches.
    return output_pattern.str() != "%" || !(is_chained || has_specific_rule);
  }

  // Including the order-only ones.
  static std::vector<Symbol> GetAllInputs(const ImplicitRuleTarget& irule,
                                          Symbol output) {
    Pattern pat(irule.pattern.str());
    std::vector<Symbol> inputs;
    for (const auto* patterns :
         {&irule.rule->inputs, &irule.rule->order_only_inputs}) {
      for (Symbol input : *patterns) {
        if (irule.rule->is_suffix_rule) {
          inputs.push_back(ReplaceSuffix(output, input));
          continue;
        }
        std::string buf;
        pat.AppendSubst(output.str(), input.str(), &buf);
        inputs.push_back(Intern(buf));
      }
    }
    return inputs;
  }

  // Warns if only the order of the implicit rules has decided which one to use
  // for the target, as it could be made from something else just as well.
  void WarnAmbiguousRules(Symbol output, const Rule& used) {
    const ImplicitRuleTarget used_target = {&used, used.output_patterns[0], 0};
    const size_t pattern_size = used_target.pattern.str().size();

    std::vector<ImplicitRuleTarget> others = LookupImplicitRules(output);
    if (const auto* srules = LookupSuffixRules(output)) {
      for (const std::shared_ptr<Rule>& r : *srules)
        others.push_back({r.get(), r->output_patterns[0], 0});
    }
    if (others.size() < 2)
      return;

    const std::vector<Symbol> used_inputs = GetAllInputs(used_target, output);
    const std::set<Symbol> used_set(used_inputs.begin(), used_inputs.end());
    bool is_first = true;
    for (const ImplicitRuleTarget& other : others) {
      const Rule& rule = *other.rule;
      if (other.pattern.str().size() != pattern_size || rule.cmds.empty() ||
          (rule.is_builtin && !used.is_builtin))
        continue;
      const std::vector<Symbol> inputs = GetAllInputs(other, output);
      // It's the same rule, or a suffix rule replaced by the other one, like in
      // IsReplacedBy().
      if (inputs == used_inputs &&
          (rule.cmds == used.cmds || rule.is_suffix_rule))
        continue;
      // It's a fallback if it needs only some of the prerequisites.
      const std::set<Symbol> input_set(inputs.begin(), inputs.end());
      if (input_set.size() < used_set.size() &&
          std::includes(used_set.begin(), used_set.end(), input_set.begin(),
                        input_set.end()))
        continue;
      if (!std::all_of(inputs.begin(), inputs.end(),
                       [this](Symbol input) { return Exists(input); }))
        continue;

      if (is_first) {
        WARN_LOC(used.loc,
                 "warning: more than one implicit rule fits `%s', using this "
                 "one (from: %s)",
                 output.c_str(), JoinSymbols(used_inputs, " ").c_str());
        is_first = false;
      }
      WARN_LOC(rule.loc,
               "warning: ignoring this other rule for `%s' (from: %s)",
               output.c_str(), JoinSymbols(inputs, " ").c_str());
    }
  }

  // Finds the pattern rules matching the target, in the order of preference:
  // those with the shortest stem (i.e. the longest pattern) first, then in the
  // order of their definitions, like in GNU make.
  std::vector<ImplicitRuleTarget> LookupImplicitRules(Symbol target) const {
    std::vector<ImplicitRuleTarget> found;
    implicit_rules_->Get(target.str(), &found);
    found.erase(std::remove_if(found.begin(), found.end(),
                               [&](const ImplicitRuleTarget& t) {
                                 return !Pattern(t.pattern.str())
                                             .MatchTarget(target.str());
                               }),
                found.end());
    std::sort(found.begin(), found.end(),
              [](const ImplicitRuleTarget& a, const ImplicitRuleTarget& b) {
                size_t a_size = a.pattern.str().size();
                size_t b_size = b.pattern.str().size();
                return a_size != b_size ? a_size > b_size : a.index < b.index;
              });
    return found;
  }

  const std::vector<std::shared_ptr<Rule>>* LookupSuffixRules(Symbol output) {
    std::string_view output_suffix = GetExt(output.str());
    if (output_suffix.empty() || output_suffix.front() != '.')
      return nullptr;
    auto found = suffix_rules_.find(output_suffix.substr(1));
    return found == suffix_rules_.end() ? nullptr : &found->second;
  }

  // Makes a rule for OUTPUT (i.e. N) from a matching pattern rule.
  std::shared_ptr<Rule> ApplyPatternRule(const ImplicitRuleMatch& match,
                                         Symbol output,
                                         DepNode* n) {
    auto rule = std::make_shared<Rule>(*match.pattern_rule);
    if (rule->output_patterns.size() > 1) {
      // We should mark all other output patterns as used.
      Pattern pat(match.output_pattern.str());
      for (Symbol output_pattern : rule->output_patterns) {
        if (output_pattern == match.output_pattern)
          continue;
        std::string buf;
        pat.AppendSubst(output.str(), output_pattern.str(), &buf);
        done_[Intern(buf)] = n;
      }
      rule->output_patterns.clear();
      rule->output_patterns.push_back(match.output_pattern);
    }
    return rule;
  }

  // Adds variables with a lower priority than those already in |layers|.
  void AddRuleVars(Symbol output, std::vector<Vars*>* layers) {
    if (Vars* vars = LookupRuleVars(output))
      layers->insert(layers->begin(), vars);
  }

  // Adds the variables of all the matching patterns, before the others. Like in
  // GNU make, it doesn't matter which rule builds the target, and the
  // assignments of the longer (i.e. more specific) patterns come later.
  void AddPatternVars(Symbol output, std::vector<Vars*>* layers) {
    std::vector<size_t> found;
    for (size_t i = 0; i < pattern_assigns_.size(); i++) {
      if (Pattern(pattern_assigns_[i].target.str()).MatchTarget(output.str()))
        found.push_back(i);
    }
    if (found.empty())
      return;
    auto [it, is_new] = pattern_vars_.emplace(found, nullptr);
    if (is_new) {
      it->second = new Vars;
      for (size_t i : found)
        ev_->AssignTargetVar(pattern_assigns_[i], it->second);
    }
    layers->insert(layers->begin(), it->second);
  }

  // Applies a target- or pattern-specific variable on the one it would hide:
  // that can be from a pattern, inherited from a parent target, or global.
  // Returns the one to be used, which can be either of them, or a new one. The
  // command line has already been considered when |var| was read.
  Var* CombineVars(Symbol name,
                   Var* old_var,
                   Var* var,
                   Frame* frame,
                   const Loc& loc) {
    // A += on a global variable looks that up itself, as a recipe can still
    // change it with $(eval).
    if (var->op() != AssignOp::PLUS_EQ || !old_var->IsDefined() ||
        old_var == name.PeekGlobalVar())
      return var;

    // TODO: This has a leak.
    // The variables set with += are always recursive, see EvalRHS().
    const RecursiveVar* v = static_cast<RecursiveVar*>(var);
    Var* result = new RecursiveVar(new AppendedValue(loc, old_var, v->v_),
                                   var->Origin(), frame, loc, v->orig_);
    result->SetExport(var->Export() || old_var->Export());
    return result;
  }

  typedef std::vector<std::unique_ptr<ScopedVar>> ScopedVars;

  static void RestoreVars(ScopedVars* sv) {
    // The same variable can be there more than once, so the order matters.
    while (!sv->empty())
      sv->pop_back();
  }

  static bool HasPrivateVars(const std::vector<Vars*>& layers) {
    for (const Vars* vars : layers) {
      for (const auto& p : *vars) {
        if (p.second->Private())
          return true;
      }
    }
    return false;
  }

  // Adds the variables of a target to the current ones, until RestoreVars().
  void ApplyRuleVars(const std::vector<Vars*>& layers,
                     bool skip_private,
                     Frame* frame,
                     DepNode* n,
                     ScopedVars* sv) {
    for (const Vars* vars : layers) {
      for (const auto& [name, var] : *vars) {
        CHECK(var);
        if (name == implicit_outputs_var_name_ ||
            name == validations_var_name_ || (skip_private && var->Private()))
          continue;

        Var** node_var = name == depfile_var_name_      ? &n->depfile_var
                         : name == ninja_pool_var_name_ ? &n->ninja_pool_var
                         : name == tags_var_name_       ? &n->tags_var
                                                        : NULL;
        if (node_var) {
          *node_var =
              CombineVars(name, *node_var ? *node_var : ev_->LookupVar(name),
                          var, frame, n->loc);
          continue;
        }

        Var* old_var = ev_->LookupVar(name);
        Var* new_var = CombineVars(name, old_var, var, frame, n->loc);
        if (new_var != old_var)
          sv->emplace_back(new ScopedVar(cur_rule_vars_.get(), name, new_var));
      }
    }
  }

  bool PickRule(Symbol output,
                DepNode* n,
                const RuleMerger** out_rule_merger,
                std::shared_ptr<Rule>* pattern_rule,
                std::vector<Vars*>* layers) {
    const RuleMerger* rule_merger = LookupRuleMerger(output);
    *out_rule_merger = rule_merger;
    layers->clear();
    AddRuleVars(output, layers);
    if (rule_merger && rule_merger->primary_rule)
      return true;

    ImplicitRuleMatch match;
    if (!FindImplicitRule(output, &match))
      return rule_merger != nullptr;

    *pattern_rule = match.suffix_rule ? match.suffix_rule
                                      : ApplyPatternRule(match, output, n);
    return true;
  }

  DepNode* BuildPlan(Symbol output, Symbol needed_by UNUSED) {
    LOG("BuildPlan: %s for %s", output.c_str(), needed_by.c_str());

    auto found = done_.find(output);
    if (found != done_.end()) {
      return found->second;
    }

    DepNode* n = g_dep_node_pool
                     .emplace_back(std::make_unique<DepNode>(
                         output, phony_.exists(output), restat_.exists(output),
                         sandboxed_.exists(output)))
                     .get();

    done_[output] = n;

    const RuleMerger* rule_merger = nullptr;
    std::shared_ptr<Rule> pattern_rule;
    std::vector<Vars*> layers;
    if (!PickRule(output, n, &rule_merger, &pattern_rule, &layers)) {
      return n;
    }
    if (rule_merger && rule_merger->parent) {
      output = rule_merger->parent_sym;
      done_[output] = n;
      n->output = output;
      if (!PickRule(output, n, &rule_merger, &pattern_rule, &layers)) {
        return n;
      }
    }

    if (pattern_rule && g_flags.enable_kati_warnings)
      WarnAmbiguousRules(output, *pattern_rule);

    if (rule_merger)
      rule_merger->FillDepNode(output, pattern_rule.get(), n);
    else
      RuleMerger().FillDepNode(output, pattern_rule.get(), n);

    if (rule_merger) {
      for (auto implicit_output : rule_merger->implicit_outputs)
        AddRuleVars(implicit_output.first, &layers);
    }
    AddPatternVars(output, &layers);
    ScopedVars sv;
    ScopedFrame frame(ev_->Enter(FrameType::DEPENDENCY, output.str(), n->loc));
    ApplyRuleVars(layers, false, frame.Current(), n, &sv);
    if (!cur_rule_vars_->empty()) {
      n->rule_vars = new Vars;
      for (auto p : *cur_rule_vars_) {
        n->rule_vars->insert(p);
      }
    }

    // The prerequisites don't inherit the private variables.
    if (HasPrivateVars(layers)) {
      RestoreVars(&sv);
      DepNode unused(*n);
      ApplyRuleVars(layers, true, frame.Current(), &unused, &sv);
    }

    if (g_flags.warn_phony_looks_real && n->is_phony &&
        output.str().find('/') != std::string::npos) {
      if (g_flags.werror_phony_looks_real) {
        ERROR_LOC(
            n->loc,
            "*** PHONY target \"%s\" looks like a real file (contains a \"/\")",
            output.c_str());
      } else {
        WARN_LOC(n->loc,
                 "warning: PHONY target \"%s\" looks like a real file "
                 "(contains a \"/\")",
                 output.c_str());
      }
    }

    if (!g_flags.writable.empty() && !n->is_phony) {
      bool found = false;
      for (const auto& w : g_flags.writable) {
        if (HasPrefix(output.str(), w)) {
          found = true;
          break;
        }
      }
      if (!found) {
        if (g_flags.werror_writable) {
          ERROR_LOC(n->loc, "*** writing to readonly directory: \"%s\"",
                    output.c_str());
        } else {
          WARN_LOC(n->loc, "warning: writing to readonly directory: \"%s\"",
                   output.c_str());
        }
      }
    }

    for (Symbol output : n->implicit_outputs) {
      done_[output] = n;

      if (g_flags.warn_phony_looks_real && n->is_phony &&
          output.str().find('/') != std::string::npos) {
        if (g_flags.werror_phony_looks_real) {
          ERROR_LOC(n->loc,
                    "*** PHONY target \"%s\" looks like a real file (contains "
                    "a \"/\")",
                    output.c_str());
        } else {
          WARN_LOC(n->loc,
                   "warning: PHONY target \"%s\" looks like a real file "
                   "(contains a \"/\")",
                   output.c_str());
        }
      }

      if (!g_flags.writable.empty() && !n->is_phony) {
        bool found = false;
        for (const auto& w : g_flags.writable) {
          if (HasPrefix(output.str(), w)) {
            found = true;
            break;
          }
        }
        if (!found) {
          if (g_flags.werror_writable) {
            ERROR_LOC(n->loc, "*** writing to readonly directory: \"%s\"",
                      output.c_str());
          } else {
            WARN_LOC(n->loc, "warning: writing to readonly directory: \"%s\"",
                     output.c_str());
          }
        }
      }
    }

    for (Symbol input : n->actual_inputs) {
      DepNode* c = BuildPlan(input, output);
      n->deps.push_back({input, c});

      bool is_phony = c->is_phony;
      if (!is_phony && !c->has_rule && g_flags.top_level_phony) {
        is_phony = input.str().find('/') == std::string::npos;
      }
      if (!n->is_phony && is_phony) {
        if (g_flags.werror_real_to_phony) {
          ERROR_LOC(n->loc,
                    "*** real file \"%s\" depends on PHONY target \"%s\"",
                    output.c_str(), input.c_str());
        } else if (g_flags.warn_real_to_phony) {
          WARN_LOC(n->loc,
                   "warning: real file \"%s\" depends on PHONY target \"%s\"",
                   output.c_str(), input.c_str());
        }
      }
    }

    for (Symbol input : n->actual_order_only_inputs) {
      DepNode* c = BuildPlan(input, output);
      n->order_onlys.push_back({input, c});
    }

    for (Symbol validation : n->actual_validations) {
      if (!g_flags.use_ninja_validations) {
        ERROR_LOC(
            n->loc,
            ".KATI_VALIDATIONS not allowed without --use_ninja_validations");
      }
      DepNode* c = BuildPlan(validation, output);
      n->validations.push_back({validation, c});
    }

    // Block on werror_writable/werror_phony_looks_real, because otherwise we
    // can't rely on is_phony being valid for this check.
    if (!n->is_phony && n->cmds.empty() && g_flags.werror_writable &&
        g_flags.werror_phony_looks_real) {
      if (n->deps.empty() && n->order_onlys.empty()) {
        if (g_flags.werror_real_no_cmds_or_deps) {
          ERROR_LOC(
              n->loc,
              "*** target \"%s\" has no commands or deps that could create it",
              output.c_str());
        } else if (g_flags.warn_real_no_cmds_or_deps) {
          WARN_LOC(n->loc,
                   "warning: target \"%s\" has no commands or deps that could "
                   "create it",
                   output.c_str());
        }
      } else {
        if (n->actual_inputs.size() == 1) {
          if (g_flags.werror_real_no_cmds) {
            ERROR_LOC(n->loc,
                      "*** target \"%s\" has no commands. Should \"%s\" be "
                      "using .KATI_IMPLICIT_OUTPUTS?",
                      output.c_str(), n->actual_inputs[0].c_str());
          } else if (g_flags.warn_real_no_cmds) {
            WARN_LOC(n->loc,
                     "warning: target \"%s\" has no commands. Should \"%s\" be "
                     "using .KATI_IMPLICIT_OUTPUTS?",
                     output.c_str(), n->actual_inputs[0].c_str());
          }
        } else {
          if (g_flags.werror_real_no_cmds) {
            ERROR_LOC(
                n->loc,
                "*** target \"%s\" has no commands that could create output "
                "file. Is a dependency missing .KATI_IMPLICIT_OUTPUTS?",
                output.c_str());
          } else if (g_flags.warn_real_no_cmds) {
            WARN_LOC(
                n->loc,
                "warning: target \"%s\" has no commands that could create "
                "output file. Is a dependency missing .KATI_IMPLICIT_OUTPUTS?",
                output.c_str());
          }
        }
      }
    }

    n->has_rule = true;
    n->is_default_target = first_rule_ == output;
    RestoreVars(&sv);

    return n;
  }

  Evaluator* ev_;
  struct TargetComp {
    bool operator()(const Symbol& lhs, const Symbol& rhs) const {
      return lhs.str() < rhs.str();
    }
  };
  std::map<Symbol, RuleMerger, TargetComp> rules_;
  const std::unordered_map<Symbol, Vars*>& rule_vars_;
  std::vector<TargetAssign> pattern_assigns_;
  // The results of the matching ones, by their indices. The DepNodes refer to
  // these variables, so they must be kept.
  std::map<std::vector<size_t>, Vars*> pattern_vars_;
  std::unique_ptr<Vars> cur_rule_vars_;
  // The number of targets making each output, only used while the implicit
  // outputs aren't final.
  std::unordered_map<Symbol, int> graph_outputs_;

  std::unique_ptr<RuleTrie> implicit_rules_;
  size_t num_implicit_rule_targets_ = 0;
  typedef std::unordered_map<std::string_view,
                             std::vector<std::shared_ptr<Rule>>>
      SuffixRuleMap;
  SuffixRuleMap suffix_rules_;

  // State of the implicit rule search:
  std::vector<ChainLink> chain_;
  // Missing files that can be made by implicit rules, and how.
  std::unordered_map<Symbol, ImplicitRuleMatch> chained_rules_;
  // Those of them that depend on the rules being tried, in the order of adding.
  std::vector<Symbol> tentative_;
  // Missing files already found not to be (reset for each searched target).
  std::unordered_set<Symbol> unchainable_;
  // The first link of the chain that ruled out something in the current search.
  size_t blocker_ = 0;

  Symbol first_rule_;
  std::unordered_map<Symbol, DepNode*> done_;
  SymbolSet phony_;
  SymbolSet restat_;
  SymbolSet sandboxed_;
  Symbol depfile_var_name_;
  Symbol implicit_outputs_var_name_;
  Symbol ninja_pool_var_name_;
  Symbol validations_var_name_;
  Symbol tags_var_name_;
};

void MakeDep(Evaluator* ev,
             const std::vector<const Rule*>& rules,
             const std::unordered_map<Symbol, Vars*>& rule_vars,
             const std::vector<Symbol>& targets,
             std::vector<NamedDepNode>* nodes) {
  DepBuilder db(ev, rules, rule_vars);
  ScopedTimeReporter tr("make dep (build)");
  db.Build(targets, nodes);
}

bool IsSpecialTarget(Symbol output) {
  return output.get(0) == '.' && output.get(1) != '.';
}
