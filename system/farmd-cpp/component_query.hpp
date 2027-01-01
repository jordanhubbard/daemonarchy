// SPDX-License-Identifier: BSD-2-Clause
// The predicate language that selects components, one evaluator for `farmctl list` and the fleet page. The path of a component is its only namespace;
// everything else is an attribute of it or a relation in the dependency graph.
//
//   expression := term ( ["or"] term )*          two terms side by side mean "or", as several patterns always have
//   term       := factor ( "and" factor )*
//   factor     := "not" factor | "(" expression ")" | PROPERTY OPERATOR VALUE | FUNCTION "(" argument ")" | GLOB
//
// OPERATOR is = (equal), != (not equal) or ~= (matches: a glob when VALUE has *, ? or [, otherwise a substring whatever the case; never a regular
// expression). A function is shorthand for a comparison: name(qt6*) is name ~= qt6*, license(MIT) is license = MIT, a bare glob compares "any".
#pragma once
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "json.hpp"

namespace farmd::query {

struct Item {
  std::string label, package, name, kind, version, license, origin;
  std::string nix;                        // the label of its Nix package target ("": it has none)
  std::set<std::string> manifests;        // "base", "desktop": the manifest's roots or something they depend on
  std::vector<std::string> deps;          // the components it depends on directly
};

struct Index {
  std::string commit;
  std::vector<Item> items;
  std::map<std::string, std::string> manifest_errors;   // a manifest that could not be resolved, and why
};

// From `farmctl list --all --index --json`.
Index index_of(const Json& j);

// What was built for one ABI, from records. False with *err when there are none: then it cannot be known, and no set is guessed. *note says what the
// records are, for the reader of the answer.
using Evidence = std::function<bool(const std::string& abi, std::set<std::string>* built, std::string* note, std::string* err)>;

// The release ledgers under these places: `runs` holds one directory per run, `progress` the snapshots that name each run's report. Every run counts;
// the note says how many of the targets only runs of other commits than `commit` recorded.
Evidence ledger_evidence(const std::string& runs, const std::string& progress, const std::string& commit);

// Whether these command line patterns need the language (a function, a keyword, parentheses) rather than plain globs.
bool is_expression(const std::vector<std::string>& patterns);
// False with *err ("column N: ...") for anything that is not an expression.
bool check(const std::string& expression, std::string* err);
// The labels the expression selects. *notes: what the evidence used was.
bool select(const Index& index, const std::string& expression, const Evidence& evidence, std::set<std::string>* out, std::vector<std::string>* notes, std::string* err);
// The parsed expression, for the page's query builder: {"op":"and"|"or"|"not"|"deps"|"rdeps","kids":[...]} or {"op":"cmp","prop","cmp","value"}.
// Null with *err when it does not parse.
Json tree_of(const std::string& expression, std::string* err);
// The values a property takes, for pick-lists: [{"id", "count"}] of those containing `needle`, the most frequent first, at most `limit`.
Json values_of(const Index& index, const std::string& property, const std::string& needle, size_t limit);
// The selection and everything it depends on.
std::set<std::string> with_dependencies(const Index& index, const std::set<std::string>& selected);

constexpr size_t kMaxExpression = 2000;   // bytes
constexpr size_t kMaxTerms = 100;

}  // namespace farmd::query
