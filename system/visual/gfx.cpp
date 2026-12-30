// SPDX-License-Identifier: BSD-2-Clause
// Pixel layer of the visual SDK: colour, surface drawing, gradients, scaling, quantisation, transitions, sparks, PNG.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>

#include "gfx.hpp"

namespace davisual::gfx {

namespace {
const double PI = 3.14159265358979323846;
inline double clamp01(double v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }
inline double sstep(double e0, double e1, double x) {
  double t = clamp01((x - e0) / (e1 - e0));
  return t * t * (3 - 2 * t);
}

struct Luts {
  std::array<float, 256> to_lin;
  std::array<uint8_t, 4096> to_srgb;
  Luts() {
    for (int i = 0; i < 256; ++i) {
      double c = i / 255.0;
      to_lin[i] = static_cast<float>(c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4));
    }
    for (int i = 0; i < 4096; ++i) {
      double l = i / 4095.0;
      double c = l <= 0.0031308 ? l * 12.92 : 1.055 * std::pow(l, 1 / 2.4) - 0.055;
      to_srgb[i] = static_cast<uint8_t>(std::lround(clamp01(c) * 255));
    }
  }
};
const Luts& luts() {
  static const Luts l;
  return l;
}
inline float lin(uint8_t v) { return luts().to_lin[v]; }
inline uint8_t srgb(float v) {
  if (!(v > 0)) return 0;
  if (v >= 1) return 255;
  return luts().to_srgb[static_cast<int>(v * 4095.0f + 0.5f)];
}
inline uint8_t byte(double v) { return static_cast<uint8_t>(std::lround(std::max(0.0, std::min(255.0, v)))); }
}  // namespace

// ---- colour ----------------------------------------------------------------------------------------------------
Px rgb(int r, int g, int b, int a) {
  auto c = [](int v) { return static_cast<uint8_t>(std::max(0, std::min(255, v))); };
  return Px{c(r), c(g), c(b), c(a)};
}
Px from_color(const Color& c) { return rgb(c.r, c.g, c.b); }
Color to_color(const Px& p) { return Color{p.r, p.g, p.b}; }
Px parse_hex(const std::string& hex) {
  auto hv = [](char c) { return c >= '0' && c <= '9' ? c - '0' : (c >= 'a' && c <= 'f' ? c - 'a' + 10 : (c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1)); };
  if ((hex.size() != 7 && hex.size() != 9) || hex[0] != '#') return Px{0, 0, 0, 255};
  int v[8] = {0, 0, 0, 0, 0, 0, 15, 15};
  for (size_t i = 1; i < hex.size(); ++i) {
    int d = hv(hex[i]);
    if (d < 0) return Px{0, 0, 0, 255};
    v[i - 1] = d;
  }
  return Px{static_cast<uint8_t>(v[0] * 16 + v[1]), static_cast<uint8_t>(v[2] * 16 + v[3]), static_cast<uint8_t>(v[4] * 16 + v[5]),
            static_cast<uint8_t>(v[6] * 16 + v[7])};
}
float srgb_to_linear(uint8_t v) { return lin(v); }
uint8_t linear_to_srgb(float v) { return srgb(v); }

Px lerp(Px a, Px b, double t) {
  t = clamp01(t);
  if (t <= 0) return a;
  if (t >= 1) return b;
  float ft = static_cast<float>(t);
  Px o;
  o.r = srgb(lin(a.r) + (lin(b.r) - lin(a.r)) * ft);
  o.g = srgb(lin(a.g) + (lin(b.g) - lin(a.g)) * ft);
  o.b = srgb(lin(a.b) + (lin(b.b) - lin(a.b)) * ft);
  o.a = byte(a.a + (b.a - a.a) * t);
  return o;
}
Px over(Px d, Px s, double cover) {
  double sa = s.a / 255.0 * clamp01(cover);
  if (sa <= 0) return d;
  if (sa >= 1 || d.a == 0) {
    Px o = s;
    o.a = byte(sa * 255);
    return o;
  }
  double da = d.a / 255.0, oa = sa + da * (1 - sa);
  float ws = static_cast<float>(sa / oa), wd = static_cast<float>(da * (1 - sa) / oa);
  Px o;
  o.r = srgb(lin(s.r) * ws + lin(d.r) * wd);
  o.g = srgb(lin(s.g) * ws + lin(d.g) * wd);
  o.b = srgb(lin(s.b) * ws + lin(d.b) * wd);
  o.a = byte(oa * 255);
  return o;
}
Px add(Px d, Px s, double cover) {
  float k = static_cast<float>(clamp01(s.a / 255.0) * std::max(0.0, cover));
  Px o = d;
  o.r = srgb(lin(d.r) + lin(s.r) * k);
  o.g = srgb(lin(d.g) + lin(s.g) * k);
  o.b = srgb(lin(d.b) + lin(s.b) * k);
  return o;
}
Px scale(Px p, double f) {
  float k = static_cast<float>(std::max(0.0, f));
  return Px{srgb(lin(p.r) * k), srgb(lin(p.g) * k), srgb(lin(p.b) * k), p.a};
}
Px hsv(double h, double s, double v) {
  h = std::fmod(std::fmod(h, 360.0) + 360.0, 360.0) / 60.0;
  int i = static_cast<int>(h);
  double f = h - i, p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f));
  double r = v, g = t, b = p;
  switch (i) {
    case 1: r = q; g = v; b = p; break;
    case 2: r = p; g = v; b = t; break;
    case 3: r = p; g = q; b = v; break;
    case 4: r = t; g = p; b = v; break;
    case 5: r = v; g = p; b = q; break;
    default: break;
  }
  return rgb(byte(r * 255), byte(g * 255), byte(b * 255));
}

