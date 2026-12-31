// SPDX-License-Identifier: BSD-2-Clause
// The components of the tree that can be built and packaged, from the Bazel graph itself (so macro-made targets are there), and `farmctl list`.
#pragma once
#include <string>
#include <vector>

namespace farmd::components {

struct Component { std::string label, package, name, kind; };

// The kinds that make a package or a kernel module. `every`: every rule target, whatever its kind.
bool is_component(const std::string& kind);
// The lines of `bazel query --output=label_kind` ("kind rule //pkg:name").
std::vector<Component> parse(const std::string& label_kind, bool every);
// A pattern starting with // is matched against the label; any other against the name and against the package ("*" crosses "/"). No pattern: all.
bool matches(const Component& c, const std::vector<std::string>& patterns);
// Runs bazel (the BAZEL environment variable, else "bazel") in the current directory. False with *err when it cannot.
bool query(std::vector<Component>* out, bool every, std::string* err);
// `farmctl list [PATTERN...|--all] [--kind K] [--long] [--every-target]`; `json` prints one object.
int list_command(const std::vector<std::string>& args, bool json);

}  // namespace farmd::components
