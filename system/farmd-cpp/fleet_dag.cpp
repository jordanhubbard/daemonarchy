// SPDX-License-Identifier: BSD-2-Clause
#include "fleet_dag.hpp"

#include <algorithm>
#include <sstream>

namespace farmd::dag {

std::vector<std::string> path_of(const std::string& label) {
  std::vector<std::string> out;
  std::string s = label.rfind("//", 0) == 0 ? label.substr(2) : label, name;
  const size_t colon = s.find(':');
  if (colon != std::string::npos) { name = s.substr(colon); s.resize(colon); }
  std::istringstream is(s);
  for (std::string p; std::getline(is, p, '/');) if (!p.empty()) out.push_back(p);
  if (!name.empty()) out.push_back(name);
  return out;
}

namespace {

std::string id_of(const std::vector<std::string>& parts, size_t depth) {
  std::string id = "//";
  for (size_t i = 0; i < depth && i < parts.size(); i++) {
    if (parts[i][0] != ':' && i) id += "/";
    id += parts[i];
  }
  return id;
}
bool under(const std::string& label, const std::string& focus) {
  if (focus.empty() || focus == "//") return true;
  if (label.size() <= focus.size() || label.compare(0, focus.size(), focus) != 0) return label == focus;
  const char c = label[focus.size()];
  return c == '/' || c == ':';
}

struct Box { std::vector<const std::string*> members; size_t depth = 0; };

}  // namespace

Json aggregate(const Graph& g, const std::string& focus_in, size_t max_nodes) {
  const std::string focus = focus_in == "//" ? "" : focus_in;
  if (max_nodes < 2) max_nodes = 2;
  std::map<std::string, std::vector<std::string>> paths;
  std::vector<const std::string*> inside;
  for (const auto& kv : g.deps)
    if (under(kv.first, focus)) { inside.push_back(&kv.first); paths[kv.first] = path_of(kv.first); }
  const size_t base = focus.empty() ? 0 : path_of(focus).size();

  // Boxes start one level below the focus; the largest folder that still fits is opened until none does. A folder with a single child is always opened.
  std::map<std::string, Box> boxes;
  auto place = [&](std::map<std::string, Box>* into, const std::string* label, size_t depth) {
    const auto& p = paths[*label];
    const size_t d = std::min(depth, p.size());
    Box& b = (*into)[d >= p.size() ? *label : id_of(p, d)];
    b.depth = d;
    b.members.push_back(label);
  };
  for (const auto* l : inside) place(&boxes, l, base + 1);
  std::set<std::string> shut;   // folders that do not fit
  for (;;) {
    std::string pick;
    size_t biggest = 0;
    for (const auto& kv : boxes) {
      if (kv.second.members.size() == 1 && kv.first == *kv.second.members[0]) continue;   // a leaf
      if (shut.count(kv.first)) continue;
      if (kv.second.members.size() > biggest) { biggest = kv.second.members.size(); pick = kv.first; }
    }
    if (pick.empty()) break;
    std::map<std::string, Box> kids;
    for (const auto* l : boxes[pick].members) place(&kids, l, boxes[pick].depth + 1);
    if (kids.size() > 1 && boxes.size() - 1 + kids.size() > max_nodes) { shut.insert(pick); continue; }
    boxes.erase(pick);
    for (auto& k : kids) boxes[k.first] = std::move(k.second);
  }
  // Even one level can be more than fits (a directory of hundreds of targets): keep the largest and gather the rest.
  std::string rest_id;
  if (boxes.size() > max_nodes) {
    std::vector<std::pair<size_t, std::string>> by_size;
    for (const auto& kv : boxes) by_size.push_back({kv.second.members.size(), kv.first});
    std::stable_sort(by_size.begin(), by_size.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    rest_id = (focus.empty() ? std::string("//") : focus) + " (others)";
    Box rest;
    for (size_t i = max_nodes - 1; i < by_size.size(); i++) {
      for (const auto* l : boxes[by_size[i].second].members) rest.members.push_back(l);
      boxes.erase(by_size[i].second);
    }
    boxes[rest_id] = std::move(rest);
  }

  std::map<std::string, std::string> box_of;
  for (const auto& kv : boxes) for (const auto* l : kv.second.members) box_of[*l] = kv.first;
  std::map<std::string, Box> outside;
  std::map<std::pair<std::string, std::string>, long long> edges;
  std::set<std::string> seen_outside;
  for (const auto* l : inside) {
    const std::string from = box_of[*l];
    for (const auto& d : g.deps.at(*l)) {
      if (!g.deps.count(d)) continue;
      auto it = box_of.find(d);
      std::string to;
      if (it != box_of.end()) to = it->second;
      else {
        const auto p = path_of(d);
        to = p.size() <= 2 ? d : id_of(p, 2);
        if (boxes.count(to)) to = "outside " + to;
        if (seen_outside.insert(d).second) { paths[d] = p; Box& b = outside[to]; b.members.push_back(&g.deps.find(d)->first); }
      }
      if (to != from) edges[{from, to}]++;
    }
  }
  while (outside.size() > max_nodes / 3 + 1) {   // dependencies outside the focus must not crowd out what is in it
    auto small = outside.begin();
    for (auto it = outside.begin(); it != outside.end(); ++it)
      if (it->first != "other dependencies" && (small->first == "other dependencies" || it->second.members.size() < small->second.members.size())) small = it;
    const std::string id = small->first;
    Box& other = outside["other dependencies"];
    for (const auto* l : small->second.members) other.members.push_back(l);
    outside.erase(id);
    std::map<std::pair<std::string, std::string>, long long> moved;
    for (const auto& e : edges) moved[{e.first.first, e.first.second == id ? "other dependencies" : e.first.second}] += e.second;
    edges.swap(moved);
  }

  std::map<std::string, long long> totals;
  auto node_json = [&](const std::string& id, const Box& b, bool external) {
    const bool leaf = b.members.size() == 1 && id == *b.members[0];
    std::map<std::string, long long> st;
    long long sel = 0;
    for (const auto* l : b.members) {
      auto s = g.state.find(*l);
      if (s != g.state.end() && !s->second.empty()) st[s->second]++;
      if (g.selected.count(*l)) sel++;
    }
    Json states = Json::object();
    for (const auto& kv : st) { states[kv.first] = kv.second; if (!external) totals[kv.first] += kv.second; }
    std::string name = id;
    const std::string pre = focus.empty() ? "//" : focus;
    if (name.size() > pre.size() && name.compare(0, pre.size(), pre) == 0) name = name.substr(pre.size() + (name[pre.size()] == '/' ? 1 : 0));
    return Json(Json::Obj{{"id", Json(id)}, {"name", Json(name)}, {"leaf", Json(leaf)}, {"folder", Json(!leaf && id.rfind("//", 0) == 0 && id != rest_id)},
                          {"count", Json(static_cast<long long>(b.members.size()))}, {"selected", Json(sel)}, {"external", Json(external)}, {"states", states}});
  };
  Json nodes = Json::array(), es = Json::array();
  for (const auto& kv : boxes) nodes.push(node_json(kv.first, kv.second, false));
  for (const auto& kv : outside) nodes.push(node_json(kv.first, kv.second, true));
  for (const auto& e : edges) es.push(Json(Json::Obj{{"from", Json(e.first.first)}, {"to", Json(e.first.second)}, {"count", Json(e.second)}}));
  Json states = Json::object();
  for (const auto& kv : totals) states[kv.first] = kv.second;
  return Json(Json::Obj{{"focus", Json(focus)}, {"total", Json(static_cast<long long>(inside.size()))}, {"states", states}, {"nodes", nodes}, {"edges", es}});
}

std::map<std::string, std::set<std::string>> parse_graph_tsv(const std::string& text) {
  std::map<std::string, std::set<std::string>> out;
  std::istringstream is(text);
  for (std::string line; std::getline(is, line);) {
    if (line.rfind("//", 0) != 0) continue;
    std::istringstream f(line);
    std::string label, d;
    std::getline(f, label, '\t');
    auto& deps = out[label];
    while (std::getline(f, d, '\t')) if (!d.empty()) deps.insert(d);
  }
  return out;
}

namespace {
// The last event of each label of an ABI. A resumed run tries again what an earlier one failed or blocked, so those are forgotten where it starts.
std::map<std::string, std::string> ledger_states(const std::string& ledger, const std::string& abi) {
  std::map<std::string, std::string> out;
  std::istringstream is(ledger);
  for (std::string line; std::getline(is, line);) {
    if (line.find("\"ev\":\"run_start\"") != std::string::npos) {
      for (auto it = out.begin(); it != out.end();) it = it->second == "built" ? std::next(it) : out.erase(it);
      continue;
    }
    if (line.find("\"ev\":\"node_") == std::string::npos) continue;
    Json j;
    if (!Json::parse(line, &j, nullptr) || j.get("abi").str() != abi) continue;
    const std::string ev = j.get("ev").str(), label = j.get("label").str();
    if (ev == "node_built") out[label] = "built";
    else if (ev == "node_failed") out[label] = "failed";
    else if (ev == "node_blocked") out[label] = "blocked";
  }
  return out;
}
}  // namespace

std::set<std::string> built_in(const std::string& ledger, const std::string& abi) {
  std::set<std::string> out;
  for (const auto& kv : ledger_states(ledger, abi)) if (kv.second == "built") out.insert(kv.first);
  return out;
}

std::set<std::string> labels_in(const std::string& ledger, const std::string& abi) {
  std::set<std::string> out;
  for (const auto& kv : ledger_states(ledger, abi)) out.insert(kv.first);
  return out;
}

Graph remaining(const std::map<std::string, std::set<std::string>>& deps, const std::string& ledger, const std::string& abi, const std::set<std::string>& running,
                bool with_built, size_t* built) {
  const auto led = ledger_states(ledger, abi);
  auto state_in_ledger = [&](const std::string& l) { auto it = led.find(l); return it == led.end() ? std::string() : it->second; };
  Graph g;
  size_t n = 0;
  for (const auto& kv : deps) {
    std::string s = state_in_ledger(kv.first);
    if (s == "built") {
      n++;
      if (!with_built) continue;
    } else if (running.count(kv.first)) {
      s = "running";
    } else if (s.empty()) {
      s = "ready";
      for (const auto& d : kv.second) if (deps.count(d) && state_in_ledger(d) != "built") s = "waiting";
    }
    g.deps[kv.first] = kv.second;
    g.state[kv.first] = s;
  }
  if (built) *built = n;
  return g;
}

}  // namespace farmd::dag
