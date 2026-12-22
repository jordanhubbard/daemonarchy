// SPDX-License-Identifier: BSD-2-Clause
// Clocks, easing, tweens, timelines and effects. Time is injected, so animation is testable and repeatable.
#include <chrono>
#include <cmath>
#include <thread>

#include "davisual.hpp"

namespace davisual {

double MonotonicClock::now() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
void MonotonicClock::sleep(double seconds) {
  if (seconds > 0) std::this_thread::sleep_for(std::chrono::duration<double>(seconds));
}

double linear(double t) { return t; }
double ease_in(double t) { return t * t; }
double ease_out(double t) { return 1 - (1 - t) * (1 - t); }
double ease_in_out(double t) { return t < 0.5 ? 2 * t * t : 1 - std::pow(-2 * t + 2, 2) / 2; }

Tween::Tween(double s, double e, double d, const std::string& ease) : start_(s), end_(e), duration_(std::max(1e-9, d)) {
  ease_ = ease == "ease_in" ? ease_in : ease == "ease_out" ? ease_out : ease == "ease_in_out" ? ease_in_out : linear;
}
Tween::Tween(double s, double e, double d, std::function<double(double)> ease)
    : start_(s), end_(e), duration_(std::max(1e-9, d)), ease_(std::move(ease)) {}
double Tween::advance(double dt) {
  age_ = std::min(duration_, age_ + dt);
  return value();
}
double Tween::value() const { return start_ + (end_ - start_) * ease_(age_ / duration_); }

Timeline& Timeline::at(double when, std::function<void()> fn) {
  events_.push_back(std::make_shared<Event>(Event{when, std::move(fn), 0.0, false}));
  return *this;
}
Timeline& Timeline::every(double period, std::function<void()> fn, double start) {
  events_.push_back(std::make_shared<Event>(Event{start + period, std::move(fn), period, true}));
  return *this;
}
double Timeline::advance(double dt) {
  age_ += dt;
  auto snapshot = events_;
  for (auto& ev : snapshot) {
    auto present = [&] { for (auto& e : events_) if (e == ev) return true; return false; };
    auto remove = [&] { for (auto it = events_.begin(); it != events_.end(); ++it) if (*it == ev) { events_.erase(it); break; } };
    while (present() && ev->when <= age_) {
      try { ev->fn(); } catch (...) { remove(); break; }  // a flourish never fails its host
      if (!ev->repeat) remove();
      else ev->when += ev->period;
    }
  }
  return age_;
}

// ---- effects ----
Particles::Particles(int w, int h, unsigned seed, double gravity)
    : width_(std::max(1, w)), height_(std::max(1, h)), random_(seed), gravity_(gravity) {}
double Particles::uniform(double a, double b) { return a + (b - a) * std::uniform_real_distribution<double>(0.0, 1.0)(random_); }
void Particles::emit(double x, double y, int count, std::pair<double, double> speed, std::pair<double, double> life,
                     std::optional<Color> color, double flatten) {
  for (int i = 0; i < count; ++i) {
    double angle = 2 * M_PI * i / count + uniform(-0.1, 0.1);
    double v = uniform(speed.first, speed.second);
    double l = uniform(life.first, life.second);
    Color c = color ? *color : SPARKS[static_cast<size_t>(uniform(0, SPARKS.size())) % SPARKS.size()];
    particles.push_back({x, y, std::cos(angle) * v, std::sin(angle) * v * flatten, l, c});
  }
}
void Particles::step(double dt) {
  std::vector<Particle> alive;
  for (auto p : particles) {
    p.x += p.vx * dt;
    p.y += p.vy * dt;
    p.vy += gravity_ * dt;
    p.life -= dt;
    if (p.life > 0 && 0 <= p.x && p.x < width_ && 0 <= p.y && p.y < height_) alive.push_back(p);
  }
  particles = std::move(alive);
}
std::vector<ParticleCell> Particles::cells(bool unicode) const {
  static const char* U[] = {"☼", "*", "+", "·"};
  static const char* A[] = {"@", "*", "+", "."};
  std::vector<ParticleCell> out;
  for (auto& p : particles) {
    int stage = p.life > 1.2 ? 0 : p.life > 0.8 ? 1 : p.life > 0.4 ? 2 : 3;
    out.push_back({static_cast<int>(p.x), static_cast<int>(p.y), unicode ? U[stage] : A[stage], stage < 3 ? p.color : DIM});
  }
  return out;
}
void Fireworks::burst() { emit(uniform(0.15, 0.85) * width_, uniform(0.15, 0.6) * height_, 18); }
void Fireworks::step(double dt, bool spawning) {
  age_ += dt;
  if (spawning && age_ >= next_burst_) {
    burst();
    next_burst_ = age_ + uniform(0.35, 0.7);
  }
  Particles::step(dt);
}
std::string typed(const std::string& text, double age, double per_char, double limit) {
  std::u32string t = utf32(text);
  double step = std::min(per_char, limit / std::max<size_t>(1, t.size()));
  if (step <= 0) return text;
  size_t n = static_cast<size_t>(age / step) + 1;
  return utf8(t.substr(0, std::min(n, t.size())));
}
void gradient_text(Canvas& canvas, int x, int y, const std::string& text, const std::vector<Color>& stops, double shift, bool bold) {
  std::u32string t = utf32(text);
  for (size_t i = 0; i < t.size(); ++i) {
    double v = static_cast<double>(i) / std::max<size_t>(1, t.size() - 1) + shift;
    v -= std::floor(v);
    canvas.put(x + static_cast<int>(i), y, std::u32string(1, t[i]), Style(gradient(stops, v), std::nullopt, bold));
  }
}
double pulse(double age, double period) { return 0.5 - 0.5 * std::cos(2 * M_PI * age / period); }

}  // namespace davisual
