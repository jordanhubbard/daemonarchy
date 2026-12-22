// SPDX-License-Identifier: BSD-2-Clause
#include "config_file.hpp"

#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>

extern "C" {
#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"
}

namespace farmd {
namespace {

constexpr int kMaxDepth = 32;

// Table at index IDX -> Json. A table whose keys are exactly 1..n is an array, otherwise an object with string keys.
bool to_json(lua_State* L, int idx, int depth, Json* out, std::string* err) {
  if (depth > kMaxDepth) { *err = "value nested too deeply"; return false; }
  idx = lua_absindex(L, idx);
  switch (lua_type(L, idx)) {
    case LUA_TNIL: *out = Json(); return true;
    case LUA_TBOOLEAN: *out = Json(lua_toboolean(L, idx) != 0); return true;
    case LUA_TNUMBER:
      if (lua_isinteger(L, idx)) *out = Json(static_cast<long long>(lua_tointeger(L, idx)));
      else {
        double d = lua_tonumber(L, idx);
        if (std::floor(d) == d && std::fabs(d) < 9e15) *out = Json(static_cast<long long>(d));
        else *out = Json(d);
      }
      return true;
    case LUA_TSTRING: { size_t n; const char* s = lua_tolstring(L, idx, &n); *out = Json(std::string(s, n)); return true; }
    case LUA_TTABLE: break;
    default: *err = std::string("cannot use a ") + luaL_typename(L, idx) + " value in a config"; return false;
  }
  size_t n = lua_rawlen(L, idx), count = 0;
  lua_pushnil(L);
  while (lua_next(L, idx)) { count++; lua_pop(L, 1); }
  if (n > 0 && count == n) {
    Json a = Json::array();
    for (size_t i = 1; i <= n; i++) {
      lua_rawgeti(L, idx, static_cast<lua_Integer>(i));
      Json v;
      bool ok = to_json(L, -1, depth + 1, &v, err);
      lua_pop(L, 1);
      if (!ok) return false;
      a.push(v);
    }
    *out = a;
    return true;
  }
  Json o = Json::object();
  lua_pushnil(L);
  while (lua_next(L, idx)) {
    if (lua_type(L, -2) != LUA_TSTRING) { lua_pop(L, 2); *err = "a table mixes array positions and non-string keys"; return false; }
    std::string k = lua_tostring(L, -2);
    Json v;
    if (!to_json(L, -1, depth + 1, &v, err)) { lua_pop(L, 2); return false; }
    o[k] = v;
    lua_pop(L, 1);
  }
  *out = o;
  return true;
}

int lua_env(lua_State* L) {
  const char* v = getenv(luaL_checkstring(L, 1));
  if (v) lua_pushstring(L, v);
  else if (lua_gettop(L) >= 2) lua_pushvalue(L, 2);
  else lua_pushnil(L);
  return 1;
}

void budget_hook(lua_State* L, lua_Debug*) { luaL_error(L, "config ran too long (instruction budget exhausted)"); }

}  // namespace

bool load_lua_source(const std::string& source, const std::string& chunkname, Json* out, std::string* err) {
  lua_State* L = luaL_newstate();
  if (!L) { *err = "out of memory"; return false; }
  struct Closer { lua_State* L; ~Closer() { lua_close(L); } } closer{L};
  // Sandbox: a fresh environment table holding only safe library parts.
  lua_newtable(L);  // env
  static const char* kSafeBase[] = {"assert", "error", "ipairs", "next", "pairs", "pcall", "select", "tonumber", "tostring", "type", nullptr};
  static const luaL_Reg kLibs[] = {{"_G", luaopen_base}, {"string", luaopen_string}, {"table", luaopen_table}, {"math", luaopen_math}, {"utf8", luaopen_utf8}, {nullptr, nullptr}};
  for (const luaL_Reg* l = kLibs; l->name; l++) {
    luaL_requiref(L, l->name, l->func, 0);  // pushes the module
    if (std::string(l->name) == "_G") {
      for (const char** b = kSafeBase; *b; b++) { lua_getfield(L, -1, *b); lua_setfield(L, -3, *b); }
      lua_pop(L, 1);
    } else {
      lua_setfield(L, -2, l->name);
    }
  }
  lua_pushcfunction(L, lua_env);
  lua_setfield(L, -2, "env");
  lua_pushvalue(L, -1);
  lua_setfield(L, -2, "_G");
  if (luaL_loadbufferx(L, source.data(), source.size(), chunkname.c_str(), "t") != LUA_OK) { *err = lua_tostring(L, -1); return false; }
  lua_pushvalue(L, -2);  // env as the chunk's _ENV upvalue
  if (!lua_setupvalue(L, -2, 1)) { *err = "cannot set the chunk environment"; return false; }
  lua_sethook(L, budget_hook, LUA_MASKCOUNT, 50000000);
  if (lua_pcall(L, 0, 1, 0) != LUA_OK) { *err = lua_tostring(L, -1); return false; }
  lua_sethook(L, nullptr, 0, 0);
  if (!lua_istable(L, -1)) { *err = "the config must end with: return { ... }"; return false; }
  return to_json(L, -1, 0, out, err);
}

bool load_config_file(const std::string& path, Json* out, std::string* err) {
  std::ifstream f(path);
  if (!f) { *err = "cannot read " + path; return false; }
  std::stringstream ss;
  ss << f.rdbuf();
  bool lua = path.size() > 4 && path.compare(path.size() - 4, 4, ".lua") == 0;
  if (lua) return load_lua_source(ss.str(), "@" + path, out, err);
  if (!Json::parse(ss.str(), out, err)) { *err = path + ": " + *err; return false; }
  return true;
}

}  // namespace farmd