const std::vector<Px>& palette_vt16() {
  static const std::vector<Px> p = [] {
    std::vector<Px> v;
    for (auto& c : VT16) v.push_back(from_color(c));
    return v;
  }();
  return p;
}
const std::vector<Px>& palette_xterm256() {
  static const std::vector<Px> p = [] {
    std::vector<Px> v = palette_vt16();
    static const int lv[6] = {0, 95, 135, 175, 215, 255};
    for (int r = 0; r < 6; ++r)
      for (int g = 0; g < 6; ++g)
        for (int b = 0; b < 6; ++b) v.push_back(rgb(lv[r], lv[g], lv[b]));
    for (int i = 0; i < 24; ++i) v.push_back(rgb(8 + 10 * i, 8 + 10 * i, 8 + 10 * i));
    return v;
  }();
  return p;
}
namespace {
// Weighted ("redmean") distance: closer to what the eye sees than plain RGB distance.
inline double dist2(Px a, Px b) {
  double rm = (a.r + b.r) / 2.0, dr = a.r - b.r, dg = a.g - b.g, db = a.b - b.b;
  return (2 + rm / 256.0) * dr * dr + 4 * dg * dg + (2 + (255 - rm) / 256.0) * db * db;
}
}  // namespace
int nearest(const std::vector<Px>& palette, Px p) {
  int best = 0;
  double bd = 1e18;
  for (size_t i = 0; i < palette.size(); ++i) {
    double d = dist2(palette[i], p);
    if (d < bd) { bd = d; best = static_cast<int>(i); }
  }
  return best;
}

// ---- easing ----------------------------------------------------------------------------------------------------
namespace ease {
double smoothstep(double t) { t = clamp01(t); return t * t * (3 - 2 * t); }
double cubic_in(double t) { t = clamp01(t); return t * t * t; }
double cubic_out(double t) { t = clamp01(t); double u = 1 - t; return 1 - u * u * u; }
double cubic_in_out(double t) { t = clamp01(t); return t < 0.5 ? 4 * t * t * t : 1 - std::pow(-2 * t + 2, 3) / 2; }
double back_out(double t) { t = clamp01(t); const double c1 = 1.70158, c3 = c1 + 1; double u = t - 1; return 1 + c3 * u * u * u + c1 * u * u; }
double bounce_out(double t) {
  t = clamp01(t);
  const double n1 = 7.5625, d1 = 2.75;
  if (t < 1 / d1) return n1 * t * t;
  if (t < 2 / d1) { t -= 1.5 / d1; return n1 * t * t + 0.75; }
  if (t < 2.5 / d1) { t -= 2.25 / d1; return n1 * t * t + 0.9375; }
  t -= 2.625 / d1;
  return n1 * t * t + 0.984375;
}
double elastic_out(double t) {
  t = clamp01(t);
  if (t <= 0 || t >= 1) return t;
  return std::pow(2, -10 * t) * std::sin((t * 10 - 0.75) * (2 * PI / 3)) + 1;
}
}  // namespace ease
double apply_ease(const std::string& n, double t) {
  if (n == "in") return davisual::ease_in(clamp01(t));
  if (n == "out") return davisual::ease_out(clamp01(t));
  if (n == "in_out") return davisual::ease_in_out(clamp01(t));
  if (n == "smooth") return ease::smoothstep(t);
  if (n == "cubic_in") return ease::cubic_in(t);
  if (n == "cubic_out") return ease::cubic_out(t);
  if (n == "cubic_in_out") return ease::cubic_in_out(t);
  if (n == "back") return ease::back_out(t);
  if (n == "bounce") return ease::bounce_out(t);
  if (n == "elastic") return ease::elastic_out(t);
  return clamp01(t);
}

