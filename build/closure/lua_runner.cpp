// SPDX-License-Identifier: BSD-2-Clause
// Runs a Lua 5.4 script with the arguments given, as lua(1) would (arg[0] is the script). The Bazel test runner of the Lua
// maintenance tools: `cc_test(srcs = ["lua_runner.cpp"], args = ["$(location test.lua)"])`. Exit status 1 on a script error.
extern "C" {
#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"
}

#include <cstdio>

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: lua_runner SCRIPT [ARG...]\n");
    return 2;
  }
  lua_State* L = luaL_newstate();
  luaL_openlibs(L);
  lua_createtable(L, argc - 2, 1);
  for (int i = 1; i < argc; ++i) {
    lua_pushstring(L, argv[i]);
    lua_rawseti(L, -2, i - 1);
  }
  lua_setglobal(L, "arg");
  int rc = 0;
  if (luaL_loadfile(L, argv[1]) != LUA_OK || lua_pcall(L, 0, 0, 0) != LUA_OK) {
    std::fprintf(stderr, "%s\n", lua_tostring(L, -1));
    rc = 1;
  }
  lua_close(L);
  return rc;
}
