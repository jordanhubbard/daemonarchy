// SPDX-License-Identifier: BSD-2-Clause
// Reading a farmd config or registry file: JSON, or Lua 5.4 (a chunk that returns a table), converted to Json.
#pragma once
#include <string>

#include "json.hpp"

namespace farmd {

// Loads PATH. A name ending in ".lua" is run as Lua in a sandbox (no io, os, package, require, load, dofile; a
// 50-million instruction budget; env(NAME [, DEFAULT]) reads an environment variable); anything else is parsed as JSON.
bool load_config_file(const std::string& path, Json* out, std::string* err);

// Same for Lua source held in memory (used by tests).
bool load_lua_source(const std::string& source, const std::string& chunkname, Json* out, std::string* err);

}  // namespace farmd