// ---- surface ---------------------------------------------------------------------------------------------------
Surface::Surface(int width, int height, Px fill) : w(std::max(0, width)), h(std::max(0, height)), px(static_cast<size_t>(w) * h, fill) {}
Px Surface::get(int x, int y) const { return inside(x, y) ? px[static_cast<size_t>(y) * w + x] : Px{0, 0, 0, 0}; }
void Surface::set(int x, int y, Px p) { if (inside(x, y)) px[static_cast<size_t>(y) * w + x] = p; }
void Surface::blend(int x, int y, Px p, double cover) {
  if (!inside(x, y)) return;
  Px& d = px[static_cast<size_t>(y) * w + x];
  d = over(d, p, cover);
}
void Surface::clear(Px p) { std::fill(px.begin(), px.end(), p); }
void Surface::rect(int x, int y, int rw, int rh, Px p) {
  int x0 = std::max(0, x), y0 = std::max(0, y), x1 = std::min(w, x + rw), y1 = std::min(h, y + rh);
  for (int j = y0; j < y1; ++j)
    for (int i = x0; i < x1; ++i) {
      Px& d = px[static_cast<size_t>(j) * w + i];
      d = p.a == 255 ? p : over(d, p);
    }
}
void Surface::frame(int x, int y, int rw, int rh, Px p, int t) {
  rect(x, y, rw, t, p);
  rect(x, y + rh - t, rw, t, p);
  rect(x, y + t, t, rh - 2 * t, p);
  rect(x + rw - t, y + t, t, rh - 2 * t, p);
}
void Surface::hline(int x, int y, int length, Px p) { rect(x, y, length, 1, p); }
void Surface::vline(int x, int y, int length, Px p) { rect(x, y, 1, length, p); }

void Surface::line(double x0, double y0, double x1, double y1, Px p, double width) {
  double r = std::max(0.5, width) / 2;
  int ix0 = static_cast<int>(std::floor(std::min(x0, x1) - r - 1)), ix1 = static_cast<int>(std::ceil(std::max(x0, x1) + r + 1));
  int iy0 = static_cast<int>(std::floor(std::min(y0, y1) - r - 1)), iy1 = static_cast<int>(std::ceil(std::max(y0, y1) + r + 1));
  ix0 = std::max(ix0, 0); iy0 = std::max(iy0, 0); ix1 = std::min(ix1, w - 1); iy1 = std::min(iy1, h - 1);
  double dx = x1 - x0, dy = y1 - y0, len2 = dx * dx + dy * dy;
  for (int j = iy0; j <= iy1; ++j)
    for (int i = ix0; i <= ix1; ++i) {
      double qx = i + 0.5, qy = j + 0.5;
      double t = len2 > 0 ? clamp01(((qx - x0) * dx + (qy - y0) * dy) / len2) : 0;
      double ex = qx - (x0 + dx * t), ey = qy - (y0 + dy * t);
      double cov = clamp01(r + 0.5 - std::sqrt(ex * ex + ey * ey));
      if (cov > 0) blend(i, j, p, cov);
    }
}
void Surface::disc(double cx, double cy, double r, Px p) {
  int x0 = std::max(0, static_cast<int>(std::floor(cx - r - 1))), x1 = std::min(w - 1, static_cast<int>(std::ceil(cx + r + 1)));
  int y0 = std::max(0, static_cast<int>(std::floor(cy - r - 1))), y1 = std::min(h - 1, static_cast<int>(std::ceil(cy + r + 1)));
  for (int j = y0; j <= y1; ++j)
    for (int i = x0; i <= x1; ++i) {
      double d = std::hypot(i + 0.5 - cx, j + 0.5 - cy);
      double cov = clamp01(r + 0.5 - d);
      if (cov > 0) blend(i, j, p, cov);
    }
}
void Surface::ring(double cx, double cy, double r, double thickness, Px p) {
  double o = r + thickness / 2 + 1;
  int x0 = std::max(0, static_cast<int>(std::floor(cx - o))), x1 = std::min(w - 1, static_cast<int>(std::ceil(cx + o)));
  int y0 = std::max(0, static_cast<int>(std::floor(cy - o))), y1 = std::min(h - 1, static_cast<int>(std::ceil(cy + o)));
  for (int j = y0; j <= y1; ++j)
    for (int i = x0; i <= x1; ++i) {
      double d = std::hypot(i + 0.5 - cx, j + 0.5 - cy);
      double cov = clamp01(thickness / 2 + 0.5 - std::fabs(d - r));
      if (cov > 0) blend(i, j, p, cov);
    }
}
void Surface::polygon(const std::vector<std::pair<double, double>>& pts, Px p) {
  if (pts.size() < 3) return;
  double miny = 1e18, maxy = -1e18;
  for (auto& q : pts) { miny = std::min(miny, q.second); maxy = std::max(maxy, q.second); }
  int y0 = std::max(0, static_cast<int>(std::floor(miny))), y1 = std::min(h - 1, static_cast<int>(std::ceil(maxy)));
  std::vector<float> cov(static_cast<size_t>(w));
  std::vector<double> xs;
  for (int y = y0; y <= y1; ++y) {
    std::fill(cov.begin(), cov.end(), 0.0f);
    bool any = false;
    for (int k = 0; k < 4; ++k) {
      double sy = y + (k + 0.5) / 4;
      xs.clear();
      for (size_t i = 0; i < pts.size(); ++i) {
        auto a = pts[i], b = pts[(i + 1) % pts.size()];
        if (a.second == b.second) continue;
        if (a.second > b.second) std::swap(a, b);
        if (sy >= a.second && sy < b.second) xs.push_back(a.first + (b.first - a.first) * (sy - a.second) / (b.second - a.second));
      }
      std::sort(xs.begin(), xs.end());
      for (size_t i = 0; i + 1 < xs.size(); i += 2) {
        double xa = std::max(0.0, xs[i]), xb = std::min(static_cast<double>(w), xs[i + 1]);
        if (xb <= xa) continue;
        any = true;
        for (int x = static_cast<int>(xa); x < w && x < xb; ++x)
          cov[x] += static_cast<float>(0.25 * (std::min<double>(x + 1, xb) - std::max<double>(x, xa)));
      }
    }
    if (!any) continue;
    for (int x = 0; x < w; ++x)
      if (cov[x] > 0) blend(x, y, p, cov[x]);
  }
}
void Surface::polyline(const std::vector<std::pair<double, double>>& pts, Px p, double width, bool closed) {
  for (size_t i = 0; i + 1 < pts.size(); ++i) line(pts[i].first, pts[i].second, pts[i + 1].first, pts[i + 1].second, p, width);
  if (closed && pts.size() > 2) line(pts.back().first, pts.back().second, pts[0].first, pts[0].second, p, width);
}
void Surface::round_rect(double x, double y, double rw, double rh, double radius, Px p) {
  radius = std::min(radius, std::min(rw, rh) / 2);
  int x0 = std::max(0, static_cast<int>(std::floor(x))), x1 = std::min(w - 1, static_cast<int>(std::ceil(x + rw)));
  int y0 = std::max(0, static_cast<int>(std::floor(y))), y1 = std::min(h - 1, static_cast<int>(std::ceil(y + rh)));
  double hx = rw / 2, hy = rh / 2, cx = x + hx, cy = y + hy;
  for (int j = y0; j <= y1; ++j)
    for (int i = x0; i <= x1; ++i) {
      double qx = std::fabs(i + 0.5 - cx) - (hx - radius), qy = std::fabs(j + 0.5 - cy) - (hy - radius);
      double d = std::hypot(std::max(qx, 0.0), std::max(qy, 0.0)) + std::min(std::max(qx, qy), 0.0) - radius;
      double cov = clamp01(0.5 - d);
      if (cov > 0) blend(i, j, p, cov);
    }
}

