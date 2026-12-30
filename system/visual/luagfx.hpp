// SPDX-License-Identifier: BSD-2-Clause
// Lua binding of the pixel layer (gfx.hpp) for sandboxed scenes: sdk.gfx.
#pragma once

#include "gfx.hpp"

struct lua_State;

namespace davisual::luagfx {

// Adds the table sdk.gfx (constructors and helpers) on top of the stack's table at index `sdk_index`.
void open(lua_State* L, int sdk_index);
// The Surface at `idx` or a Lua error.
gfx::Surface* check_surface(lua_State* L, int idx);

}  // namespace davisual::luagfx
