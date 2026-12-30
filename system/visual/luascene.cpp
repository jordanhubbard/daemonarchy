// SPDX-License-Identifier: BSD-2-Clause
#include "luascene.hpp"
#include "luagfx.hpp"

#include <sys/stat.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>

extern "C" {
#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"
}

namespace davisual {

namespace {
constexpr size_t MAX_SOURCE = 65536;
constexpr size_t MAX_STRING = 65536;
constexpr int MAX_OPS = 4096;
const char* const CANVAS_MT = "davisual.canvas";
char IMPL_KEY;

const Color PIXEL_PALETTE[16] = {{0, 0, 0},     {10, 30, 70},   {210, 180, 110}, {255, 140, 0}, {255, 90, 90},  {255, 220, 0},
                                 {0, 200, 120}, {0, 200, 255},  {240, 240, 240}, {130, 90, 250}, {90, 90, 100}, {30, 120, 60},
                                 {180, 60, 140}, {255, 160, 200}, {60, 60, 200},  {20, 20, 20}};
}  // namespace

// ---- pixel surface, held keys ----
PixelSurface::PixelSurface(int w, int h) : width(w), height(h), pixels(static_cast<size_t>(w) * h, 0) {}
void PixelSurface::clear(int c) { std::fill(pixels.begin(), pixels.end(), static_cast<unsigned char>(c)); }
void PixelSurface::pixel(int x, int y, int c) {
  if (0 <= x && x < width && 0 <= y && y < height) pixels[static_cast<size_t>(y) * width + x] = static_cast<unsigned char>(c);
}
void PixelSurface::rect(int x, int y, int w, int h, int c) {
  int x0 = std::max(0, x), x1 = std::min(width, x + w);
  if (x1 <= x0) return;
  for (int yy = std::max(0, y); yy < std::min(height, y + h); ++yy)
    std::fill(pixels.begin() + static_cast<size_t>(yy) * width + x0, pixels.begin() + static_cast<size_t>(yy) * width + x1, static_cast<unsigned char>(c));
}
std::pair<std::string, Style> PixelSurface::cell(int col, int row, bool unicode, int scale) const {
  int x = col / scale;
  int top = pixels[static_cast<size_t>(std::min(height - 1, 2 * row / scale)) * width + x];
  int bottom = pixels[static_cast<size_t>(std::min(height - 1, (2 * row + 1) / scale)) * width + x];
  if (!top && !bottom) return {" ", Style()};
  if (!unicode) return {"#", Style(PIXEL_PALETTE[top ? top : bottom])};
  if (top == bottom) return {"█", Style(PIXEL_PALETTE[top])};
  if (top && bottom) return {"▀", Style(PIXEL_PALETTE[top], PIXEL_PALETTE[bottom])};
  if (top) return {"▀", Style(PIXEL_PALETTE[top])};
  return {"▄", Style(PIXEL_PALETTE[bottom])};
}
void PixelSurface::blit(Canvas& canvas, int x, int y, bool unicode, int scale) const {
  int cols = width, rows = height / 2;
  for (int row = 0; row < rows * scale; ++row)
    for (int col = 0; col < cols * scale; ++col) {
      auto c = cell(col, row, unicode, scale);
      if (c.first != " ") canvas.put(x + col, y + row, c.first, c.second);
    }
}
int fit_scale(int columns, int rows) { return std::max(0, std::min(columns / PIXEL_W, rows / (PIXEL_H / 2))); }

void HeldKeys::press(const std::string& name, double now) {
  auto it = until_.find(name);
  if (it == until_.end() || it->second < now) count_[name] = 0;
  count_[name] += 1;
  until_[name] = now + (count_[name] == 1 ? first_ : repeat_);
}
std::vector<std::string> HeldKeys::held(double now) const {
  std::vector<std::string> out;
  for (auto& kv : until_) if (kv.second >= now) out.push_back(kv.first);
  return out;
}

// ---- implementation ----
struct LuaScene::Impl {
  LuaScene* self = nullptr;
  LuaLimits limits;
  LuaSceneConfig cfg;
  size_t used = 0;
  Context* ctx = nullptr;
  Canvas* canvas = nullptr;
  int env_ref = LUA_NOREF, scene_ref = LUA_NOREF, ctx_ref = LUA_NOREF, glyph_ref = LUA_NOREF;
  PixelSurface surface{PIXEL_W, PIXEL_H};
  HeldKeys keys;
  double now = 0.0;
  int ops = 0;
  std::string last_error;
  bool oom = false;
  std::vector<davisual_util::Json> win_ops;
  int win_refs = 0;
};

static LuaScene::Impl* impl_of(lua_State* L) {
  lua_pushlightuserdata(L, &IMPL_KEY);
  lua_rawget(L, LUA_REGISTRYINDEX);
  auto* im = static_cast<LuaScene::Impl*>(lua_touserdata(L, -1));
  lua_pop(L, 1);
  return im;
}

static void* allocator(void* ud, void* ptr, size_t osize, size_t nsize) {
  auto* im = static_cast<LuaScene::Impl*>(ud);
  size_t old = ptr ? osize : 0;
  if (nsize == 0) {
    if (ptr) im->used -= std::min(im->used, old);
    std::free(ptr);
    return nullptr;
  }
  if (im->used - std::min(im->used, old) + nsize > im->limits.memory_bytes) { im->oom = true; return nullptr; }
  void* p = std::realloc(ptr, nsize);
  if (p) im->used = im->used - std::min(im->used, old) + nsize;
  return p;
}

static void budget_hook(lua_State* L, lua_Debug*) { luaL_error(L, "instruction budget exceeded"); }

// A guarded call of the function and `nargs` arguments on the stack: budgeted, never throws. Returns true on success.
static bool guarded(lua_State* L, LuaScene::Impl* im, int nargs, int nresults) {
  im->ops = 0;
  lua_sethook(L, budget_hook, LUA_MASKCOUNT, static_cast<int>(im->limits.budget));
  int rc = lua_pcall(L, nargs, nresults, 0);
  lua_sethook(L, nullptr, 0, 0);
  if (rc != LUA_OK) {
    const char* msg = lua_tostring(L, -1);
    im->last_error = msg ? msg : "error";
    if (rc == LUA_ERRMEM) im->oom = true;
    lua_pop(L, 1);
    return false;
  }
  return true;
}

static long num(lua_State* L, int idx, const char* name) {
  if (!lua_isnumber(L, idx)) luaL_error(L, "%s must be a number", name);
  double v = lua_tonumber(L, idx);
  if (v != v) luaL_error(L, "%s must be a number", name);
  return static_cast<long>(std::floor(std::max(-1e6, std::min(1e6, v))));
}

static bool get_color(lua_State* L, int idx, Color* out) {
  if (!lua_istable(L, idx)) return false;
  int vals[3];
  for (int i = 0; i < 3; ++i) {
    lua_rawgeti(L, idx, i + 1);
    vals[i] = lua_isnumber(L, -1) ? static_cast<int>(std::max(0.0, std::min(255.0, lua_tonumber(L, -1)))) : 0;
    lua_pop(L, 1);
  }
  *out = Color{vals[0], vals[1], vals[2]};
  return true;
}
static Style get_style(lua_State* L, int idx) {
  Style s;
  if (!lua_istable(L, idx)) return s;
  lua_getfield(L, idx, "fg");
  Color c;
  if (get_color(L, lua_gettop(L), &c)) s.fg = c;
  lua_pop(L, 1);
  lua_getfield(L, idx, "bg");
  if (get_color(L, lua_gettop(L), &c)) s.bg = c;
  lua_pop(L, 1);
  lua_getfield(L, idx, "bold");
  s.bold = lua_toboolean(L, -1) != 0;
  lua_pop(L, 1);
  return s;
}
static void push_color(lua_State* L, Color c) {
  lua_createtable(L, 3, 0);
  lua_pushinteger(L, c.r); lua_rawseti(L, -2, 1);
  lua_pushinteger(L, c.g); lua_rawseti(L, -2, 2);
  lua_pushinteger(L, c.b); lua_rawseti(L, -2, 3);
}
static void push_colors(lua_State* L, const std::vector<Color>& v) {
  lua_createtable(L, static_cast<int>(v.size()), 0);
  for (size_t i = 0; i < v.size(); ++i) { push_color(L, v[i]); lua_rawseti(L, -2, static_cast<int>(i) + 1); }
}

// ---- canvas userdata ----
static Canvas* check_canvas(lua_State* L, int idx) {
  void* ud = luaL_checkudata(L, idx, CANVAS_MT);
  Canvas* c = *static_cast<Canvas**>(ud);
  if (!c) luaL_error(L, "canvas used after its draw call");
  return c;
}
static std::string text_arg(lua_State* L, int idx) {
  size_t n = 0;
  const char* s = luaL_checklstring(L, idx, &n);
  if (n > 4096) luaL_error(L, "text too long");
  return std::string(s, n);
}
static int l_put(lua_State* L) {
  Canvas* c = check_canvas(L, 1);
  long x = num(L, 2, "x"), y = num(L, 3, "y");
  size_t n = 0;
  const char* s = luaL_checklstring(L, 4, &n);
  if (n > 4096) return luaL_error(L, "text too long");
  Style st = get_style(L, 5);
  c->put(static_cast<int>(x), static_cast<int>(y), std::string(s, n), st);
  return 0;
}
static int l_fill(lua_State* L) {
  Canvas* c = check_canvas(L, 1);
  long x = num(L, 2, "x"), y = num(L, 3, "y"), w = num(L, 4, "w"), h = num(L, 5, "h");
  const char* ch = lua_isstring(L, 6) ? lua_tostring(L, 6) : " ";
  Style st = get_style(L, 7);
  c->fill(static_cast<int>(x), static_cast<int>(y), static_cast<int>(std::min(w, 1000L)), static_cast<int>(std::min(h, 1000L)), ch, st);
  return 0;
}
static int l_hline(lua_State* L) {
  Canvas* c = check_canvas(L, 1);
  long x = num(L, 2, "x"), y = num(L, 3, "y"), n = num(L, 4, "length");
  const char* ch = lua_isstring(L, 5) ? lua_tostring(L, 5) : "-";
  Style st = get_style(L, 6);
  c->hline(static_cast<int>(x), static_cast<int>(y), static_cast<int>(std::min(n, 1000L)), ch, st);
  return 0;
}
static int l_vline(lua_State* L) {
  Canvas* c = check_canvas(L, 1);
  long x = num(L, 2, "x"), y = num(L, 3, "y"), n = num(L, 4, "length");
  const char* ch = lua_isstring(L, 5) ? lua_tostring(L, 5) : "|";
  Style st = get_style(L, 6);
  c->vline(static_cast<int>(x), static_cast<int>(y), static_cast<int>(std::min(n, 1000L)), ch, st);
  return 0;
}
static int l_box(lua_State* L) {
  Canvas* c = check_canvas(L, 1);
  long x = num(L, 2, "x"), y = num(L, 3, "y"), w = num(L, 4, "w"), h = num(L, 5, "h");
  Style st = get_style(L, 6);
  LuaScene::Impl* im = impl_of(L);
  Glyphs g(im->ctx ? im->ctx->glyphs.unicode : true);
  c->box(static_cast<int>(x), static_cast<int>(y), static_cast<int>(std::min(w, 1000L)), static_cast<int>(std::min(h, 1000L)), g, st);
  return 0;
}
static int l_bar(lua_State* L) {
  Canvas* c = check_canvas(L, 1);
  long x = num(L, 2, "x"), y = num(L, 3, "y"), w = num(L, 4, "width");
  double frac = luaL_checknumber(L, 5);
  Style st = get_style(L, 6);
  Style es = lua_istable(L, 7) ? get_style(L, 7) : st;
  LuaScene::Impl* im = impl_of(L);
  Glyphs g(im->ctx ? im->ctx->glyphs.unicode : true);
  c->bar(static_cast<int>(x), static_cast<int>(y), static_cast<int>(std::min(w, 1000L)), frac, g, st, es);
  return 0;
}
static gfx::CellMode mode_arg(lua_State* L, int idx) {
  std::string m = lua_isstring(L, idx) ? lua_tostring(L, idx) : "quad";
  return m == "half" ? gfx::CellMode::Half : m == "braille" ? gfx::CellMode::Braille : gfx::CellMode::Quad;
}
// canvas:surface(s, col, row, mode, {shades = bool}): draw a pixel surface with its top-left at a cell, best fit per cell for the terminal.
static int l_surface(lua_State* L) {
  Canvas* c = check_canvas(L, 1);
  gfx::Surface* s = luagfx::check_surface(L, 2);
  long x = num(L, 3, "x"), y = num(L, 4, "y");
  gfx::CellOptions o;
  LuaScene::Impl* im = impl_of(L);
  if (im->ctx) { o.depth = gfx::cell_depth(*im->ctx->caps); o.unicode = im->ctx->glyphs.unicode; }
  o.mode = mode_arg(L, 5);
  if (lua_istable(L, 6)) {
    lua_getfield(L, 6, "shades");
    if (!lua_isnil(L, -1)) o.shades = lua_toboolean(L, -1) != 0;
    lua_pop(L, 1);
  }
  gfx::render_cells(*s, *c, static_cast<int>(x), static_cast<int>(y), o);
  return 0;
}
// canvas:pixels(mode) -> width, height of the surface that exactly fills this canvas in that mode.
static int l_pixels(lua_State* L) {
  Canvas* c = check_canvas(L, 1);
  gfx::CellMode m = mode_arg(L, 2);
  lua_pushinteger(L, c->width * gfx::cell_pixels_w(m));
  lua_pushinteger(L, c->height * gfx::cell_pixels_h(m));
  return 2;
}
static int l_canvas_index(lua_State* L) {
  Canvas* c = check_canvas(L, 1);
  const char* key = luaL_checkstring(L, 2);
  if (!std::strcmp(key, "width")) { lua_pushinteger(L, c->width); return 1; }
  if (!std::strcmp(key, "height")) { lua_pushinteger(L, c->height); return 1; }
  luaL_getmetatable(L, CANVAS_MT);
  lua_getfield(L, -1, "methods");
  lua_getfield(L, -1, key);
  return 1;
}


// ---- windows ----
using davisual_util::Json;
static void push_json(lua_State* L, const Json& v, int depth = 0) {
  if (depth > 6) { lua_pushnil(L); return; }
  switch (v.type()) {
    case Json::Bool: lua_pushboolean(L, v.as_bool()); break;
    case Json::Int: lua_pushinteger(L, static_cast<lua_Integer>(v.as_int())); break;
    case Json::Double: lua_pushnumber(L, v.as_double()); break;
    case Json::String: lua_pushstring(L, v.as_string().c_str()); break;
    case Json::Array:
      lua_createtable(L, static_cast<int>(v.arr().size()), 0);
      for (size_t i = 0; i < v.arr().size(); ++i) { push_json(L, v.arr()[i], depth + 1); lua_rawseti(L, -2, static_cast<int>(i) + 1); }
      break;
    case Json::Object:
      lua_createtable(L, 0, static_cast<int>(v.obj().size()));
      for (auto& kv : v.obj()) { push_json(L, kv.second, depth + 1); lua_setfield(L, -2, kv.first.c_str()); }
      break;
    default: lua_pushnil(L);
  }
}
static int win_queue(lua_State* L, Json op, bool with_ref) {
  LuaScene::Impl* im = impl_of(L);
  if (im->win_ops.size() >= 32) return luaL_error(L, "too many window requests");
  int ref = 0;
  if (with_ref) { ref = ++im->win_refs; op["ref"] = ref; }
  im->win_ops.push_back(op);
  if (with_ref) lua_pushinteger(L, ref); else lua_pushnil(L);
  return 1;
}
static Json win_op(const char* verb) { Json o = Json::object(); o["op"] = verb; return o; }
static int w_open(lua_State* L) {
  Json o = win_op("open");
  luaL_checktype(L, 1, LUA_TTABLE);
  lua_getfield(L, 1, "cols"); o["cols"] = static_cast<long long>(lua_isinteger(L, -1) ? lua_tointeger(L, -1) : -1); lua_pop(L, 1);
  lua_getfield(L, 1, "rows"); o["rows"] = static_cast<long long>(lua_isinteger(L, -1) ? lua_tointeger(L, -1) : -1); lua_pop(L, 1);
  lua_getfield(L, 1, "title"); if (lua_type(L, -1) == LUA_TSTRING) o["title"] = std::string(lua_tostring(L, -1)); lua_pop(L, 1);
  return win_queue(L, o, true);
}
static int w_wid(lua_State* L, const char* verb) {
  Json o = win_op(verb);
  o["w"] = static_cast<long long>(luaL_checkinteger(L, 1));
  return win_queue(L, o, true);
}
static int w_close(lua_State* L) { return w_wid(L, "close"); }
static int w_select(lua_State* L) { return w_wid(L, "select"); }
static int w_resize(lua_State* L) {
  Json o = win_op("resize");
  o["w"] = static_cast<long long>(luaL_checkinteger(L, 1));
  o["cols"] = static_cast<long long>(luaL_checkinteger(L, 2));
  o["rows"] = static_cast<long long>(luaL_checkinteger(L, 3));
  return win_queue(L, o, true);
}
static int w_title(lua_State* L) {
  Json o = win_op("title");
  o["w"] = static_cast<long long>(luaL_checkinteger(L, 1));
  o["title"] = std::string(luaL_checkstring(L, 2));
  return win_queue(L, o, false);
}
static int w_list(lua_State* L) { return win_queue(L, win_op("list"), true); }

// ---- audio ----
static const char* first_string(lua_State* L) {
  for (int i = 1; i <= lua_gettop(L); ++i) if (lua_type(L, i) == LUA_TSTRING) return lua_tostring(L, i);
  return nullptr;
}
static int l_cue(lua_State* L) {
  LuaScene::Impl* im = impl_of(L);
  const char* name = first_string(L);
  bool ok = false;
  if (name && im->ctx) { std::string n(name); ok = im->ctx->audio->cue(n); }
  lua_pushboolean(L, ok);
  return 1;
}
static int l_ctx_blip(lua_State* L) {
  LuaScene::Impl* im = impl_of(L);
  int base = lua_istable(L, 1) ? 2 : 1;
  double f = luaL_checknumber(L, base), ms = luaL_checknumber(L, base + 1);
  const char* wave = lua_isstring(L, base + 2) ? lua_tostring(L, base + 2) : "sq";
  double vol = lua_isnumber(L, base + 3) ? lua_tonumber(L, base + 3) : 0.3;
  bool ok = false;
  if (im->ctx) { std::string w(wave); ok = im->ctx->audio->blip(f, ms, w, vol); }
  lua_pushboolean(L, ok);
  return 1;
}

// ---- pixel API ----
static void count_op(lua_State* L, LuaScene::Impl* im) {
  if (++im->ops > MAX_OPS) luaL_error(L, "too many drawing operations");
}
static int p_clear(lua_State* L) { auto* im = impl_of(L); count_op(L, im); im->surface.clear(); return 0; }
static int p_pixel(lua_State* L) {
  auto* im = impl_of(L);
  count_op(L, im);
  long x = num(L, 1, "x"), y = num(L, 2, "y"), c = num(L, 3, "color");
  im->surface.pixel(static_cast<int>(x), static_cast<int>(y), static_cast<int>(std::max(0L, std::min(15L, c))));
  return 0;
}
static int p_rect(lua_State* L) {
  auto* im = impl_of(L);
  count_op(L, im);
  long x = num(L, 1, "x"), y = num(L, 2, "y"), w = num(L, 3, "w"), h = num(L, 4, "h"), c = num(L, 5, "color");
  im->surface.rect(static_cast<int>(x), static_cast<int>(y), static_cast<int>(std::max(0L, std::min<long>(PIXEL_W, w))),
                   static_cast<int>(std::max(0L, std::min<long>(PIXEL_H, h))), static_cast<int>(std::max(0L, std::min(15L, c))));
  return 0;
}
static int p_blip(lua_State* L) {
  auto* im = impl_of(L);
  count_op(L, im);
  long f = num(L, 1, "freq"), ms = num(L, 2, "ms");
  const char* w = lua_isstring(L, 3) ? lua_tostring(L, 3) : "sq";
  std::string wave = (!std::strcmp(w, "sq") || !std::strcmp(w, "tri") || !std::strcmp(w, "noise")) ? w : "sq";
  double vol = lua_isnumber(L, 4) ? lua_tonumber(L, 4) : 0.5;
  if (vol != vol) return luaL_error(L, "volume must be a number");
  f = std::max(30L, std::min(8000L, f));
  ms = std::max(5L, std::min(400L, ms));
  long v100 = std::max(0L, std::min(100L, static_cast<long>(std::floor(std::max(-1e6, std::min(1e6, vol * 100))))));
  if (im->ctx) im->ctx->audio->blip(static_cast<double>(f), static_cast<double>(ms), wave, v100 / 100.0);
  return 0;
}
static int p_held(lua_State* L) {
  auto* im = impl_of(L);
  const char* name = luaL_checkstring(L, 1);
  auto held = im->keys.held(im->now);
  lua_pushboolean(L, std::find(held.begin(), held.end(), std::string(name)) != held.end());
  return 1;
}

// ---- arcade ----
static int a_hud(lua_State* L) {
  Canvas* c = check_canvas(L, 1);
  auto* im = impl_of(L);
  int score = static_cast<int>(num(L, 3, "score"));
  int lives = lua_isnumber(L, 4) ? static_cast<int>(lua_tonumber(L, 4)) : -1;
  int level = lua_isnumber(L, 5) ? static_cast<int>(lua_tonumber(L, 5)) : -1;
  std::string title = text_arg(L, 2);
  if (im->ctx) hud(*c, *im->ctx, title, score, lives, level);
  return 0;
}
static int a_playfield(lua_State* L) {
  Canvas* c = check_canvas(L, 1);
  long w = num(L, 2, "w"), h = num(L, 3, "h");
  Rect r = playfield(*c, static_cast<int>(w), static_cast<int>(h));
  lua_createtable(L, 0, 4);
  lua_pushinteger(L, r.x); lua_setfield(L, -2, "x");
  lua_pushinteger(L, r.y); lua_setfield(L, -2, "y");
  lua_pushinteger(L, r.w); lua_setfield(L, -2, "w");
  lua_pushinteger(L, r.h); lua_setfield(L, -2, "h");
  return 1;
}
static int a_frame(lua_State* L) {
  Canvas* c = check_canvas(L, 1);
  auto* im = impl_of(L);
  luaL_checktype(L, 2, LUA_TTABLE);
  int v[4];
  for (int i = 0; i < 4; ++i) { lua_getfield(L, 2, i == 0 ? "x" : i == 1 ? "y" : i == 2 ? "w" : "h"); v[i] = static_cast<int>(lua_tonumber(L, -1)); lua_pop(L, 1); }
  Style st = lua_istable(L, 3) ? get_style(L, 3) : Style(DIM);
  if (im->ctx) frame(*c, Rect(v[0], v[1], v[2], v[3]), *im->ctx, st);
  return 0;
}
static int a_banner(lua_State* L) {
  Canvas* c = check_canvas(L, 1);
  std::string text = text_arg(L, 2);
  std::string sub = lua_isstring(L, 3) ? lua_tostring(L, 3) : "";
  bool good = lua_isnone(L, 4) || lua_toboolean(L, 4);
  banner(*c, text, sub, good);
  return 0;
}
static int a_footer(lua_State* L) {
  Canvas* c = check_canvas(L, 1);
  footer(*c, text_arg(L, 2));
  return 0;
}
static int s_gradient(lua_State* L) {
  luaL_checktype(L, 1, LUA_TTABLE);
  std::vector<Color> stops;
  int n = static_cast<int>(lua_rawlen(L, 1));
  if (n < 2) return luaL_error(L, "gradient needs two stops");
  for (int i = 1; i <= n; ++i) { lua_rawgeti(L, 1, i); Color c{}; get_color(L, lua_gettop(L), &c); stops.push_back(c); lua_pop(L, 1); }
  push_color(L, gradient(stops, luaL_checknumber(L, 2)));
  return 1;
}
static int s_compatible(lua_State* L) {
  lua_pushboolean(L, compatible(luaL_checkstring(L, 1)));
  return 1;
}

static int safe_rep(lua_State* L) {
  size_t l = 0, sl = 0;
  luaL_checklstring(L, 1, &l);
  lua_Integer n = luaL_checkinteger(L, 2);
  if (lua_isstring(L, 3)) luaL_checklstring(L, 3, &sl);
  if (n > 0 && (l + sl) * static_cast<size_t>(n) > MAX_STRING) return luaL_error(L, "string too large");
  lua_pushvalue(L, lua_upvalueindex(1));
  lua_insert(L, 1);
  lua_call(L, lua_gettop(L) - 1, 1);
  return 1;
}

// ---- the scene ----
static void copy_lib(lua_State* L, int env, const char* name, std::initializer_list<const char*> only = {}) {
  lua_getglobal(L, name);
  lua_newtable(L);
  lua_pushnil(L);
  while (lua_next(L, -3)) {
    bool take = only.size() == 0;
    for (auto o : only) if (lua_type(L, -2) == LUA_TSTRING && !std::strcmp(lua_tostring(L, -2), o)) take = true;
    if (take) { lua_pushvalue(L, -2); lua_insert(L, -2); lua_settable(L, -4); } else lua_pop(L, 1);
  }
  lua_remove(L, -2);
  lua_setfield(L, env, name);
}
static void set_fn(lua_State* L, int tbl, const char* name, lua_CFunction f) {
  lua_pushcfunction(L, f);
  lua_setfield(L, tbl < 0 ? tbl - 1 : tbl, name);
}

LuaScene::LuaScene(const std::string& entry_path, LuaSceneConfig config, LuaLimits limits) : impl_(new Impl) {
  impl_->self = this;
  impl_->limits = limits;
  impl_->cfg = config;
  L_ = lua_newstate(allocator, impl_.get());
  if (!L_) { failure = "could not start"; done = true; return; }
  lua_State* L = L_;
  lua_pushlightuserdata(L, &IMPL_KEY);
  lua_pushlightuserdata(L, impl_.get());
  lua_rawset(L, LUA_REGISTRYINDEX);
  luaL_requiref(L, "_G", luaopen_base, 1); lua_pop(L, 1);
  luaL_requiref(L, "math", luaopen_math, 1); lua_pop(L, 1);
  luaL_requiref(L, "string", luaopen_string, 1); lua_pop(L, 1);
  luaL_requiref(L, "table", luaopen_table, 1); lua_pop(L, 1);
  luaL_requiref(L, "utf8", luaopen_utf8, 1); lua_pop(L, 1);
  // string.rep is bounded; string.dump is gone.
  lua_getglobal(L, "string");
  lua_pushnil(L); lua_setfield(L, -2, "dump");
  lua_getfield(L, -1, "rep");
  lua_pushcclosure(L, safe_rep, 1);
  lua_setfield(L, -2, "rep");
  lua_pop(L, 1);
  // seed before the sandbox copies math
  lua_getglobal(L, "math"); lua_getfield(L, -1, "randomseed"); lua_pushinteger(L, config.seed); lua_pcall(L, 1, 0, 0); lua_pop(L, 1);

  // canvas metatable
  luaL_newmetatable(L, CANVAS_MT);
  lua_newtable(L);
  set_fn(L, -1, "put", l_put); set_fn(L, -1, "fill", l_fill); set_fn(L, -1, "hline", l_hline); set_fn(L, -1, "vline", l_vline);
  set_fn(L, -1, "box", l_box); set_fn(L, -1, "bar", l_bar);
  set_fn(L, -1, "surface", l_surface); set_fn(L, -1, "pixels", l_pixels);
  lua_setfield(L, -2, "methods");
  lua_pushcfunction(L, l_canvas_index);
  lua_setfield(L, -2, "__index");
  lua_pop(L, 1);

  // the sandbox environment
  lua_newtable(L);
  int env = lua_gettop(L);
  for (const char* name : {"assert", "error", "ipairs", "next", "pairs", "select", "tonumber", "tostring", "type", "setmetatable"}) {
    lua_getglobal(L, name);
    lua_setfield(L, env, name);
  }
  copy_lib(L, env, "math");
  copy_lib(L, env, "string");
  copy_lib(L, env, "table");
  copy_lib(L, env, "utf8");
  lua_pushinteger(L, PIXEL_W); lua_setfield(L, env, "W");
  lua_pushinteger(L, PIXEL_H); lua_setfield(L, env, "H");
  // pixel API
  lua_newtable(L); set_fn(L, -1, "clear", p_clear); set_fn(L, -1, "pixel", p_pixel); set_fn(L, -1, "rect", p_rect); lua_setfield(L, env, "gfx");
  lua_newtable(L); set_fn(L, -1, "blip", p_blip); lua_setfield(L, env, "sfx");
  lua_newtable(L); set_fn(L, -1, "held", p_held); lua_setfield(L, env, "input");
  // the sdk for rich scenes
  lua_newtable(L);
  lua_pushstring(L, "2.0"); lua_setfield(L, -2, "API_VERSION");
  set_fn(L, -1, "gradient", s_gradient);
  set_fn(L, -1, "compatible", s_compatible);
  lua_newtable(L);
  struct { const char* n; Color c; } named[] = {{"WHITE", WHITE}, {"GRAY", GRAY}, {"DIM", DIM}, {"CYAN", CYAN}, {"GREEN", GREEN}, {"RED", RED},
                                                 {"YELLOW", YELLOW}, {"PURPLE", PURPLE}, {"MAGENTA", MAGENTA}, {"ORANGE", ORANGE}};
  for (auto& n : named) { push_color(L, n.c); lua_setfield(L, -2, n.n); }
  push_colors(L, LOGO); lua_setfield(L, -2, "LOGO");
  push_colors(L, WINAMP); lua_setfield(L, -2, "WINAMP");
  push_colors(L, SCOPE); lua_setfield(L, -2, "SCOPE");
  push_colors(L, SPARKS); lua_setfield(L, -2, "SPARKS");
  lua_setfield(L, -2, "palette");
  lua_newtable(L);
  set_fn(L, -1, "hud", a_hud); set_fn(L, -1, "playfield", a_playfield); set_fn(L, -1, "frame", a_frame);
  set_fn(L, -1, "banner", a_banner); set_fn(L, -1, "footer", a_footer);
  lua_setfield(L, -2, "arcade");
  luagfx::open(L, -1);
  lua_setfield(L, env, "sdk");
  impl_->env_ref = luaL_ref(L, LUA_REGISTRYINDEX);

  // load the entry
  std::ifstream in(entry_path, std::ios::binary);
  std::string source((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  auto fail = [&](const std::string& why) { failure = why; done = true; result.clear(); };
  if (!in || source.size() > MAX_SOURCE || (!source.empty() && source[0] == '\x1b')) { fail("plugin rejected"); return; }
  if (luaL_loadbufferx(L, source.data(), source.size(), "=plugin", "t") != LUA_OK) { lua_pop(L, 1); { fail("plugin rejected"); return; } }
  lua_rawgeti(L, LUA_REGISTRYINDEX, impl_->env_ref);
  lua_setupvalue(L, -2, 1);
  if (!guarded(L, impl_.get(), 0, 0)) { fail(impl_->oom ? "plugin raised MemoryError" : "plugin raised error"); return; }
  lua_rawgeti(L, LUA_REGISTRYINDEX, impl_->env_ref);
  lua_getfield(L, -1, "create");
  bool rich = lua_isfunction(L, -1);
  lua_pop(L, 1);
  lua_getfield(L, -1, "tick");
  bool pixelp = lua_isfunction(L, -1);
  lua_pop(L, 2);
  if (rich) {
    lua_rawgeti(L, LUA_REGISTRYINDEX, impl_->env_ref);
    lua_getfield(L, -1, "create");
    lua_remove(L, -2);
    lua_pushstring(L, "2.0");
    if (!guarded(L, impl_.get(), 1, 1)) { fail(impl_->oom ? "plugin raised MemoryError" : "plugin raised error"); return; }
    if (!lua_istable(L, -1)) { lua_pop(L, 1); { fail("plugin rejected"); return; } }
    impl_->scene_ref = luaL_ref(L, LUA_REGISTRYINDEX);
    lua_rawgeti(L, LUA_REGISTRYINDEX, impl_->scene_ref);
    lua_getfield(L, -1, "title");
    if (lua_isstring(L, -1)) title = lua_tostring(L, -1);
    lua_pop(L, 1);
    lua_getfield(L, -1, "min_size");
    if (lua_istable(L, -1)) {
      lua_rawgeti(L, -1, 1); lua_rawgeti(L, -2, 2);
      if (lua_isnumber(L, -2) && lua_isnumber(L, -1)) min_size = std::make_pair(static_cast<int>(lua_tonumber(L, -2)), static_cast<int>(lua_tonumber(L, -1)));
      lua_pop(L, 2);
    }
    lua_pop(L, 2);
  } else if (pixelp) {
    pixel_ = true;
    min_size = std::make_pair(PIXEL_W, PIXEL_H / 2 + 2);
    lua_rawgeti(L, LUA_REGISTRYINDEX, impl_->env_ref);
    lua_getfield(L, -1, "init");
    if (lua_isfunction(L, -1)) {
      if (!guarded(L, impl_.get(), 0, 0)) { lua_pop(L, 1); { fail(impl_->oom ? "plugin raised MemoryError" : "plugin raised error"); return; } }
    } else lua_pop(L, 1);
    lua_pop(L, 1);
  } else {
    { fail("plugin rejected"); return; }
  }
}

std::string LuaScene::error_detail() const { return impl_ ? impl_->last_error : std::string(); }

LuaScene::~LuaScene() {
  if (L_) lua_close(L_);
}

static void fail_scene(LuaScene& s, LuaScene::Impl* im) {
  s.failure = im->oom ? "plugin raised MemoryError" : "plugin raised error";
  s.done = true;
  s.result.clear();
}

// Fills `ctx` (the persistent Lua table) for this call and leaves it on the stack.
static void push_ctx(lua_State* L, LuaScene::Impl* im, Context& ctx) {
  if (im->ctx_ref == LUA_NOREF) {
    lua_newtable(L);
    lua_newtable(L);  // glyphs
    lua_pushboolean(L, ctx.glyphs.unicode); lua_setfield(L, -2, "unicode");
    const Glyphs& g = ctx.glyphs;
    const std::pair<const char*, const std::string*> strs[] = {{"h", &g.h}, {"v", &g.v}, {"full", &g.full}, {"empty", &g.empty}, {"cap", &g.cap}, {"dot", &g.dot}};
    for (auto& s : strs) { lua_pushstring(L, s.second->c_str()); lua_setfield(L, -2, s.first); }
    lua_createtable(L, 9, 0);
    for (size_t i = 0; i < g.levels.size(); ++i) { lua_pushstring(L, g.levels[i].c_str()); lua_rawseti(L, -2, static_cast<int>(i) + 1); }
    lua_setfield(L, -2, "levels");
    lua_createtable(L, 4, 0);
    for (size_t i = 0; i < g.corners.size(); ++i) { lua_pushstring(L, g.corners[i].c_str()); lua_rawseti(L, -2, static_cast<int>(i) + 1); }
    lua_setfield(L, -2, "corners");
    lua_newtable(L);
    for (auto& kv : g.icons) { lua_pushstring(L, kv.second.c_str()); lua_setfield(L, -2, kv.first.c_str()); }
    lua_setfield(L, -2, "icons");
    lua_setfield(L, -2, "glyphs");
    lua_newtable(L);
    set_fn(L, -1, "cue", l_cue);
    set_fn(L, -1, "blip", l_ctx_blip);
    lua_setfield(L, -2, "audio");
    lua_newtable(L);
    set_fn(L, -1, "open", w_open); set_fn(L, -1, "close", w_close); set_fn(L, -1, "resize", w_resize);
    set_fn(L, -1, "select", w_select); set_fn(L, -1, "set_title", w_title); set_fn(L, -1, "list", w_list);
    lua_setfield(L, -2, "windows");
    lua_pushstring(L, ctx.caps->depth.c_str()); lua_setfield(L, -2, "depth");
    lua_pushboolean(L, ctx.caps->unicode); lua_setfield(L, -2, "unicode");
    lua_pushboolean(L, ctx.caps->console); lua_setfield(L, -2, "console");
    lua_pushvalue(L, -1);
    im->ctx_ref = luaL_ref(L, LUA_REGISTRYINDEX);
  } else {
    lua_rawgeti(L, LUA_REGISTRYINDEX, im->ctx_ref);
  }
  lua_pushinteger(L, ctx.width()); lua_setfield(L, -2, "width");
  lua_pushinteger(L, ctx.height()); lua_setfield(L, -2, "height");
  lua_pushboolean(L, ctx.reduced()); lua_setfield(L, -2, "reduced");
}

static void read_scene_state(LuaScene& s, LuaScene::Impl* im) {
  lua_State* L = s.state();
  lua_rawgeti(L, LUA_REGISTRYINDEX, im->scene_ref);
  lua_getfield(L, -1, "done");
  if (lua_toboolean(L, -1)) s.done = true;
  lua_pop(L, 1);
  lua_getfield(L, -1, "result");
  if (lua_type(L, -1) == LUA_TSTRING || lua_type(L, -1) == LUA_TNUMBER) s.result = lua_tostring(L, -1);
  else if (lua_type(L, -1) == LUA_TBOOLEAN) s.result = lua_toboolean(L, -1) ? "true" : "false";
  lua_pop(L, 2);
}

void LuaScene::start(Context& ctx) {
  if (!loaded() || pixel_) return;
  Impl* im = impl_.get();
  im->ctx = &ctx;
  lua_State* L = L_;
  lua_rawgeti(L, LUA_REGISTRYINDEX, im->scene_ref);
  lua_getfield(L, -1, "start");
  if (lua_isfunction(L, -1)) {
    lua_pushvalue(L, -2);
    push_ctx(L, im, ctx);
    if (!guarded(L, im, 2, 0)) fail_scene(*this, im);
  } else lua_pop(L, 1);
  lua_pop(L, 1);
  if (loaded()) read_scene_state(*this, im);
}

void LuaScene::update(double dt, Context& ctx, const std::vector<std::string>& actions) {
  if (!loaded()) return;
  Impl* im = impl_.get();
  im->ctx = &ctx;
  lua_State* L = L_;
  if (pixel_) {
    im->now += dt;
    if (im->cfg.input)
      for (auto& a : actions) {
        if (a == "up" || a == "down" || a == "left" || a == "right") im->keys.press(a, im->now);
        else if (a == "fire") { im->keys.press("fire", im->now); im->keys.press("space", im->now); }
        else if (a == "select") { im->keys.press("select", im->now); im->keys.press("return", im->now); }
      }
    lua_rawgeti(L, LUA_REGISTRYINDEX, im->env_ref);
    lua_getfield(L, -1, "tick");
    lua_remove(L, -2);
    lua_pushnumber(L, std::max(0.0, std::min(1.0, dt)));
    if (!guarded(L, im, 1, 0)) fail_scene(*this, im);
    return;
  }
  lua_rawgeti(L, LUA_REGISTRYINDEX, im->scene_ref);
  lua_getfield(L, -1, "update");
  if (lua_isfunction(L, -1)) {
    lua_pushvalue(L, -2);
    lua_pushnumber(L, dt);
    push_ctx(L, im, ctx);
    lua_createtable(L, static_cast<int>(actions.size()), 0);
    for (size_t i = 0; i < actions.size(); ++i) { lua_pushstring(L, actions[i].c_str()); lua_rawseti(L, -2, static_cast<int>(i) + 1); }
    if (!guarded(L, im, 4, 0)) fail_scene(*this, im);
  } else lua_pop(L, 1);
  lua_pop(L, 1);
  if (loaded()) read_scene_state(*this, im);
}

void LuaScene::draw(Canvas& canvas, Context& ctx) {
  if (!loaded()) return;
  Impl* im = impl_.get();
  im->ctx = &ctx;
  lua_State* L = L_;
  if (pixel_) {
    int scale = std::max(1, fit_scale(canvas.width, canvas.height));
    int cols = PIXEL_W, rows = PIXEL_H / 2;
    int x = std::max(0, (canvas.width - cols * scale) / 2), y = std::max(0, (canvas.height - rows * scale) / 2);
    im->surface.blit(canvas, x, y, ctx.glyphs.unicode, scale);
    return;
  }
  lua_rawgeti(L, LUA_REGISTRYINDEX, im->scene_ref);
  lua_getfield(L, -1, "draw");
  if (lua_isfunction(L, -1)) {
    lua_pushvalue(L, -2);
    Canvas** ud = static_cast<Canvas**>(lua_newuserdatauv(L, sizeof(Canvas*), 0));
    *ud = &canvas;
    luaL_setmetatable(L, CANVAS_MT);
    lua_pushvalue(L, -1);
    int ref = luaL_ref(L, LUA_REGISTRYINDEX);
    push_ctx(L, im, ctx);
    bool ok = guarded(L, im, 3, 0);
    lua_rawgeti(L, LUA_REGISTRYINDEX, ref);
    *static_cast<Canvas**>(lua_touserdata(L, -1)) = nullptr;  // the canvas is only valid during its draw call
    lua_pop(L, 1);
    luaL_unref(L, LUA_REGISTRYINDEX, ref);
    if (!ok) fail_scene(*this, im);
  } else lua_pop(L, 1);
  lua_pop(L, 1);
}

std::vector<std::string> LuaScene::plain_lines(Context& ctx) {
  std::vector<std::string> out;
  if (pixel_ || !loaded() || impl_->scene_ref == LUA_NOREF) return {title + " (needs a graphical terminal)"};
  Impl* im = impl_.get();
  im->ctx = &ctx;
  lua_State* L = L_;
  lua_rawgeti(L, LUA_REGISTRYINDEX, im->scene_ref);
  lua_getfield(L, -1, "plain_lines");
  if (lua_isfunction(L, -1)) {
    lua_pushvalue(L, -2);
    push_ctx(L, im, ctx);
    if (guarded(L, im, 2, 1)) {
      if (lua_istable(L, -1)) {
        int n = static_cast<int>(lua_rawlen(L, -1));
        for (int i = 1; i <= n && i <= 100; ++i) { lua_rawgeti(L, -1, i); if (lua_isstring(L, -1)) out.push_back(lua_tostring(L, -1)); lua_pop(L, 1); }
      }
      lua_pop(L, 1);
    }
  } else {
    lua_pop(L, 1);
    if (!title.empty()) out.push_back(title);
  }
  lua_pop(L, 1);
  return out;
}

std::vector<Json> LuaScene::take_window_ops() {
  std::vector<Json> out;
  out.swap(impl_->win_ops);
  return out;
}

// Calls scene[hook](self, args..., ctx); `push_args` pushes the middle arguments and returns their count.
template <class F>
static void call_hook(LuaScene& s, LuaScene::Impl* im, Context& ctx, const char* hook, F push_args) {
  if (!s.loaded() || im->scene_ref == LUA_NOREF) return;
  lua_State* L = s.state();
  im->ctx = &ctx;
  lua_rawgeti(L, LUA_REGISTRYINDEX, im->scene_ref);
  lua_getfield(L, -1, hook);
  if (lua_isfunction(L, -1)) {
    lua_pushvalue(L, -2);
    int n = push_args(L);
    push_ctx(L, im, ctx);
    if (!guarded(L, im, n + 2, 0)) fail_scene(s, im);
  } else lua_pop(L, 1);
  lua_pop(L, 1);
}

void LuaScene::window_events(const std::vector<Json>& events, Context& ctx) {
  for (auto& e : events) call_hook(*this, impl_.get(), ctx, "on_window_event", [&](lua_State* L) { push_json(L, e); return 1; });
}
void LuaScene::window_input(int wid, const std::vector<std::string>& actions, Context& ctx) {
  call_hook(*this, impl_.get(), ctx, "window_actions", [&](lua_State* L) {
    lua_pushinteger(L, wid);
    lua_createtable(L, static_cast<int>(actions.size()), 0);
    for (size_t i = 0; i < actions.size(); ++i) { lua_pushstring(L, actions[i].c_str()); lua_rawseti(L, -2, static_cast<int>(i) + 1); }
    return 2;
  });
}
bool LuaScene::draw_window(Canvas& canvas, int wid, Context& ctx) {
  Impl* im = impl_.get();
  if (!loaded() || im->scene_ref == LUA_NOREF) return false;
  lua_State* L = L_;
  im->ctx = &ctx;
  lua_rawgeti(L, LUA_REGISTRYINDEX, im->scene_ref);
  lua_getfield(L, -1, "draw_window");
  if (!lua_isfunction(L, -1)) { lua_pop(L, 2); return false; }
  lua_pushvalue(L, -2);
  Canvas** ud = static_cast<Canvas**>(lua_newuserdatauv(L, sizeof(Canvas*), 0));
  *ud = &canvas;
  luaL_setmetatable(L, CANVAS_MT);
  lua_pushvalue(L, -1);
  int ref = luaL_ref(L, LUA_REGISTRYINDEX);
  lua_pushinteger(L, wid);
  push_ctx(L, im, ctx);
  bool ok = guarded(L, im, 4, 0);
  lua_rawgeti(L, LUA_REGISTRYINDEX, ref);
  *static_cast<Canvas**>(lua_touserdata(L, -1)) = nullptr;
  lua_pop(L, 1);
  luaL_unref(L, LUA_REGISTRYINDEX, ref);
  if (!ok) fail_scene(*this, im);
  lua_pop(L, 1);
  return ok;
}

bool LuaScene::run_script(const std::string& path, std::string* error) {
  Impl* im = impl_.get();
  lua_State* L = L_;
  std::ifstream in(path, std::ios::binary);
  std::string source((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  if (!in) { *error = "cannot read " + path; return false; }
  if (luaL_loadbufferx(L, source.data(), source.size(), ("=" + path).c_str(), "t") != LUA_OK) { *error = lua_tostring(L, -1); lua_pop(L, 1); return false; }
  lua_rawgeti(L, LUA_REGISTRYINDEX, im->env_ref);
  if (im->scene_ref != LUA_NOREF) { lua_rawgeti(L, LUA_REGISTRYINDEX, im->scene_ref); lua_setfield(L, -2, "scene"); }
  lua_setupvalue(L, -2, 1);
  im->limits.budget = 50000000;
  bool ok = guarded(L, im, 0, 0);
  if (!ok) *error = im->last_error;
  return ok;
}

}  // namespace davisual