namespace {
Px stop_at(const std::vector<Px>& stops, double t) {
  if (stops.empty()) return Px{0, 0, 0, 255};
  if (stops.size() == 1) return stops[0];
  t = clamp01(t) * (stops.size() - 1);
  size_t i = std::min(stops.size() - 2, static_cast<size_t>(t));
  return lerp(stops[i], stops[i + 1], t - i);
}
}  // namespace
void Surface::gradient_v(int x, int y, int rw, int rh, const std::vector<Px>& stops) {
  for (int j = 0; j < rh; ++j) {
    Px c = stop_at(stops, rh > 1 ? static_cast<double>(j) / (rh - 1) : 0);
    rect(x, y + j, rw, 1, c);
  }
}
void Surface::gradient_h(int x, int y, int rw, int rh, const std::vector<Px>& stops) {
  for (int i = 0; i < rw; ++i) {
    Px c = stop_at(stops, rw > 1 ? static_cast<double>(i) / (rw - 1) : 0);
    rect(x + i, y, 1, rh, c);
  }
}
void Surface::gradient_radial(double cx, double cy, double r, Px centre, Px edge) {
  int x0 = std::max(0, static_cast<int>(std::floor(cx - r))), x1 = std::min(w - 1, static_cast<int>(std::ceil(cx + r)));
  int y0 = std::max(0, static_cast<int>(std::floor(cy - r))), y1 = std::min(h - 1, static_cast<int>(std::ceil(cy + r)));
  for (int j = y0; j <= y1; ++j)
    for (int i = x0; i <= x1; ++i) {
      double d = std::hypot(i + 0.5 - cx, j + 0.5 - cy) / r;
      if (d > 1) continue;
      blend(i, j, lerp(centre, edge, d), 1.0);
    }
}

void Surface::blit_region(const Surface& src, int sx, int sy, int sw, int sh, int dx, int dy, double opacity, Flip flip) {
  bool fx = (static_cast<int>(flip) & 1) != 0, fy = (static_cast<int>(flip) & 2) != 0;
  for (int j = 0; j < sh; ++j) {
    int y = dy + j;
    if (y < 0 || y >= h) continue;
    int syy = sy + (fy ? sh - 1 - j : j);
    for (int i = 0; i < sw; ++i) {
      int x = dx + i;
      if (x < 0 || x >= w) continue;
      Px s = src.get(sx + (fx ? sw - 1 - i : i), syy);
      if (s.a == 0) continue;
      Px& d = px[static_cast<size_t>(y) * w + x];
      d = (s.a == 255 && opacity >= 1.0) ? s : over(d, s, opacity);
    }
  }
}
void Surface::blit(const Surface& src, int x, int y, double opacity, Flip flip) { blit_region(src, 0, 0, src.w, src.h, x, y, opacity, flip); }

