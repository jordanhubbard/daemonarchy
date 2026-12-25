// SPDX-License-Identifier: BSD-2-Clause
// Rolling means of the host utilization signals.  Time-weighted (each sample holds until the next), so an irregular tick does not skew them.
#pragma once
#include <algorithm>
#include <deque>
#include <string>
#include <vector>

#include "task.hpp"

namespace farmd {

class UtilWindow {
 public:
  explicit UtilWindow(double keep_seconds = 300) : keep_(keep_seconds) {}
  void set_keep(double s) { keep_ = std::max(1.0, s); }
  void add(double t, const Util& u, double load) {
    if (!s_.empty() && t < s_.back().t) t = s_.back().t;
    s_.push_back({t, u.cpu, u.mem, u.disk, u.io, load});
    while (s_.size() > 2 && s_[1].t <= t - keep_) s_.pop_front();   // keep one sample at or before the cutoff: it holds into the window
  }
  bool empty() const { return s_.empty(); }
  // Mean over the last `window` seconds ending at `now` (over what has been seen when the history is shorter).
  UtilMean mean(double now, double window, const std::vector<std::string>& metrics) const {
    UtilMean m;
    if (s_.empty()) return m;
    double from = std::max(now - window, s_.front().t), span = 0;
    double acc[5] = {0, 0, 0, 0, 0};
    for (size_t i = 0; i < s_.size(); ++i) {
      double a = std::max(s_[i].t, from), b = i + 1 < s_.size() ? std::min(s_[i + 1].t, now) : now;
      if (b <= a) continue;
      double w = b - a;
      span += w;
      acc[0] += w * s_[i].cpu; acc[1] += w * s_[i].mem; acc[2] += w * s_[i].disk; acc[3] += w * s_[i].io; acc[4] += w * s_[i].load;
    }
    if (span <= 0) {   // one sample, or no time elapsed: that sample is the mean
      const Sample& l = s_.back();
      m.cpu = l.cpu; m.mem = l.mem; m.disk = l.disk; m.io = l.io; m.load = l.load;
    } else {
      m.cpu = acc[0] / span; m.mem = acc[1] / span; m.disk = acc[2] / span; m.io = acc[3] / span; m.load = acc[4] / span;
    }
    for (const auto& k : metrics) m.max = std::max(m.max, k == "cpu" ? m.cpu : k == "mem" ? m.mem : k == "io" ? m.io : m.disk);
    return m;
  }

 private:
  struct Sample { double t, cpu, mem, disk, io, load; };
  std::deque<Sample> s_;
  double keep_;
};

}  // namespace farmd
