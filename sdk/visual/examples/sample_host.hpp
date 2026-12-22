// SPDX-License-Identifier: BSD-2-Clause
// A small program that is not the installer, built only on the visual SDK: a gradient title, a meter you nudge with
// the arrow keys, fireworks on Space, q to quit. Plain terminals get a few lines. It shows the SDK stands on its own.
#pragma once
#include <algorithm>

#include "system/visual/davisual.hpp"

namespace sample {
using namespace davisual;

class Hello : public Scene {
 public:
  Hello() { title = "Daemonarchy visual SDK"; }
  void start(Context& ctx) override {
    age_ = 0.0; level_ = 0.5;
    fireworks_ = std::make_unique<Fireworks>(ctx.width(), std::max(1, ctx.height() / 2));
    rise_ = std::make_unique<Tween>(0.0, 1.0, 0.6, "ease_out");
  }
  void update(double dt, Context& ctx, const std::vector<std::string>& actions) override {
    age_ += dt;
    rise_->advance(dt);
    for (auto& a : actions) {
      if (a == "right") level_ = std::min(1.0, level_ + 0.05);
      else if (a == "left") level_ = std::max(0.0, level_ - 0.05);
      else if (a == "fire") { fireworks_->burst(); ctx.audio->cue("win"); }
    }
    if (!ctx.reduced()) fireworks_->step(dt, false);
  }
  void draw(Canvas& canvas, Context& ctx) override {
    int row = static_cast<int>(canvas.height / 2 * rise_->value());
    gradient_text(canvas, std::max(0, (canvas.width - static_cast<int>(title.size())) / 2), row, title, LOGO, ctx.reduced() ? 0.0 : age_ * 0.2);
    canvas.bar(std::max(0, canvas.width / 2 - 20), row + 2, 40, level_, ctx.glyphs, Style(GREEN), Style(DIM));
    canvas.put(std::max(0, (canvas.width - 40) / 2), canvas.height - 1, "left/right: meter   space: fireworks   q: quit", Style(GRAY));
    if (!ctx.reduced())
      for (auto& c : fireworks_->cells(ctx.glyphs.unicode)) canvas.put(c.x, c.y, c.ch, Style(c.color));
  }
  std::vector<std::string> plain_lines(Context&) override { return {title, "Run this in a color terminal to see the animation."}; }

 private:
  double age_ = 0.0, level_ = 0.5;
  std::unique_ptr<Fireworks> fireworks_;
  std::unique_ptr<Tween> rise_;
};
}  // namespace sample