namespace {
Px sample_bilinear(const Surface& s, double u, double v) {
  double fx = u - 0.5, fy = v - 0.5;
  int x0 = static_cast<int>(std::floor(fx)), y0 = static_cast<int>(std::floor(fy));
  double tx = fx - x0, ty = fy - y0;
  auto at = [&](int x, int y) { return s.get(std::max(0, std::min(s.w - 1, x)), std::max(0, std::min(s.h - 1, y))); };
  Px a = at(x0, y0), b = at(x0 + 1, y0), c = at(x0, y0 + 1), d = at(x0 + 1, y0 + 1);
  // Weight colour by alpha so a transparent neighbour does not darken an edge.
  double wa[4] = {(1 - tx) * (1 - ty), tx * (1 - ty), (1 - tx) * ty, tx * ty};
  Px px4[4] = {a, b, c, d};
  double asum = 0, r = 0, g = 0, bl = 0;
  for (int i = 0; i < 4; ++i) {
    double al = px4[i].a / 255.0 * wa[i];
    asum += al;
    r += lin(px4[i].r) * al; g += lin(px4[i].g) * al; bl += lin(px4[i].b) * al;
  }
  if (asum <= 0) return Px{0, 0, 0, 0};
  return Px{srgb(static_cast<float>(r / asum)), srgb(static_cast<float>(g / asum)), srgb(static_cast<float>(bl / asum)), byte(asum * 255)};
}
}  // namespace
void Surface::blit_scaled(const Surface& src, int dx, int dy, int dw, int dh, bool bilinear, double opacity) {
  if (dw <= 0 || dh <= 0 || src.w <= 0 || src.h <= 0) return;
  for (int j = 0; j < dh; ++j) {
    int y = dy + j;
    if (y < 0 || y >= h) continue;
    for (int i = 0; i < dw; ++i) {
      int x = dx + i;
      if (x < 0 || x >= w) continue;
      double u = (i + 0.5) * src.w / dw, v = (j + 0.5) * src.h / dh;
      Px s = bilinear ? sample_bilinear(src, u, v) : src.get(std::min(src.w - 1, static_cast<int>(u)), std::min(src.h - 1, static_cast<int>(v)));
      if (s.a == 0) continue;
      Px& d = px[static_cast<size_t>(y) * w + x];
      d = (s.a == 255 && opacity >= 1.0) ? s : over(d, s, opacity);
    }
  }
}
Surface Surface::scaled(int nw, int nh, bool bilinear) const {
  Surface o(nw, nh, Px{0, 0, 0, 0});
  o.blit_scaled(*this, 0, 0, nw, nh, bilinear);
  return o;
}
Surface Surface::reduced(int nw, int nh) const {
  Surface o(nw, nh, Px{0, 0, 0, 0});
  if (nw <= 0 || nh <= 0 || w <= 0 || h <= 0) return o;
  for (int y = 0; y < nh; ++y) {
    int y0 = static_cast<int>(static_cast<long long>(y) * h / nh), y1 = std::max(y0 + 1, static_cast<int>(static_cast<long long>(y + 1) * h / nh));
    for (int x = 0; x < nw; ++x) {
      int x0 = static_cast<int>(static_cast<long long>(x) * w / nw), x1 = std::max(x0 + 1, static_cast<int>(static_cast<long long>(x + 1) * w / nw));
      double r = 0, g = 0, b = 0, a = 0;
      int n = 0;
      for (int yy = y0; yy < y1 && yy < h; ++yy)
        for (int xx = x0; xx < x1 && xx < w; ++xx) {
          const Px& p = px[static_cast<size_t>(yy) * w + xx];
          double al = p.a / 255.0;
          r += lin(p.r) * al; g += lin(p.g) * al; b += lin(p.b) * al; a += al;
          ++n;
        }
      if (n == 0 || a <= 0) continue;
      o.px[static_cast<size_t>(y) * nw + x] = Px{srgb(static_cast<float>(r / a)), srgb(static_cast<float>(g / a)), srgb(static_cast<float>(b / a)), byte(a / n * 255)};
    }
  }
  return o;
}
Surface Surface::crop(int x, int y, int cw, int ch) const {
  Surface o(cw, ch, Px{0, 0, 0, 0});
  for (int j = 0; j < ch; ++j)
    for (int i = 0; i < cw; ++i) o.set(i, j, get(x + i, y + j));
  return o;
}
void Surface::fade_to(Px c, double t) {
  for (auto& p : px) { uint8_t a = p.a; p = lerp(p, c, t); p.a = a; }
}
void Surface::brightness(double f) { for (auto& p : px) p = scale(p, f); }
void Surface::multiply_alpha(double f) { for (auto& p : px) p.a = byte(p.a * f); }

Surface Surface::from_rows(const std::vector<std::string>& rows, const std::map<char, Px>& colours) {
  int rw = 0;
  for (auto& r : rows) rw = std::max(rw, static_cast<int>(r.size()));
  Surface s(rw, static_cast<int>(rows.size()), Px{0, 0, 0, 0});
  for (size_t j = 0; j < rows.size(); ++j)
    for (size_t i = 0; i < rows[j].size(); ++i) {
      auto it = colours.find(rows[j][i]);
      if (it != colours.end()) s.set(static_cast<int>(i), static_cast<int>(j), it->second);
    }
  return s;
}

