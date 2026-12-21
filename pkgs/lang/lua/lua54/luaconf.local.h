/*
 * Daemonarchy lua54 (the component the default closure needs, replacing the port lang/lua54): the install roots.
 * luaconf.h includes this file last.  /usr, never /usr/local; the module directories carry the Lua version as the port does.
 */
#pragma once

#undef LUA_ROOT
#undef LUA_LDIR
#undef LUA_CDIR
#define LUA_ROOT	"/usr/"
#define LUA_LDIR	LUA_ROOT "share/lua/5.4/"
#define LUA_CDIR	LUA_ROOT "lib/lua/5.4/"
