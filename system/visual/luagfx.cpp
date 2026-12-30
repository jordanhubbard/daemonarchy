// SPDX-License-Identifier: BSD-2-Clause
// sdk.gfx for Lua scenes. Surfaces are userdata owned by the Lua state; the total pixel count is capped so a scene cannot take the host's memory.
//
//   local s = sdk.gfx.new(160, 100, "#000000")        s.w, s.h
//   s:rect(x, y, w, h, c)  s:frame  s:hline  s:vline  s:line(x0, y0, x1, y1, c, width)  s:disc(cx, cy, r, c)  s:ring(cx, cy, r, t, c)
//   s:polygon({{x, y}, ...}, c)  s:polyline(pts, c, width, closed)  s:round_rect(x, y, w, h, r, c)
//   s:gradient_v(x, y, w, h, {c1, c2, ...})  s:gradient_h  s:radial(cx, cy, r, c_centre, c_edge)
//   s:blit(src, x, y, opacity, flip)  s:blit_scaled(src, x, y, w, h, bilinear, opacity)  s:scaled(w, h, bilinear)  s:crop(x, y, w, h)
//   s:text(x, y, str, c, scale, smooth)  s:text_gradient(x, y, str, {c1, c2}, scale, smooth)  s:fade_to(c, t)  s:brightness(f)
//   s:get(x, y) -> r, g, b, a   s:set(x, y, c)
//   sdk.gfx.sprite({"..a..", ".aaa."}, {a = "#ff0000"})   sdk.gfx.text_width(str, scale)   sdk.gfx.hsv(h, s, v)   sdk.gfx.lerp(c1, c2, t)
//   sdk.gfx.transition(a, b, "dissolve", t, seed)   sdk.gfx.transitions   sdk.gfx.quantize(s, "vt16", "bayer4")   sdk.gfx.ease("bounce", t)
//   sdk.gfx.sparks(seed, gravity): :emit(x, y, n, speed, life, c, spread, direction) :step(dt) :draw(surface, glow) :count()
// A colour is {r, g, b [, a]} (0..255) or "#rrggbb[aa]".
#include <cmath>
#include <cstring>
#include <memory>

extern "C" {
#include "lauxlib.h"
#include "lua.h"
}

#include "luagfx.hpp"