void TileMap::draw(Surface& dst, int x, int y) const {
  for (int r = 0; r < rows; ++r)
    for (int c = 0; c < cols; ++c) {
      int t = at(c, r);
      if (t >= 0 && t < static_cast<int>(set.size())) dst.blit(set[t], x + c * tile_w, y + r * tile_h);
    }
}

// ---- quantisation ----------------------------------------------------------------------------------------------
namespace {
double bayer(int n, int x, int y) {  // threshold in (-0.5, 0.5); n is 4 or 8 (the matrix side)
  int bits = n == 4 ? 2 : 3, a = x ^ y, v = 0;
  for (int i = 0; i < bits; ++i) v |= (((a >> i) & 1) << (2 * bits - 1 - 2 * i)) | (((y >> i) & 1) << (2 * bits - 2 - 2 * i));
  return (v + 0.5) / (n * n) - 0.5;
}
}  // namespace
Surface quantize(const Surface& src, const std::vector<Px>& palette, Dither dither) {
  Surface out = src;
  if (palette.empty()) return out;
  double spread = 255.0 / std::cbrt(static_cast<double>(palette.size())) * 0.9;
  if (dither == Dither::Bayer4 || dither == Dither::Bayer8 || dither == Dither::None) {
    for (int y = 0; y < src.h; ++y)
      for (int x = 0; x < src.w; ++x) {
        Px p = src.px[static_cast<size_t>(y) * src.w + x];
        if (dither != Dither::None) {
          double t = bayer(dither == Dither::Bayer4 ? 4 : 8, x, y) * spread;
          p = rgb(byte(p.r + t), byte(p.g + t), byte(p.b + t), p.a);
        }
        Px q = palette[nearest(palette, p)];
        q.a = src.px[static_cast<size_t>(y) * src.w + x].a;
        out.px[static_cast<size_t>(y) * src.w + x] = q;
      }
    return out;
  }
  // Floyd-Steinberg, serpentine, in sRGB.
  std::vector<float> err(static_cast<size_t>(src.w + 2) * 2 * 3, 0.0f);
  auto E = [&](int row, int x, int c) -> float& { return err[(static_cast<size_t>(row & 1) * (src.w + 2) + x + 1) * 3 + c]; };
  for (int y = 0; y < src.h; ++y) {
    bool ltr = (y & 1) == 0;
    for (int k = 0; k < src.w; ++k) {
      int x = ltr ? k : src.w - 1 - k, dir = ltr ? 1 : -1;
      Px p = src.px[static_cast<size_t>(y) * src.w + x];
      float v[3] = {p.r + E(y, x, 0), p.g + E(y, x, 1), p.b + E(y, x, 2)};
      Px want = rgb(byte(v[0]), byte(v[1]), byte(v[2]));
      Px q = palette[nearest(palette, want)];
      float e[3] = {v[0] - q.r, v[1] - q.g, v[2] - q.b};
      for (int c = 0; c < 3; ++c) {
        E(y, x + dir, c) += e[c] * 7 / 16;
        E(y + 1, x - dir, c) += e[c] * 3 / 16;
        E(y + 1, x, c) += e[c] * 5 / 16;
        E(y + 1, x + dir, c) += e[c] * 1 / 16;
      }
      q.a = p.a;
      out.px[static_cast<size_t>(y) * src.w + x] = q;
    }
    for (int x = -1; x <= src.w; ++x)
      for (int c = 0; c < 3; ++c) E(y, x, c) = 0;  // this row's buffer is reused two rows later
  }
  return out;
}

