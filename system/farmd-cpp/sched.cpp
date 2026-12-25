// SPDX-License-Identifier: BSD-2-Clause
#include "sched.hpp"

#include <algorithm>
#include <deque>
#include <sstream>

namespace farmd {
namespace drv {
namespace sched {

// cquery names a node "//a:b (abc123)": the configuration after the label is not part of it (a label has no space).
static std::string cut_config(std::string s) {
  size_t sp = s.find(" (");
  if (sp != std::string::npos && !s.empty() && s.back() == ')') s.resize(sp);
  return s;
}

void parse_graph(const std::string& dot, RawGraph* g) {
  std::istringstream is(dot);
  std::string line;
  while (std::getline(is, line)) {
    size_t a = line.find('"');
    if (a == std::string::npos) continue;
    size_t b = line.find('"', a + 1);
    if (b == std::string::npos) continue;
    size_t arrow = line.find("->", b);
    if (arrow == std::string::npos) continue;
    size_t c = line.find('"', arrow);
    if (c == std::string::npos) continue;
    size_t d = line.find('"', c + 1);
    if (d == std::string::npos) continue;
    (*g)[cut_config(line.substr(a + 1, b - a - 1))].insert(cut_config(line.substr(c + 1, d - c - 1)));
  }
}

std::set<std::string> parse_labels(const std::string& text) {
  std::set<std::string> out;
  std::istringstream is(text);
  std::string l;
  while (std::getline(is, l)) {
    size_t a = l.find_first_not_of(" \t\r"), b = l.find_last_not_of(" \t\r");
    if (a == std::string::npos) continue;
    l = l.substr(a, b - a + 1);
    if (l.rfind("//", 0) == 0) out.insert(cut_config(l));
  }
  return out;
}

std::map<std::string, std::set<std::string>> restrict_graph(const RawGraph& g, const std::set<std::string>& nodes) {
  std::map<std::string, std::set<std::string>> out;
  for (const auto& n : nodes) {
    std::set<std::string>& mine = out[n];
    std::set<std::string> seen{n};
    std::vector<std::string> stack;
    auto push_deps = [&](const std::string& x) {
      auto it = g.find(x);
      if (it != g.end()) for (const auto& d : it->second) stack.push_back(d);
    };
    push_deps(n);
    while (!stack.empty()) {
      std::string d = stack.back();
      stack.pop_back();
      if (!seen.insert(d).second) continue;
      if (nodes.count(d)) mine.insert(d);   // a scheduled node: the edge ends here (its own dependencies are its edges)
      else push_deps(d);                    // not scheduled: look through it
    }
  }
  return out;
}

Scheduler::Scheduler(const std::map<std::string, std::set<std::string>>& deps, const std::set<std::string>& blocking) {
  for (const auto& kv : deps) {
    index_[kv.first] = static_cast<int>(nodes_.size());
    Node n;
    n.label = kv.first;
    n.advisory = !blocking.count(kv.first);
    nodes_.push_back(n);
  }
  for (const auto& kv : deps) {
    int i = index_[kv.first];
    for (const auto& d : kv.second) {
      auto it = index_.find(d);
      if (it == index_.end() || it->second == i) continue;
      nodes_[i].deps.push_back(it->second);
      nodes_[it->second].rdeps.push_back(i);
    }
    nodes_[i].missing = static_cast<int>(nodes_[i].deps.size());
  }
  // topological order from the leaves; whatever is left is on or behind a cycle
  std::vector<int> missing(nodes_.size()), order;
  std::deque<int> q;
  for (size_t i = 0; i < nodes_.size(); i++) { missing[i] = nodes_[i].missing; if (missing[i] == 0) q.push_back(static_cast<int>(i)); }
  while (!q.empty()) {
    int i = q.front(); q.pop_front();
    order.push_back(i);
    for (int r : nodes_[i].rdeps) if (--missing[r] == 0) q.push_back(r);
  }
  if (order.size() != nodes_.size()) {
    int start = -1;
    for (size_t i = 0; i < nodes_.size(); i++) if (missing[i] > 0) { start = static_cast<int>(i); break; }
    std::vector<int> path;
    std::map<int, size_t> at;
    int cur = start;
    while (!at.count(cur)) {   // follow a dependency that is itself unresolved until a node repeats
      at[cur] = path.size();
      path.push_back(cur);
      int next = -1;
      for (int d : nodes_[cur].deps) if (missing[d] > 0) { next = d; break; }
      if (next < 0) break;
      cur = next;
    }
    std::string s;
    for (size_t k = at.count(cur) ? at[cur] : 0; k < path.size(); k++) s += nodes_[path[k]].label + " -> ";
    cycle_ = s + nodes_[cur].label;
    return;
  }
  for (int i : order) for (int d : nodes_[i].deps) nodes_[i].level = std::max(nodes_[i].level, nodes_[d].level + 1);   // leaves first
  for (auto it = order.rbegin(); it != order.rend(); ++it)   // dependents first: the longest path up to a root
    for (int r : nodes_[*it].rdeps) nodes_[*it].height = std::max(nodes_[*it].height, nodes_[r].height + 1);
  for (size_t i = 0; i < nodes_.size(); i++) if (nodes_[i].missing == 0) make_ready(static_cast<int>(i));
}

void Scheduler::make_ready(int i) {
  nodes_[i].state = State::Ready;
  ready_[nodes_[i].advisory ? 1 : 0].insert(key(i));
}

std::vector<std::vector<std::string>> Scheduler::take(size_t want_chunks, size_t max_size, size_t max_bytes) {
  std::vector<std::vector<std::string>> out;
  for (size_t c = 0; c < want_chunks; c++) {
    int cls = !ready_[0].empty() ? 0 : !ready_[1].empty() ? 1 : -1;
    if (cls < 0) break;
    auto& rs = ready_[cls];
    size_t left_chunks = want_chunks - c;
    size_t target = std::max<size_t>(1, std::min(max_size, (rs.size() + left_chunks - 1) / left_chunks));
    std::vector<int> picked;
    std::set<int> parents, in;
    size_t bytes = 0;
    auto add = [&](int i) {
      if (in.count(i) || picked.size() >= target || (!picked.empty() && bytes + nodes_[i].label.size() + 1 > max_bytes)) return false;
      picked.push_back(i); in.insert(i); bytes += nodes_[i].label.size() + 1;
      parents.insert(nodes_[i].rdeps.begin(), nodes_[i].rdeps.end());
      return true;
    };
    add(rs.begin()->idx);
    size_t scanned = 0;
    for (auto it = rs.begin(); it != rs.end() && picked.size() < target && scanned < 5000; ++it, ++scanned) {   // siblings: a dependent in common
      if (in.count(it->idx)) continue;
      for (int r : nodes_[it->idx].rdeps) if (parents.count(r)) { add(it->idx); break; }
    }
    for (auto it = rs.begin(); it != rs.end() && picked.size() < target; ++it) add(it->idx);   // then by rank
    std::vector<std::string> labels;
    for (int i : picked) {
      rs.erase(key(i));
      nodes_[i].state = State::Running;
      running_++;
      labels.push_back(nodes_[i].label);
    }
    out.push_back(labels);
  }
  return out;
}

bool Scheduler::take_one(const std::string& label) {
  auto it = index_.find(label);
  if (it == index_.end() || nodes_[it->second].state != State::Ready) return false;
  int i = it->second;
  ready_[nodes_[i].advisory ? 1 : 0].erase(key(i));
  nodes_[i].state = State::Running;
  running_++;
  return true;
}

bool Scheduler::advisory(const std::string& label) const {
  auto it = index_.find(label);
  return it != index_.end() && nodes_[it->second].advisory;
}

void Scheduler::built(const std::vector<std::string>& labels) {
  for (const auto& l : labels) {
    auto it = index_.find(l);
    if (it == index_.end() || nodes_[it->second].state != State::Running) continue;
    int i = it->second;
    nodes_[i].state = State::Built;
    running_--;
    for (int r : nodes_[i].rdeps) if (nodes_[r].state == State::Pending && --nodes_[r].missing == 0) make_ready(r);
  }
}

size_t Scheduler::seed_built(const std::vector<std::string>& labels) {
  size_t n = 0;
  for (const auto& l : labels) {
    auto it = index_.find(l);
    if (it == index_.end()) continue;
    int i = it->second;
    State st = nodes_[i].state;
    if (st != State::Ready && st != State::Pending) continue;
    if (st == State::Ready) ready_[nodes_[i].advisory ? 1 : 0].erase(key(i));
    nodes_[i].state = State::Built;
    n++;
    for (int r : nodes_[i].rdeps) if (nodes_[r].state == State::Pending && --nodes_[r].missing == 0) make_ready(r);
  }
  return n;
}

void Scheduler::failed(const std::string& label) {
  auto it = index_.find(label);
  if (it == index_.end() || nodes_[it->second].state != State::Running) return;
  int root = it->second;
  nodes_[root].state = State::Failed;
  running_--;
  std::vector<int> stack(nodes_[root].rdeps.begin(), nodes_[root].rdeps.end());
  while (!stack.empty()) {
    int i = stack.back();
    stack.pop_back();
    Node& n = nodes_[i];
    if (n.state == State::Blocked || n.state == State::Failed || n.state == State::Built) continue;
    if (n.state == State::Ready) ready_[n.advisory ? 1 : 0].erase(key(i));
    n.state = State::Blocked;
    n.blocker = root;
    for (int r : n.rdeps) stack.push_back(r);
  }
}

void Scheduler::requeue(const std::vector<std::string>& labels) {
  for (const auto& l : labels) {
    auto it = index_.find(l);
    if (it == index_.end() || nodes_[it->second].state != State::Running) continue;
    running_--;
    make_ready(it->second);
  }
}

void Scheduler::block_all(const std::string& reason) {
  (void)reason;
  for (size_t i = 0; i < nodes_.size(); i++) {
    Node& n = nodes_[i];
    if (n.state == State::Pending || n.state == State::Ready) {
      if (n.state == State::Ready) ready_[n.advisory ? 1 : 0].erase(key(static_cast<int>(i)));
      n.state = State::Blocked;
      n.blocker = -1;
    }
  }
}

State Scheduler::state(const std::string& label) const {
  auto it = index_.find(label);
  return it == index_.end() ? State::Built : nodes_[it->second].state;   // not scheduled: taken as built
}

Stats Scheduler::stats() const {
  Stats s;
  s.total = nodes_.size();
  for (const auto& n : nodes_) {
    switch (n.state) {
      case State::Pending: s.pending++; break;
      case State::Ready: s.ready++; break;
      case State::Running: s.running++; break;
      case State::Built: s.built++; break;
      case State::Failed: s.failed++; break;
      case State::Blocked: s.blocked++; break;
    }
  }
  return s;
}

std::string Scheduler::blocked_by(const std::string& label) const {
  auto it = index_.find(label);
  if (it == index_.end() || nodes_[it->second].state != State::Blocked || nodes_[it->second].blocker < 0) return "";
  return nodes_[nodes_[it->second].blocker].label;
}

size_t Scheduler::blocked_count(const std::string& root) const {
  auto it = index_.find(root);
  if (it == index_.end()) return 0;
  size_t n = 0;
  for (const auto& x : nodes_) if (x.state == State::Blocked && x.blocker == it->second) n++;
  return n;
}

std::vector<std::string> Scheduler::blocked_samples(const std::string& root, size_t n) const {
  std::vector<std::string> out;
  auto it = index_.find(root);
  if (it == index_.end()) return out;
  // the nearest dependents first: the ones a reader recognises
  std::vector<int> frontier(nodes_[it->second].rdeps.begin(), nodes_[it->second].rdeps.end());
  std::set<int> seen(frontier.begin(), frontier.end());
  for (size_t k = 0; k < frontier.size() && out.size() < n; k++) {
    const Node& x = nodes_[frontier[k]];
    if (x.state == State::Blocked && x.blocker == it->second) out.push_back(x.label);
    for (int r : x.rdeps) if (seen.insert(r).second) frontier.push_back(r);
  }
  return out;
}

std::vector<std::string> Scheduler::labels() const {
  std::vector<std::string> out;
  for (const auto& n : nodes_) out.push_back(n.label);
  return out;
}

size_t Scheduler::level(const std::string& label) const {
  auto it = index_.find(label);
  return it == index_.end() ? 0 : static_cast<size_t>(nodes_[it->second].level);
}

size_t Scheduler::height(const std::string& label) const {
  auto it = index_.find(label);
  return it == index_.end() ? 0 : static_cast<size_t>(nodes_[it->second].height);
}

}  // namespace sched
}  // namespace drv
}  // namespace farmd
