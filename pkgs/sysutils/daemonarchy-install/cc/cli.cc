#include "cli.h"

#include <cstdio>
#include <algorithm>
#include <fstream>
#include <sstream>

#include "plan.h"

namespace dinst {
namespace {
Json load_json(const std::string &path) {
  std::ifstream f(path, std::ios::binary);
  if (!f) throw std::runtime_error("cannot read " + path);
  std::stringstream ss;
  ss << f.rdbuf();
  return Json::parse(ss.str());
}
std::string sget(const Json &d, const char *k, const std::string &def = "") {
  const Json *v = d.find(k);
  return v && v->is(Json::String) ? v->s : def;
}
int64_t iget(const Json &d, const char *k) {
  const Json &v = d.at(k);
  if (!v.is(Json::Int)) throw std::runtime_error(std::string(k) + ": must be an integer");
  return v.i;
}
}  // namespace

Disk disk_from_json(const Json &d) {
  Disk x;
  x.name = d.at("name").s;
  x.size = iget(d, "size");
  x.model = sget(d, "model");
  const Json *r = d.find("removable"), *m = d.find("is_install_medium");
  x.removable = r && r->is(Json::Bool) && r->b;
  x.is_install_medium = m && m->is(Json::Bool) && m->b;
  if (const Json *ps = d.find("partitions"))
    for (auto &p : ps->a) x.partitions.push_back({p.at("name").s, iget(p, "size"), sget(p, "kind"), sget(p, "mountpoint")});
  return x;
}

SetInfo set_info_from_json(const Json &d) {
  SetInfo s;
  s.digest = d.at("digest").s;
  s.name = d.at("name").s;
  s.version = d.at("version").s;
  s.paths = iget(d, "paths");
  s.nar_bytes = iget(d, "nar_bytes");
  s.arch = d.at("arch").s;
  s.abi = sget(d, "abi");
  s.signature = sget(d, "signature", "unverified");
  return s;
}

int plan_main(const std::vector<std::string> &args, FILE *out, FILE *err) {
  std::string config, disks, catalog, setinfo, arch;
  int64_t ram_mib = -1;
  bool json = false;
  for (size_t i = 0; i < args.size(); i++) {
    const std::string &a = args[i];
    auto val = [&]() -> std::string {
      if (i + 1 >= args.size()) throw std::runtime_error(a + " needs a value");
      return args[++i];
    };
    if (a == "--config") config = val();
    else if (a == "--disks") disks = val();
    else if (a == "--catalog") catalog = val();
    else if (a == "--set-info") setinfo = val();
    else if (a == "--arch") arch = val();
    else if (a == "--ram-mib") ram_mib = std::stoll(val());
    else if (a == "--json") json = true;
    else { fprintf(err, "plan: unknown argument %s\n", a.c_str()); return 64; }
  }
  if (config.empty() || disks.empty() || catalog.empty() || setinfo.empty() || arch.empty() || ram_mib < 0) {
    fputs("plan: --config, --disks, --catalog, --set-info, --arch and --ram-mib are required\n", err);
    return 64;
  }
  try {
    if (arch != "amd64" && arch != "aarch64") throw PlanError("unsupported architecture '" + arch + "'; 1.7 supports amd64 and aarch64");
    InstallConfig cfg = load_config(config);
    Json dj = load_json(disks);
    const Disk *found = nullptr;
    std::vector<Disk> all;
    for (auto &d : dj.at("disks").a) all.push_back(disk_from_json(d));
    for (auto &d : all) if (d.name == cfg.disk) found = &d;
    if (!found) {
      std::vector<std::string> names;
      for (auto &d : all) names.push_back(d.name);
      std::sort(names.begin(), names.end());
      std::string l;
      for (size_t i = 0; i < names.size(); i++) l += (i ? ", " : "") + names[i];
      throw PlanError("no disk " + cfg.disk + "; found: " + (l.empty() ? "none" : l));
    }
    std::vector<Profile> profiles = parse_catalog(load_json(catalog));
    Plan p = build_plan(cfg, *found, profiles, set_info_from_json(load_json(setinfo)), arch, ram_mib << 20);
    std::string text = json ? plan_json(p) : plan_text(p);
    fwrite(text.data(), 1, text.size(), out);
    return 0;
  } catch (const std::exception &e) {
    fprintf(err, "install refused: %s\n", e.what());
    return 2;
  }
}

}  // namespace dinst
