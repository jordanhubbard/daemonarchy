// SPDX-License-Identifier: BSD-2-Clause
#include "release_dag.hpp"

#include <algorithm>
#include <deque>
#include <iterator>

namespace farmd {
namespace drv {
namespace release {

DagReport analyze_dag(const DepMap& deps, const std::vector<std::string>& roots_in, const std::set<std::string>& unresolved) {
  DagReport r;
  std::set<std::string> uniq(roots_in.begin(), roots_in.end());   // sorted: the order of the input never matters
  for (const auto& l : uniq) {
    if (unresolved.count(l) || !deps.count(l)) r.unresolved.push_back(l);
    else r.roots.insert(l);
  }
  // Breadth first from the roots, neighbours in sorted order: the shortest chain, ties broken by label.
  std::deque<std::string> q;
  for (const auto& l : r.roots) { r.via[l] = ""; r.nodes.insert(l); q.push_back(l); }
  while (!q.empty()) {
    std::string n = q.front();
    q.pop_front();
    auto it = deps.find(n);
    if (it == deps.end()) continue;
    for (const auto& d : it->second) {
      if (!deps.count(d) || r.nodes.count(d)) continue;
      r.nodes.insert(d);
      r.via[d] = n;
      q.push_back(d);
    }
  }
  // Tarjan, iterative, over the closure: components come out dependencies first, which is the order the levels need.
  std::map<std::string, int> index, low, comp;
  std::vector<std::string> stack;
  std::set<std::string> on;
  int counter = 0, ncomp = 0;
  std::vector<std::vector<std::string>> comps;
  for (const auto& start : r.nodes) {
    if (index.count(start)) continue;
    struct Frame { std::string n; std::vector<std::string> next; size_t i; };
    std::vector<Frame> work;
    auto push = [&](const std::string& n) {
      index[n] = low[n] = counter++;
      stack.push_back(n);
      on.insert(n);
      Frame f{n, {}, 0};
      for (const auto& d : deps.at(n)) if (r.nodes.count(d)) f.next.push_back(d);
      work.push_back(f);
    };
    push(start);
    while (!work.empty()) {
      Frame& f = work.back();
      if (f.i < f.next.size()) {
        const std::string d = f.next[f.i++];
        if (!index.count(d)) push(d);
        else if (on.count(d)) low[f.n] = std::min(low[f.n], index[d]);
        continue;
      }
      std::string n = f.n;
      if (low[n] == index[n]) {
        std::vector<std::string> c;
        for (;;) {
          std::string x = stack.back();
          stack.pop_back();
          on.erase(x);
          comp[x] = ncomp;
          c.push_back(x);
          if (x == n) break;
        }
        std::sort(c.begin(), c.end());
        comps.push_back(c);
        ncomp++;
      }
      work.pop_back();
      if (!work.empty()) low[work.back().n] = std::min(low[work.back().n], low[n]);
    }
  }
  std::vector<size_t> clevel(comps.size(), 0);
  for (size_t c = 0; c < comps.size(); c++) {   // dependencies have lower component numbers
    size_t lv = 0;
    for (const auto& n : comps[c])
      for (const auto& d : deps.at(n)) if (r.nodes.count(d) && comp[d] != static_cast<int>(c)) lv = std::max(lv, clevel[comp[d]] + 1);
    clevel[c] = lv;
    bool self = comps[c].size() == 1 && deps.at(comps[c][0]).count(comps[c][0]);
    if (comps[c].size() > 1 || self) r.cycles.push_back(comps[c]);
    for (const auto& n : comps[c]) r.level[n] = lv;
  }
  std::sort(r.cycles.begin(), r.cycles.end());
  for (const auto& kv : r.level) {
    if (r.levels.size() <= kv.second) r.levels.resize(kv.second + 1);
    r.levels[kv.second].push_back(kv.first);   // kv is sorted by label: every level is
  }
  return r;
}

std::vector<std::vector<std::string>> break_cycles(DepMap* deps) {
  std::vector<std::string> all;
  for (const auto& kv : *deps) all.push_back(kv.first);
  DagReport r = analyze_dag(*deps, all, {});
  std::map<std::string, size_t> comp_of;
  for (size_t c = 0; c < r.cycles.size(); c++) for (const auto& n : r.cycles[c]) comp_of[n] = c;
  for (auto& kv : *deps) {
    auto self = comp_of.find(kv.first);
    std::set<size_t> enter;   // the components this node depends on from outside
    for (auto it = kv.second.begin(); it != kv.second.end();) {
      auto d = comp_of.find(*it);
      if (self != comp_of.end() && d != comp_of.end() && self->second == d->second) it = kv.second.erase(it);   // inside the component
      else { if (d != comp_of.end()) enter.insert(d->second); ++it; }
    }
    for (size_t c : enter) kv.second.insert(r.cycles[c].begin(), r.cycles[c].end());   // outside: it waits for the whole component
  }
  return r.cycles;
}

std::vector<std::string> inclusion_path(const DagReport& r, const std::string& label) {
  std::vector<std::string> p;
  if (!r.nodes.count(label)) return p;
  for (std::string n = label;;) {
    p.push_back(n);
    auto it = r.via.find(n);
    if (it == r.via.end() || it->second.empty()) break;
    n = it->second;
  }
  std::reverse(p.begin(), p.end());
  return p;
}

std::set<std::string> blocked_by_failure(const DepMap& deps, const DagReport& r, const std::string& label) {
  std::map<std::string, std::vector<std::string>> rdeps;
  for (const auto& n : r.nodes) for (const auto& d : deps.at(n)) if (r.nodes.count(d)) rdeps[d].push_back(n);
  std::set<std::string> out;
  std::vector<std::string> st = {label};
  while (!st.empty()) {
    std::string n = st.back();
    st.pop_back();
    for (const auto& u : rdeps[n]) if (out.insert(u).second) st.push_back(u);
  }
  out.erase(label);
  return out;
}

}  // namespace release
}  // namespace drv
}  // namespace farmd