// ---- transitions -----------------------------------------------------------------------------------------------
namespace {
const std::vector<std::pair<std::string, Transition>>& kinds() {
  static const std::vector<std::pair<std::string, Transition>> k = {
      {"fade", Transition::Fade}, {"wipe_left", Transition::WipeLeft}, {"wipe_right", Transition::WipeRight}, {"wipe_up", Transition::WipeUp},
      {"wipe_down", Transition::WipeDown}, {"dissolve", Transition::Dissolve}, {"slide_left", Transition::SlideLeft},
      {"slide_right", Transition::SlideRight}, {"iris", Transition::Iris}, {"blinds", Transition::Blinds}, {"zoom", Transition::Zoom}};
  return k;
}
inline uint32_t mix32(uint32_t x) {
  x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
  return x;
}
}  // namespace
bool transition_kind(const std::string& name, Transition* out) {
  for (auto& k : kinds())
    if (k.first == name) { if (out) *out = k.second; return true; }
  return false;
}
const std::vector<std::string>& transition_names() {
  static const std::vector<std::string> n = [] {
    std::vector<std::string> v;
    for (auto& k : kinds()) v.push_back(k.first);
    return v;
  }();
  return n;
}
Surface transition(const Surface& a, const Surface& b, Transition kind, double t, uint32_t seed) {
  t = clamp01(t);
  if (a.w != b.w || a.h != b.h) return t < 0.5 ? a : b;
  if (t <= 0) return a;
  if (t >= 1) return b;
  Surface o(a.w, a.h);
  const int W = a.w, H = a.h;
  auto mixat = [&](int x, int y, double m) {
    Px pa = a.px[static_cast<size_t>(y) * W + x], pb = b.px[static_cast<size_t>(y) * W + x];
    o.px[static_cast<size_t>(y) * W + x] = m <= 0 ? pa : (m >= 1 ? pb : lerp(pa, pb, m));
  };
  const double F = 0.18;  // feather of a wipe, as a fraction of the travel
  for (int y = 0; y < H; ++y)
    for (int x = 0; x < W; ++x) {
      double m = 0;
      switch (kind) {
        case Transition::Fade: m = ease::smoothstep(t); break;
        case Transition::WipeLeft: m = clamp01((t * (1 + F) - (W > 1 ? static_cast<double>(W - 1 - x) / (W - 1) : 0)) / F); break;
        case Transition::WipeRight: m = clamp01((t * (1 + F) - (W > 1 ? static_cast<double>(x) / (W - 1) : 0)) / F); break;
        case Transition::WipeUp: m = clamp01((t * (1 + F) - (H > 1 ? static_cast<double>(H - 1 - y) / (H - 1) : 0)) / F); break;
        case Transition::WipeDown: m = clamp01((t * (1 + F) - (H > 1 ? static_cast<double>(y) / (H - 1) : 0)) / F); break;
        case Transition::Dissolve: {
          double thr = (mix32(static_cast<uint32_t>(x) * 73856093u ^ static_cast<uint32_t>(y) * 19349663u ^ seed) >> 8) / 16777216.0;
          m = clamp01((t * 1.12 - thr) / 0.12);
          break;
        }
        case Transition::Iris: {
          double diag = std::hypot(W / 2.0, H / 2.0), R = t * (diag + 8), d = std::hypot(x + 0.5 - W / 2.0, y + 0.5 - H / 2.0);
          m = clamp01((R - d) / 8.0);
          break;
        }
        case Transition::Blinds: {
          int slat = std::max(4, H / 12);
          double v = static_cast<double>(y % slat) / slat;
          m = clamp01((t * 1.1 - v * 0.9) * 6);
          break;
        }
        default: break;
      }
      if (kind == Transition::SlideLeft || kind == Transition::SlideRight || kind == Transition::Zoom) continue;
      mixat(x, y, m);
    }
  if (kind == Transition::SlideLeft || kind == Transition::SlideRight) {
    int off = static_cast<int>(std::lround(ease::cubic_in_out(t) * W));
    for (int y = 0; y < H; ++y)
      for (int x = 0; x < W; ++x) {
        int sx = kind == Transition::SlideLeft ? x + off : x - off;
        const Surface& from = (sx >= 0 && sx < W) ? a : b;
        int fx = sx < 0 ? sx + W : (sx >= W ? sx - W : sx);
        o.px[static_cast<size_t>(y) * W + x] = from.px[static_cast<size_t>(y) * W + fx];
      }
  } else if (kind == Transition::Zoom) {
    double k = 1 + 1.6 * ease::cubic_in(t), m = ease::smoothstep(clamp01((t - 0.15) / 0.85));
    for (int y = 0; y < H; ++y)
      for (int x = 0; x < W; ++x) {
        double u = W / 2.0 + (x + 0.5 - W / 2.0) / k, v = H / 2.0 + (y + 0.5 - H / 2.0) / k;
        Px pa = sample_bilinear(a, u, v);
        pa.a = 255;
        o.px[static_cast<size_t>(y) * W + x] = lerp(pa, b.px[static_cast<size_t>(y) * W + x], m);
      }
  }
  return o;
}

// ---- sparks ----------------------------------------------------------------------------------------------------
void Sparks::emit(double x, double y, int count, double speed, double life, Px colour, double spread, double direction) {
  std::uniform_real_distribution<double> u(0.0, 1.0);
  for (int i = 0; i < count; ++i) {
    double ang = (direction + (u(rng_) - 0.5) * spread) * PI / 180.0, sp = speed * (0.35 + 0.65 * u(rng_));
    double lf = life * (0.6 + 0.4 * u(rng_));
    list_.push_back({x, y, std::cos(ang) * sp, std::sin(ang) * sp, lf, lf, colour});
  }
}
void Sparks::step(double dt) {
  for (auto& s : list_) {
    s.vy += gravity_ * dt;
    s.x += s.vx * dt;
    s.y += s.vy * dt;
    s.life -= dt;
  }
  list_.erase(std::remove_if(list_.begin(), list_.end(), [](const Spark& s) { return s.life <= 0; }), list_.end());
}
void Sparks::draw(Surface& surf, double glow) const {
  for (auto& s : list_) {
    double f = clamp01(s.life / s.max);
    // Hot to cool: the colour reddens and dims as the spark ages.
    Px c = lerp(Px{255, 60, 20, 255}, s.colour, std::sqrt(f));
    double rad = std::max(1.2, glow * (0.8 + f));
    int x0 = static_cast<int>(std::floor(s.x - rad - 1)), x1 = static_cast<int>(std::ceil(s.x + rad + 1));
    int y0 = static_cast<int>(std::floor(s.y - rad - 1)), y1 = static_cast<int>(std::ceil(s.y + rad + 1));
    for (int j = y0; j <= y1; ++j)
      for (int i = x0; i <= x1; ++i) {
        if (!surf.inside(i, j)) continue;
        double d = std::hypot(i + 0.5 - s.x, j + 0.5 - s.y) / rad;
        if (d >= 1) continue;
        double k = (1 - d) * (1 - d) * f;
        surf.px[static_cast<size_t>(j) * surf.w + i] = add(surf.px[static_cast<size_t>(j) * surf.w + i], c, k);
      }
  }
}

