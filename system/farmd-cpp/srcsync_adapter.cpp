// SPDX-License-Identifier: BSD-2-Clause
// ADAPTER to scripts/fleet/srcsync.py: see srcsync_adapter.hpp. Everything that names srcsync.py or python3 in the farm drivers is in this file.
#include "srcsync_adapter.hpp"

#include <unistd.h>

#include <cstdlib>
#include <fstream>
#include <sstream>

namespace farmd {
namespace drv {
namespace {

// The dispatcher half of srcsync.py has no command line for "publish and give me the manifest" or "this manifest with URLs for that worker",
// so the adapter drives its functions with this small program (the request is JSON on stdin, the answer JSON on stdout).
const char* kShim =
    "import sys, json, importlib.util\n"
    "req = json.load(sys.stdin)\n"
    "spec = importlib.util.spec_from_file_location('srcsync', req['srcsync'])\n"
    "ss = importlib.util.module_from_spec(spec)\n"
    "spec.loader.exec_module(ss)\n"
    "store = ss.S3Store(req['endpoint'], req['bucket'], req['access_key'], req['secret_key'])\n"
    "if req['mode'] == 'publish':\n"
    "    print(json.dumps(ss.publish(req['repo'], req['commit'], store)))\n"
    "else:\n"
    "    print(json.dumps(ss.with_urls(req['manifest'], store, req['peers'], endpoint=req['store_endpoint'] or None)))\n";

std::string expand_home(const std::string& p) {
  if (p.rfind("~/", 0) != 0) return p;
  const char* h = getenv("HOME");
  return std::string(h ? h : "") + p.substr(1);
}

}  // namespace

bool prepare_shards(Env& env, FarmConfig& c, const std::string& commit) {
  if (c.srcsync.is_bool() && !c.srcsync.as_bool()) return false;
  const Json& conf = c.srcsync;
  std::string ak = expand_home(conf.get("access_key_file").str("~/.config/farmd/farm-src-access-key"));
  std::string sk = expand_home(conf.get("secret_key_file").str("~/.config/farmd/farm-src-secret-key"));
  if (access(ak.c_str(), F_OK) != 0 || access(sk.c_str(), F_OK) != 0) return false;
  Json req = Json::object();
  req["mode"] = "publish";
  req["srcsync"] = env.repo + "/scripts/fleet/srcsync.py";
  req["endpoint"] = conf.get("endpoint").str("http://10.11.100.4:9100");
  req["bucket"] = conf.get("bucket").str("farm-src");
  req["access_key"] = ak; req["secret_key"] = sk;
  req["repo"] = env.repo; req["commit"] = commit;
  double t0 = env.now();
  std::string in = req.dump();
  ExecResult r = env.local({"python3", "-c", kShim}, &in);
  Json manifest;
  std::string perr;
  if (r.rc != 0 || !Json::parse(r.out, &manifest, &perr)) {
    std::string why = r.rc != 0 ? r.err : perr;
    if (why.size() > 200) why = why.substr(why.size() - 200);
    env.log("shard publish failed (" + why + "); using diffs and archives");
    return false;
  }
  char msg[160];
  snprintf(msg, sizeof msg, "published %zu shards of %s in %.0f s", manifest.get("shards").arr().size(), commit.substr(0, 12).c_str(), env.now() - t0);
  env.log(msg);
  c.shards = true;
  c.manifest = manifest;
  c.srcsync_conf = req;
  c.srcsync_peers.clear();
  if (conf.has("peers")) for (const auto& p : conf.get("peers").arr()) c.srcsync_peers.push_back(p.str());
  else for (const auto& w : c.workers) if (!w.peer_url.empty()) c.srcsync_peers.push_back(w.peer_url);
  c.srcsync_mesh.clear();
  for (const auto& m : conf.get("mesh").arr()) c.srcsync_mesh.push_back(m.str());
  return true;
}

void adapter_prepare_worker(Env& env, const FarmConfig& c, const Worker& w, const std::string& base_dir) {
  std::ifstream f(env.repo + "/scripts/fleet/srcsync.py", std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  std::string code = ss.str();
  ExecResult r = env.rsh(w, "mkdir -p $HOME/bz && cat > $HOME/bz/srcsync.py.new && mv $HOME/bz/srcsync.py.new $HOME/bz/srcsync.py", &code);
  if (r.rc != 0) throw std::runtime_error("copying srcsync.py: " + r.err.substr(r.err.size() > 200 ? r.err.size() - 200 : 0));
  // make room first: a tree is several gigabytes and a worker's disk is finite (keep the two newest, one of which is the base)
  env.rsh(w, "python3 $HOME/bz/srcsync.py gc --farm-dir " + base_dir + " --cache $HOME/bz/shards --keep 2");
  (void)c;
}

std::string adapter_fetch(Env& env, const FarmConfig& c, const Worker& w, const std::string& tree, const std::string& base_dir, const std::string& base) {
  Json req = c.srcsync_conf;
  req["mode"] = "urls";
  req["manifest"] = c.manifest;
  Json peers = Json::array();
  for (const auto& u : c.srcsync_peers) if (u != w.peer_url) peers.push(u);
  req["peers"] = peers;
  req["store_endpoint"] = w.store_endpoint;
  std::string in = req.dump();
  ExecResult m = env.local({"python3", "-c", kShim}, &in);
  if (m.rc != 0) throw std::runtime_error(m.err.substr(m.err.size() > 300 ? m.err.size() - 300 : 0));
  // farmds that know which mesh members hold which shards: the worker's own (worker "mesh"), then any listed for the farm ("srcsync_mesh")
  std::vector<std::string> mesh;
  if (!w.mesh.empty()) mesh.push_back(w.mesh);
  for (const auto& u : c.srcsync_mesh) if (!u.empty()) mesh.push_back(u);
  std::string script = "python3 $HOME/bz/srcsync.py fetch --dest " + tree + " --cache $HOME/bz/shards";
  if (!base.empty()) script += " --base " + base_dir + "/" + base.substr(0, 12);
  for (const auto& u : mesh) script += " --mesh " + sh_quote(u);
  ExecResult r = env.rsh(w, script, &m.out);
  if (r.rc != 0) throw std::runtime_error(r.err.substr(r.err.size() > 300 ? r.err.size() - 300 : 0));
  std::string last;
  { std::istringstream ls(r.out); std::string line; while (std::getline(ls, line)) if (!line.empty()) last = line; }
  Json st;
  std::string e;
  std::string desc;
  if (Json::parse(last, &st, &e) && st.is_object()) {
    for (const auto& kv : st.obj()) {
      if (!desc.empty()) desc += ", ";
      desc += kv.first + " " + (kv.second.is_string() ? kv.second.str() : kv.second.dump());
    }
  }
  return "shards (" + desc + ")";
}

}  // namespace drv
}  // namespace farmd
