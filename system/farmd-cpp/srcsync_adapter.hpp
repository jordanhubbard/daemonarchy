// SPDX-License-Identifier: BSD-2-Clause
// ADAPTER: the farm driver's only contact with scripts/fleet/srcsync.py (shard publish, per-worker manifests, the worker-side fetch and gc).
// It runs `python3 srcsync.py ...` and nothing else here depends on Python. When srcsync is converted to C++ this file and
// srcsync_adapter.cpp are replaced by the native implementation; the driver calls only the functions below.
#pragma once
#include <string>

#include "farm_driver.hpp"

namespace farmd {
namespace drv {

// Put srcsync.py on the worker ($HOME/bz/srcsync.py) and drop its old trees and unused shards (keeps the two newest). Throws on a failed copy.
void adapter_prepare_worker(Env& env, const FarmConfig& c, const Worker& w, const std::string& base_dir);
// Take the shards of the manifest the worker lacks and assemble `tree` there; `base` is the full commit of the closest tree it already has
// ("" for none). Returns the one-line summary; throws std::runtime_error when the fetch fails.
std::string adapter_fetch(Env& env, const FarmConfig& c, const Worker& w, const std::string& tree, const std::string& base_dir, const std::string& base);

}  // namespace drv
}  // namespace farmd