// ---- PNG -------------------------------------------------------------------------------------------------------
namespace {
uint32_t crc32(const uint8_t* d, size_t n, uint32_t c = 0) {
  static uint32_t table[256];
  static bool init = false;
  if (!init) {
    for (uint32_t i = 0; i < 256; ++i) {
      uint32_t v = i;
      for (int k = 0; k < 8; ++k) v = (v & 1) ? 0xEDB88320u ^ (v >> 1) : v >> 1;
      table[i] = v;
    }
    init = true;
  }
  c = ~c;
  for (size_t i = 0; i < n; ++i) c = table[(c ^ d[i]) & 0xFF] ^ (c >> 8);
  return ~c;
}
void put32(std::vector<uint8_t>& v, uint32_t x) { for (int s = 24; s >= 0; s -= 8) v.push_back(static_cast<uint8_t>(x >> s)); }
void chunk(std::vector<uint8_t>& out, const char* type, const std::vector<uint8_t>& data) {
  put32(out, static_cast<uint32_t>(data.size()));
  std::vector<uint8_t> body(type, type + 4);
  body.insert(body.end(), data.begin(), data.end());
  out.insert(out.end(), body.begin(), body.end());
  put32(out, crc32(body.data(), body.size()));
}
}  // namespace
std::vector<uint8_t> encode_png(const Surface& s) {
  std::vector<uint8_t> raw;
  raw.reserve(static_cast<size_t>(s.h) * (s.w * 4 + 1));
  for (int y = 0; y < s.h; ++y) {
    raw.push_back(0);
    for (int x = 0; x < s.w; ++x) {
      const Px& p = s.px[static_cast<size_t>(y) * s.w + x];
      raw.push_back(p.r); raw.push_back(p.g); raw.push_back(p.b); raw.push_back(p.a);
    }
  }
  std::vector<uint8_t> z = {0x78, 0x01};
  size_t pos = 0;
  while (pos < raw.size() || raw.empty()) {
    size_t n = std::min<size_t>(65535, raw.size() - pos);
    bool last = pos + n >= raw.size();
    z.push_back(last ? 1 : 0);
    z.push_back(static_cast<uint8_t>(n)); z.push_back(static_cast<uint8_t>(n >> 8));
    z.push_back(static_cast<uint8_t>(~n)); z.push_back(static_cast<uint8_t>((~n) >> 8));
    z.insert(z.end(), raw.begin() + pos, raw.begin() + pos + n);
    pos += n;
    if (last) break;
  }
  uint32_t a = 1, b = 0;
  for (uint8_t v : raw) { a = (a + v) % 65521; b = (b + a) % 65521; }
  put32(z, (b << 16) | a);
  std::vector<uint8_t> out = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
  std::vector<uint8_t> ihdr;
  put32(ihdr, static_cast<uint32_t>(s.w)); put32(ihdr, static_cast<uint32_t>(s.h));
  ihdr.push_back(8); ihdr.push_back(6); ihdr.push_back(0); ihdr.push_back(0); ihdr.push_back(0);
  chunk(out, "IHDR", ihdr);
  chunk(out, "IDAT", z);
  chunk(out, "IEND", {});
  return out;
}
bool write_png(const Surface& s, const std::string& path) {
  auto d = encode_png(s);
  std::ofstream f(path, std::ios::binary);
  f.write(reinterpret_cast<const char*>(d.data()), static_cast<std::streamsize>(d.size()));
  return static_cast<bool>(f);
}
uint64_t hash(const Surface& s) {
  uint64_t h = 1469598103934665603ULL;
  auto mix = [&](uint8_t v) { h ^= v; h *= 1099511628211ULL; };
  mix(static_cast<uint8_t>(s.w)); mix(static_cast<uint8_t>(s.w >> 8)); mix(static_cast<uint8_t>(s.h)); mix(static_cast<uint8_t>(s.h >> 8));
  for (auto& p : s.px) { mix(p.r); mix(p.g); mix(p.b); mix(p.a); }
  return h;
}

}  // namespace davisual::gfx