namespace davisual::luagfx {

namespace {
using gfx::Px;
using gfx::Surface;

const char* const SURFACE_MT = "davisual.surface";
const char* const SPARKS_MT = "davisual.sparks";
constexpr long MAX_SIDE = 1024;
constexpr long MAX_TOTAL_PIXELS = 8L << 20;  // all live surfaces of one scene
thread_local long t_pixels = 0;

struct Holder { Surface* s; };

double dnum(lua_State* L, int i) {
  double v = luaL_checknumber(L, i);
  if (v != v) luaL_error(L, "number expected");
  return std::max(-1e6, std::min(1e6, v));
}
int inum(lua_State* L, int i) { return static_cast<int>(std::floor(dnum(L, i))); }
double dopt(lua_State* L, int i, double def) { return lua_isnoneornil(L, i) ? def : dnum(L, i); }

Px get_px(lua_State* L, int idx) {
  if (lua_type(L, idx) == LUA_TSTRING) return gfx::parse_hex(lua_tostring(L, idx));
  if (!lua_istable(L, idx)) luaL_error(L, "colour expected: {r, g, b[, a]} or \"#rrggbb\"");
  int v[4] = {0, 0, 0, 255};
  for (int i = 0; i < 4; ++i) {
    lua_rawgeti(L, idx, i + 1);
    if (lua_isnumber(L, -1)) v[i] = static_cast<int>(std::max(0.0, std::min(255.0, lua_tonumber(L, -1))));
    lua_pop(L, 1);
  }
  return gfx::rgb(v[0], v[1], v[2], v[3]);
}
void push_px(lua_State* L, Px p) {
  lua_createtable(L, 4, 0);
  lua_pushinteger(L, p.r); lua_rawseti(L, -2, 1);
  lua_pushinteger(L, p.g); lua_rawseti(L, -2, 2);
  lua_pushinteger(L, p.b); lua_rawseti(L, -2, 3);
  lua_pushinteger(L, p.a); lua_rawseti(L, -2, 4);
}
std::vector<Px> get_stops(lua_State* L, int idx) {
  luaL_checktype(L, idx, LUA_TTABLE);
  std::vector<Px> v;
  int n = static_cast<int>(lua_rawlen(L, idx));
  if (n < 1 || n > 64) luaL_error(L, "1 to 64 colour stops expected");
  for (int i = 1; i <= n; ++i) { lua_rawgeti(L, idx, i); v.push_back(get_px(L, lua_gettop(L))); lua_pop(L, 1); }
  return v;
}
std::vector<std::pair<double, double>> get_points(lua_State* L, int idx) {
  luaL_checktype(L, idx, LUA_TTABLE);
  std::vector<std::pair<double, double>> v;
  int n = static_cast<int>(lua_rawlen(L, idx));
  if (n > 512) luaL_error(L, "too many points");
  for (int i = 1; i <= n; ++i) {
    lua_rawgeti(L, idx, i);
    if (!lua_istable(L, -1)) luaL_error(L, "point {x, y} expected");
    lua_rawgeti(L, -1, 1); lua_rawgeti(L, -2, 2);
    v.emplace_back(lua_tonumber(L, -2), lua_tonumber(L, -1));
    lua_pop(L, 3);
  }
  return v;
}
std::string str_arg(lua_State* L, int i) {
  size_t n = 0;
  const char* s = luaL_checklstring(L, i, &n);
  if (n > 2048) luaL_error(L, "text too long");
  return std::string(s, n);
}

Surface* make(lua_State* L, int w, int h, Px fill) {
  if (w < 1 || h < 1 || w > MAX_SIDE || h > MAX_SIDE) luaL_error(L, "surface size out of range (1..%d)", static_cast<int>(MAX_SIDE));
  if (t_pixels + static_cast<long>(w) * h > MAX_TOTAL_PIXELS) luaL_error(L, "surface budget exceeded");
  auto* holder = static_cast<Holder*>(lua_newuserdatauv(L, sizeof(Holder), 0));
  holder->s = new Surface(w, h, fill);
  t_pixels += static_cast<long>(w) * h;
  luaL_setmetatable(L, SURFACE_MT);
  return holder->s;
}
Surface* adopt(lua_State* L, Surface&& s) {
  if (t_pixels + static_cast<long>(s.w) * s.h > MAX_TOTAL_PIXELS) luaL_error(L, "surface budget exceeded");
  auto* holder = static_cast<Holder*>(lua_newuserdatauv(L, sizeof(Holder), 0));
  holder->s = new Surface(std::move(s));
  t_pixels += static_cast<long>(holder->s->w) * holder->s->h;
  luaL_setmetatable(L, SURFACE_MT);
  return holder->s;
}

int s_gc(lua_State* L) {
  auto* h = static_cast<Holder*>(luaL_checkudata(L, 1, SURFACE_MT));
  if (h->s) { t_pixels -= static_cast<long>(h->s->w) * h->s->h; delete h->s; h->s = nullptr; }
  return 0;
}

int g_new(lua_State* L) {
  int w = inum(L, 1), h = inum(L, 2);
  make(L, w, h, lua_isnoneornil(L, 3) ? Px{0, 0, 0, 255} : get_px(L, 3));
  return 1;
}
int g_sprite(lua_State* L) {
  luaL_checktype(L, 1, LUA_TTABLE);
  luaL_checktype(L, 2, LUA_TTABLE);
  std::vector<std::string> rows;
  int n = static_cast<int>(lua_rawlen(L, 1));
  if (n > MAX_SIDE) return luaL_error(L, "sprite too tall");
  for (int i = 1; i <= n; ++i) { lua_rawgeti(L, 1, i); rows.push_back(str_arg(L, lua_gettop(L))); lua_pop(L, 1); }
  std::map<char, Px> colours;
  lua_pushnil(L);
  while (lua_next(L, 2)) {
    if (lua_type(L, -2) == LUA_TSTRING && lua_rawlen(L, -2) == 1) colours[lua_tostring(L, -2)[0]] = get_px(L, lua_gettop(L));
    lua_pop(L, 1);
  }
  Surface s = Surface::from_rows(rows, colours);
  if (s.w < 1 || s.h < 1) return luaL_error(L, "empty sprite");
  adopt(L, std::move(s));
  return 1;
}

#define SELF Surface* s = check_surface(L, 1)
int m_clear(lua_State* L) { SELF; s->clear(lua_isnoneornil(L, 2) ? Px{0, 0, 0, 255} : get_px(L, 2)); return 0; }
int m_rect(lua_State* L) { SELF; s->rect(inum(L, 2), inum(L, 3), inum(L, 4), inum(L, 5), get_px(L, 6)); return 0; }
int m_frame(lua_State* L) { SELF; s->frame(inum(L, 2), inum(L, 3), inum(L, 4), inum(L, 5), get_px(L, 6), static_cast<int>(dopt(L, 7, 1))); return 0; }
int m_hline(lua_State* L) { SELF; s->hline(inum(L, 2), inum(L, 3), inum(L, 4), get_px(L, 5)); return 0; }
int m_vline(lua_State* L) { SELF; s->vline(inum(L, 2), inum(L, 3), inum(L, 4), get_px(L, 5)); return 0; }
int m_line(lua_State* L) { SELF; s->line(dnum(L, 2), dnum(L, 3), dnum(L, 4), dnum(L, 5), get_px(L, 6), dopt(L, 7, 1.0)); return 0; }
int m_disc(lua_State* L) { SELF; s->disc(dnum(L, 2), dnum(L, 3), dnum(L, 4), get_px(L, 5)); return 0; }
int m_ring(lua_State* L) { SELF; s->ring(dnum(L, 2), dnum(L, 3), dnum(L, 4), dnum(L, 5), get_px(L, 6)); return 0; }
int m_polygon(lua_State* L) { SELF; s->polygon(get_points(L, 2), get_px(L, 3)); return 0; }
int m_polyline(lua_State* L) { SELF; s->polyline(get_points(L, 2), get_px(L, 3), dopt(L, 4, 1.0), lua_toboolean(L, 5) != 0); return 0; }
int m_round_rect(lua_State* L) { SELF; s->round_rect(dnum(L, 2), dnum(L, 3), dnum(L, 4), dnum(L, 5), dnum(L, 6), get_px(L, 7)); return 0; }
int m_gradient_v(lua_State* L) { SELF; s->gradient_v(inum(L, 2), inum(L, 3), inum(L, 4), inum(L, 5), get_stops(L, 6)); return 0; }
int m_gradient_h(lua_State* L) { SELF; s->gradient_h(inum(L, 2), inum(L, 3), inum(L, 4), inum(L, 5), get_stops(L, 6)); return 0; }
int m_radial(lua_State* L) { SELF; s->gradient_radial(dnum(L, 2), dnum(L, 3), dnum(L, 4), get_px(L, 5), get_px(L, 6)); return 0; }
int m_blit(lua_State* L) {
  SELF;
  Surface* src = check_surface(L, 2);
  int f = static_cast<int>(dopt(L, 6, 0));
  s->blit(*src, inum(L, 3), inum(L, 4), dopt(L, 5, 1.0), static_cast<gfx::Flip>(f & 3));
  return 0;
}
int m_blit_scaled(lua_State* L) {
  SELF;
  Surface* src = check_surface(L, 2);
  int dw = inum(L, 5), dh = inum(L, 6);
  if (dw > 4096 || dh > 4096) return luaL_error(L, "size out of range");
  s->blit_scaled(*src, inum(L, 3), inum(L, 4), dw, dh, lua_toboolean(L, 7) != 0, dopt(L, 8, 1.0));
  return 0;
}
int m_scaled(lua_State* L) { SELF; int w = inum(L, 2), h = inum(L, 3); if (w < 1 || h < 1 || w > MAX_SIDE || h > MAX_SIDE) return luaL_error(L, "size out of range"); adopt(L, s->scaled(w, h, lua_toboolean(L, 4) != 0)); return 1; }
int m_crop(lua_State* L) { SELF; int w = inum(L, 4), h = inum(L, 5); if (w < 1 || h < 1 || w > MAX_SIDE || h > MAX_SIDE) return luaL_error(L, "size out of range"); adopt(L, s->crop(inum(L, 2), inum(L, 3), w, h)); return 1; }
int m_copy(lua_State* L) { SELF; adopt(L, Surface(*s)); return 1; }
int m_text(lua_State* L) { SELF; gfx::draw_text(*s, inum(L, 2), inum(L, 3), str_arg(L, 4), get_px(L, 5), std::max(1, std::min(16, static_cast<int>(dopt(L, 6, 1)))), lua_toboolean(L, 7) != 0); return 0; }
int m_text_gradient(lua_State* L) {
  SELF;
  gfx::draw_text_gradient(*s, inum(L, 2), inum(L, 3), str_arg(L, 4), get_stops(L, 5), std::max(1, std::min(16, static_cast<int>(dopt(L, 6, 1)))), lua_toboolean(L, 7) != 0);
  return 0;
}
int m_fade_to(lua_State* L) { SELF; s->fade_to(get_px(L, 2), dnum(L, 3)); return 0; }
int m_brightness(lua_State* L) { SELF; s->brightness(dnum(L, 2)); return 0; }
int m_get(lua_State* L) { SELF; Px p = s->get(inum(L, 2), inum(L, 3)); lua_pushinteger(L, p.r); lua_pushinteger(L, p.g); lua_pushinteger(L, p.b); lua_pushinteger(L, p.a); return 4; }
int m_set(lua_State* L) { SELF; s->set(inum(L, 2), inum(L, 3), get_px(L, 4)); return 0; }
int s_index(lua_State* L) {
  Surface* s = check_surface(L, 1);
  const char* key = luaL_checkstring(L, 2);
  if (!std::strcmp(key, "w")) { lua_pushinteger(L, s->w); return 1; }
  if (!std::strcmp(key, "h")) { lua_pushinteger(L, s->h); return 1; }
  luaL_getmetatable(L, SURFACE_MT);
  lua_getfield(L, -1, "methods");
  lua_getfield(L, -1, key);
  return 1;
}

int g_text_width(lua_State* L) { lua_pushinteger(L, gfx::text_width(str_arg(L, 1), std::max(1, std::min(16, static_cast<int>(dopt(L, 2, 1)))))); return 1; }
int g_hsv(lua_State* L) { push_px(L, gfx::hsv(dnum(L, 1), dnum(L, 2), dnum(L, 3))); return 1; }
int g_lerp(lua_State* L) { push_px(L, gfx::lerp(get_px(L, 1), get_px(L, 2), dnum(L, 3))); return 1; }
int g_over(lua_State* L) { push_px(L, gfx::over(get_px(L, 1), get_px(L, 2), dopt(L, 3, 1.0))); return 1; }
int g_ease(lua_State* L) { lua_pushnumber(L, gfx::apply_ease(luaL_checkstring(L, 1), dnum(L, 2))); return 1; }
int g_transition(lua_State* L) {
  Surface* a = check_surface(L, 1);
  Surface* b = check_surface(L, 2);
  gfx::Transition k;
  if (!gfx::transition_kind(luaL_checkstring(L, 3), &k)) return luaL_error(L, "unknown transition");
  if (a->w != b->w || a->h != b->h) return luaL_error(L, "transition surfaces must be the same size");
  adopt(L, gfx::transition(*a, *b, k, dnum(L, 4), static_cast<uint32_t>(dopt(L, 5, 1))));
  return 1;
}
int g_quantize(lua_State* L) {
  Surface* s = check_surface(L, 1);
  std::string pal = luaL_checkstring(L, 2), d = lua_isstring(L, 3) ? lua_tostring(L, 3) : "none";
  gfx::Dither dither = d == "bayer4" ? gfx::Dither::Bayer4 : d == "bayer8" ? gfx::Dither::Bayer8 : d == "fs" ? gfx::Dither::FloydSteinberg : gfx::Dither::None;
  adopt(L, gfx::quantize(*s, pal == "xterm256" ? gfx::palette_xterm256() : gfx::palette_vt16(), dither));
  return 1;
}

int sp_new(lua_State* L) {
  using SparksPtr = std::shared_ptr<gfx::Sparks>;
  unsigned seed = static_cast<unsigned>(dopt(L, 1, 1993));
  double gravity = dopt(L, 2, 90.0);
  auto* p = static_cast<SparksPtr*>(lua_newuserdatauv(L, sizeof(SparksPtr), 0));
  new (p) SparksPtr(std::make_shared<gfx::Sparks>(seed, gravity));
  luaL_setmetatable(L, SPARKS_MT);
  return 1;
}
gfx::Sparks* check_sparks(lua_State* L, int i) {
  auto* p = static_cast<std::shared_ptr<gfx::Sparks>*>(luaL_checkudata(L, i, SPARKS_MT));
  return p->get();
}
int sp_gc(lua_State* L) {
  auto* p = static_cast<std::shared_ptr<gfx::Sparks>*>(luaL_checkudata(L, 1, SPARKS_MT));
  p->~shared_ptr();
  return 0;
}
int sp_emit(lua_State* L) {
  gfx::Sparks* sp = check_sparks(L, 1);
  int n = std::max(0, std::min(500, inum(L, 4)));
  if (sp->count() > 4000) return 0;
  sp->emit(dnum(L, 2), dnum(L, 3), n, dopt(L, 5, 60), dopt(L, 6, 0.8), lua_isnoneornil(L, 7) ? Px{255, 200, 80, 255} : get_px(L, 7), dopt(L, 8, 360), dopt(L, 9, 0));
  return 0;
}
int sp_step(lua_State* L) { check_sparks(L, 1)->step(dnum(L, 2)); return 0; }
int sp_draw(lua_State* L) { check_sparks(L, 1)->draw(*check_surface(L, 2), dopt(L, 3, 1.5)); return 0; }
int sp_count(lua_State* L) { lua_pushinteger(L, static_cast<lua_Integer>(check_sparks(L, 1)->count())); return 1; }
}  // namespace

Surface* check_surface(lua_State* L, int idx) {
  auto* h = static_cast<Holder*>(luaL_checkudata(L, idx, SURFACE_MT));
  if (!h->s) luaL_error(L, "surface used after it was freed");
  return h->s;
}

void open(lua_State* L, int sdk_index) {
  sdk_index = lua_absindex(L, sdk_index);
  auto reg = [&](const luaL_Reg* fns) { for (; fns->name; ++fns) { lua_pushcfunction(L, fns->func); lua_setfield(L, -2, fns->name); } };
  static const luaL_Reg methods[] = {
      {"clear", m_clear}, {"rect", m_rect}, {"frame", m_frame}, {"hline", m_hline}, {"vline", m_vline}, {"line", m_line}, {"disc", m_disc},
      {"ring", m_ring}, {"polygon", m_polygon}, {"polyline", m_polyline}, {"round_rect", m_round_rect}, {"gradient_v", m_gradient_v},
      {"gradient_h", m_gradient_h}, {"radial", m_radial}, {"blit", m_blit}, {"blit_scaled", m_blit_scaled}, {"scaled", m_scaled},
      {"crop", m_crop}, {"copy", m_copy}, {"text", m_text}, {"text_gradient", m_text_gradient}, {"fade_to", m_fade_to},
      {"brightness", m_brightness}, {"get", m_get}, {"set", m_set}, {nullptr, nullptr}};
  luaL_newmetatable(L, SURFACE_MT);
  lua_newtable(L);
  reg(methods);
  lua_setfield(L, -2, "methods");
  lua_pushcfunction(L, s_index); lua_setfield(L, -2, "__index");
  lua_pushcfunction(L, s_gc); lua_setfield(L, -2, "__gc");
  lua_pop(L, 1);
  static const luaL_Reg sparks_methods[] = {{"emit", sp_emit}, {"step", sp_step}, {"draw", sp_draw}, {"count", sp_count}, {nullptr, nullptr}};
  luaL_newmetatable(L, SPARKS_MT);
  lua_newtable(L);
  reg(sparks_methods);
  lua_setfield(L, -2, "__index");
  lua_pushcfunction(L, sp_gc); lua_setfield(L, -2, "__gc");
  lua_pop(L, 1);

  lua_newtable(L);
  static const luaL_Reg fns[] = {{"new", g_new}, {"sprite", g_sprite}, {"text_width", g_text_width}, {"hsv", g_hsv}, {"lerp", g_lerp}, {"over", g_over},
                                 {"ease", g_ease}, {"transition", g_transition}, {"quantize", g_quantize}, {"sparks", sp_new}, {nullptr, nullptr}};
  reg(fns);
  lua_newtable(L);
  const auto& names = gfx::transition_names();
  for (size_t i = 0; i < names.size(); ++i) { lua_pushstring(L, names[i].c_str()); lua_rawseti(L, -2, static_cast<int>(i) + 1); }
  lua_setfield(L, -2, "transitions");
  lua_pushinteger(L, gfx::FONT_W); lua_setfield(L, -2, "font_w");
  lua_pushinteger(L, gfx::FONT_H); lua_setfield(L, -2, "font_h");
  lua_setfield(L, sdk_index, "gfx");
}

}  // namespace davisual::luagfx
