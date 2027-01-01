// SPDX-License-Identifier: BSD-2-Clause
// The components of the tree that can be built and packaged, from the Bazel graph itself (so macro-made targets are there), and `farmctl list`.
#pragma once
#include <map>
#include <set>
#include <string>
#include <vector>

#include "component_query.hpp"
#include "json.hpp"

namespace farmd::components {

struct Component { std::string label, package, name, kind; };

// The kinds that make a package or a kernel module. `every`: every rule target, whatever its kind.
bool is_component(const std::string& kind);
// A packaging wrapper (//build/...): it packages or tests a component that is listed itself, so lists leave it out unless asked.
bool is_wrapper(const std::string& label);
// Drops the wrappers, and the Nix package of a component that is listed beside it (pkgs/p:p_nix next to pkgs/p:p).
void drop_wrappers(std::vector<Component>* all);
// The group a component is browsed by: "pkgs/<category>", else the first directory ("system").
std::string category_of(const std::string& package);
// The lines of `bazel query --output=label_kind` ("kind rule //pkg:name").
std::vector<Component> parse(const std::string& label_kind, bool every);
// A pattern starting with // is matched against the label; any other against the name and against the package ("*" crosses "/"). No pattern: all.
bool matches(const Component& c, const std::vector<std::string>& patterns);
// Runs bazel (the BAZEL environment variable, else "bazel") in the current directory. False with *err when it cannot.
bool query(std::vector<Component>* out, bool every, std::string* err);
// The components each component depends on, through whatever is between them, from the output of `bazel query //... --output=graph`.
std::map<std::string, std::set<std::string>> component_deps(const std::string& graph, const std::vector<Component>& components);
// The attributes, edges and manifest membership of every component of the tree in `repo`, for the predicate language (component_query.hpp). It is read
// from the build graph, SOURCE.json and the manifests; for a clean tree it is kept under ~/.cache/farmctl by commit.
bool index(const std::string& repo, Json* out, std::string* err);
// The evidence of this user's release runs, about the commit of an index.
query::Evidence evidence(const std::string& commit);
// `farmctl list [PATTERN...|--all] [--kind K] [--long] [--wrappers] [--every-target] [--graph]`; `json` prints one object. --graph adds what each depends on, and
// lists the dependencies of the matches too ("selected": false). Patterns may be one expression of the predicate language; --index prints the index.
int list_command(const std::vector<std::string>& args, bool json);

}  // namespace farmd::components
