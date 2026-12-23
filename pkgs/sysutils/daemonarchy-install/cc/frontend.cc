#include "frontend.h"

#include <algorithm>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>

namespace dinst {

SetInfo make_set_info(const std::string &digest, const Json &sm, const std::map<std::string, Json> &pms, const std::string &arch, const std::string &signature) {
  const Json *kind = sm.find("kind");
  if (!kind || !kind->is(Json::String) || kind->s != "set") throw CatalogError("not a set manifest");
  std::set<std::string> abis;
  int64_t total = 0;
  for (auto &d : sm.at("paths").a) {
    auto it = pms.find(d.s);
    if (it == pms.end()) throw CatalogError("path manifest " + d.s + " missing");
    const Json *abi = it->second.find("abi");
    abis.insert(abi && abi->is(Json::String) ? abi->s : "");
    total += it->second.at("narSize").i;
  }
  if (abis.size() > 1) {
    std::string l;
    for (auto &a : abis) l += (l.empty() ? "" : ", ") + a;
    throw CatalogError("the set mixes ABIs: " + l);
  }
  if (signature != "verified" && signature != "unsigned-dev" && signature != "unverified") throw CatalogError("bad signature status '" + signature + "'");
  const Json *ref = sm.find("manifest");
  std::string mdig = ref && ref->is(Json::Object) && ref->find("digest") && ref->at("digest").is(Json::String) ? ref->at("digest").s : "";
  if (!mdig.empty() && !std::regex_match(mdig, std::regex("[0-9a-f]{64}"))) throw CatalogError("the set names a bad manifest digest");
  SetInfo s;
  if (const Json *lic = sm.find("license"); lic && lic->is(Json::Object))
    if (const Json *w = lic->find("withheld"); w && w->is(Json::Array))
      for (auto &e : w->a) {
        const Json *n = e.is(Json::Object) ? e.find("name") : nullptr;
        if (n && n->is(Json::String) && std::regex_match(n->s, std::regex("[A-Za-z0-9][A-Za-z0-9._+-]{0,199}"))) s.withheld.push_back(n->s);
      }
  s.digest = digest;
  s.name = sm.at("name").s;
  s.version = sm.at("version").s;
  s.paths = (int64_t)sm.at("paths").a.size();
  s.nar_bytes = total;
  s.arch = arch;
  s.abi = abis.empty() ? "" : *abis.begin();
  s.signature = signature;
  s.manifest = mdig;
  return s;
}

std::vector<Profile> load_catalog(const std::vector<std::string> &sources, const std::string &path) {
  if (!path.empty()) {
    std::ifstream f(path, std::ios::binary);
    if (!f) throw ConfigError("cannot read " + path);
    std::stringstream ss;
    ss << f.rdbuf();
    return parse_catalog(Json::parse(ss.str()));
  }
  return fetch_catalog(sources);
}

static SetInfo summarise(const std::string &digest, const InstallConfig &config, const std::string &arch) {
  dnix::Sources src(expand_sources(config.sources));
  Json sm = src.manifest("sets", digest);
  std::map<std::string, Json> pms;
  for (auto &d : sm.at("paths").a) pms[d.s] = src.manifest("paths", d.s);
  std::string status = dnix::set_signature_status(sm, digest, dnix::Keys::parse(config.trusted_keys), config.allow_unsigned_dev);
  return make_set_info(digest, sm, pms, arch, status);
}

SetInfo set_info_for(const Profile &profile, const InstallConfig &config, const std::string &arch) {
  try {
    return summarise(profile.set_digest, config, arch);
  } catch (const dnix::Error &e) {
    throw CatalogError(e.what());
  } catch (const StepError &e) {
    throw CatalogError(e.what());
  }
}

bool source_info_for(const InstallConfig &config, const Profile &profile, const std::string &arch, SetInfo *out) {
  if (config.source != "set") return false;
  std::string digest = !config.source_set.empty() ? config.source_set : profile.source_set;
  if (digest.empty()) throw CatalogError("source set requested: set source_set in the configuration (the profile " + profile.id + " names none)");
  try {
    *out = summarise(digest, config, arch);
  } catch (const dnix::Error &e) {
    throw CatalogError(e.what());
  } catch (const StepError &e) {
    throw CatalogError(e.what());
  }
  return true;
}

Plan prepare(InstallConfig config, const std::vector<Disk> &disks, const std::string &arch, int64_t ram, const PrepareOptions &opt) {
  Media media(opt.medium, config.trusted_keys);
  std::vector<Profile> profiles;
  if (opt.profiles) profiles = *opt.profiles;
  else profiles = (!opt.catalog_path.empty() || media.profiles.empty()) ? load_catalog(config.sources, opt.catalog_path) : media.profiles;
  Manifest held;
  const Manifest *m = opt.manifest;
  if (!m && !config.manifest.empty()) {
    held = manifest_from_spec(config.manifest, media, config.sources, config.trusted_keys, opt.get);
    m = &held;
  }
  if (config.profile.empty()) {
    if (m) {
      config.profile = profile_for(profiles, arch, m).id;
    } else {
      const Profile *d = default_profile(profiles, arch);
      if (!d) throw CatalogError("the configuration names no profile and the catalog has no single or default one for " + arch);
      config.profile = d->id;
    }
  }
  const Profile &profile = select_profile(profiles, config.profile, arch);
  Manifest fetched;
  if (!m && !profile.manifest.empty()) {
    fetched = fetch_manifest(profile.manifest, media, config.sources, config.trusted_keys);
    m = &fetched;
  }
  if (m && m->digest != profile.manifest)
    throw ManifestError("the manifest " + m->digest.substr(0, 12) + " is not the one the catalog names for " + profile.id + " (" +
                        (profile.manifest.empty() ? "none" : profile.manifest.substr(0, 12)) + ")");
  SetInfo info = set_info_for(profile, config, arch);
  Manifest bound;
  if (m) {
    bound = *m;
    bind_manifest(bound, info);
    confirm_manifest(bound, opt.prompter, config.confirm_unverified_manifest);
    m = &bound;
  }
  const Disk *disk = nullptr;
  for (auto &d : disks) if (d.name == config.disk) disk = &d;
  if (!disk) {
    std::vector<std::string> names;
    for (auto &d : disks) names.push_back(d.name);
    std::sort(names.begin(), names.end());
    std::string l;
    for (size_t i = 0; i < names.size(); i++) l += (i ? ", " : "") + names[i];
    throw PlanError("no disk " + config.disk + "; found: " + (l.empty() ? "none" : l));
  }
  SetInfo src;
  bool have_src = source_info_for(config, profile, arch, &src);
  Plan plan = build_plan(config, *disk, profiles, info, arch, ram, opt.altroot.empty() ? DEFAULT_ALTROOT : opt.altroot, have_src ? &src : nullptr);
  if (m) {
    plan.summary.set("manifest", jstr(m->name + " " + m->digest.substr(0, 12) + " (" + m->origin + ", " + m->trust() + ")"));
    if (m->needs_confirmation()) plan.warnings.push_back(m->warning());
  }
  return plan;
}

}  // namespace dinst
