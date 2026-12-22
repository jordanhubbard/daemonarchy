#include "manifests.h"

#include <dirent.h>
#include <sys/stat.h>

#include <algorithm>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>

#include "apply.h"
#include "plan.h"
#include "pkgs/sysutils/daemonarchy-pkg/dnix/http.h"

namespace dinst {
namespace {

bool re(const std::string &s, const char *pat) { return std::regex_match(s, std::regex(pat)); }
bool starts(const std::string &s, const char *p) { return s.rfind(p, 0) == 0; }
std::string short12(const std::string &s) { return s.substr(0, 12); }
std::string read_limited(const std::string &path, size_t limit, bool *ok) {
  std::ifstream f(path, std::ios::binary);
  *ok = (bool)f;
  std::string s(limit, '\0');
  f.read(&s[0], (std::streamsize)limit);
  s.resize((size_t)f.gcount());
  return s;
}
std::string read_file_or_throw(const std::string &path, size_t limit) {
  bool ok;
  std::string s = read_limited(path, limit, &ok);
  if (!ok) throw ManifestError("cannot read " + path);
  return s;
}
std::string join(const std::vector<std::string> &v, const std::string &sep) {
  std::string o;
  for (size_t i = 0; i < v.size(); i++) o += (i ? sep : "") + v[i];
  return o;
}
std::vector<Profile> catalog_of(const std::string &raw, const std::string &where) {
  try {
    return parse_catalog(Json::parse(raw));
  } catch (const CatalogError &e) {
    throw ManifestError("catalog " + where + ": " + e.what());
  } catch (const dnix::Error &e) {
    throw ManifestError("catalog " + where + ": " + e.what());
  }
}
std::vector<std::string> expand(const std::vector<std::string> &sources) {
  try {
    return expand_sources(sources);
  } catch (const StepError &) {
    throw ManifestError("no source: none is configured and no peer was found");
  }
}

}  // namespace

std::string Manifest::warning() const {
  return "manifest " + name + " (" + origin + ") is not signed by a trusted key and no verified set names it: what it says about the distribution is taken on trust. "
         "Install only if you know where it came from.";
}

std::string Manifest::summary() const {
  const Json *ins = data.find("installer");
  std::string hints;
  if (ins && ins->is(Json::Object)) {
    auto num = [&](const char *k) -> std::string { const Json *v = ins->find(k); return v && v->is(Json::Int) ? std::to_string(v->i) : ""; };
    std::string d = num("min_disk_gib"), r = num("min_ram_mib");
    if (!d.empty()) hints = d + " GiB disk";
    if (!r.empty()) hints += (hints.empty() ? "" : ", ") + r + " MiB memory";
  }
  return title + " " + version + ": " + description + (hints.empty() ? "" : " (" + hints + ")") + (trust() != UNSIGNED ? "" : "  [NOT SIGNED]");
}

Manifest parse_manifest(const std::string &raw, const std::string &origin, const std::string &location, const std::vector<std::string> &trusted_keys,
                        const std::string &want_digest) {
  Json data;
  try {
    data = Json::parse(raw);
  } catch (const dnix::Error &e) {
    throw ManifestError("manifest " + location + ": not JSON (" + e.what() + ")");
  }
  const Json *f = data.find("format");
  if (!data.is(Json::Object) || !f || !f->is(Json::String) || f->s != MANIFEST_FORMAT) throw ManifestError("manifest " + location + ": expected format " + MANIFEST_FORMAT);
  static const std::set<std::string> top{"format", "name", "version", "title", "description", "default", "arches", "includes", "installer", "roots",
                                         "optional", "components", "exclude", "build_dependencies", "signatures"};
  std::vector<std::string> extra;
  for (auto &kv : data.o) if (!top.count(kv.first)) extra.push_back(kv.first);
  std::sort(extra.begin(), extra.end());
  if (!extra.empty()) throw ManifestError("manifest " + location + ": unknown key " + extra[0]);
  const Json *name = data.find("name");
  if (!name || !name->is(Json::String) || !re(name->s, "[a-z0-9][a-z0-9._-]*"))
    throw ManifestError("manifest " + location + ": needs a name such as 'desktop' (got " + (name && name->is(Json::String) ? "'" + name->s + "'" : std::string("None")) + ")");
  const Json *title = data.find("title");
  if (!title || !title->is(Json::String) || title->s.empty()) throw ManifestError("manifest " + location + ": needs a title");
  Manifest m;
  if (const Json *a = data.find("arches")) {
    if (!a->is(Json::Array)) throw ManifestError("manifest " + location + ": arches must be among amd64, aarch64");
    for (auto &x : a->a) {
      if (!x.is(Json::String) || std::find(arches().begin(), arches().end(), x.s) == arches().end()) throw ManifestError("manifest " + location + ": arches must be among amd64, aarch64");
      m.arches.push_back(x.s);
    }
  }
  std::string digest = dnix::manifest_digest(data);
  if (!want_digest.empty() && digest != want_digest)
    throw ManifestError("manifest " + location + ": its digest is " + short12(digest) + ", not the " + short12(want_digest) + " that was asked for: it was changed");
  dnix::Keys keys;
  try { keys = dnix::Keys::parse(trusted_keys); } catch (const dnix::Error &e) { throw ManifestError(e.what()); }
  Json sigs;
  sigs.type = Json::Array;
  if (const Json *s = data.find("signatures")) for (auto &x : s->a) if (x.is(Json::String)) sigs.a.push_back(x);
  std::string standalone;
  if (keys.any_valid(sigs, "daemonarchy-dist-manifest/1 " + digest)) {
    standalone = SIGNED;
  } else {
    bool named = false;
    for (auto &x : sigs.a) if (keys.by_name.count(x.s.substr(0, x.s.find(':')))) named = true;
    if (named) throw ManifestError("manifest " + location + ": a trusted key's signature does not match its content: it was changed after signing");
    standalone = UNSIGNED;
  }
  m.data = data;
  m.digest = digest;
  m.standalone = standalone;
  m.origin = origin;
  m.location = location;
  m.name = name->s;
  const Json *v = data.find("version");
  m.version = v && v->is(Json::String) ? v->s : "";
  m.title = title->s;
  const Json *d = data.find("description");
  m.description = d && d->is(Json::String) ? d->s : "";
  return m;
}

void bind_manifest(Manifest &m, const SetInfo &info) {
  if (!info.manifest.empty() && info.manifest != m.digest)
    throw ManifestError("the set was made from manifest " + short12(info.manifest) + ", not the " + short12(m.digest) + " that was shown");
  m.bound = info.signature == "verified" && info.manifest == m.digest;
}

Media::Media(const std::string &root, const std::vector<std::string> &trusted_keys) {
  dir = (root.empty() || root.back() == '/' ? root : root + "/") + MEDIA_DIR;
  DIR *d = opendir(dir.c_str());
  if (!d) return;
  std::vector<std::string> names;
  while (dirent *e = readdir(d)) names.push_back(e->d_name);
  closedir(d);
  std::sort(names.begin(), names.end());
  for (auto &fn : names) {
    std::string path = dir + "/" + fn;
    bool ok;
    if (fn == "catalog.json") {
      std::string raw = read_limited(path, MANIFEST_LIMIT, &ok);
      try {
        if (!ok) throw ManifestError("cannot read " + path);
        profiles = parse_catalog(Json::parse(raw));
      } catch (const std::exception &e) {
        problems.push_back(path + ": " + e.what());
      }
    } else if (fn.size() > 5 && fn.compare(fn.size() - 5, 5, ".json") == 0) {
      try {
        Manifest m = parse_manifest(read_file_or_throw(path, MANIFEST_LIMIT), "media", path, trusted_keys);
        by_digest[m.digest] = m;
        by_name[m.name] = m;
      } catch (const std::exception &e) {
        problems.push_back(e.what());   // a bad file on the medium is reported, never silently used
      }
    }
  }
}

std::string http_get(const std::string &url, size_t limit) {
  try {
    dnix::Url u = dnix::Url::parse(url);
    size_t slash = u.path.rfind('/');
    std::string base = u.scheme + "://" + u.host + (u.port.empty() ? "" : ":" + u.port) + u.path.substr(0, slash), rel = u.path.substr(slash + 1);
    dnix::HttpSource s(base);
    dnix::Bytes b = s.get(rel, limit + 1);
    if (b.size() > limit) throw ManifestError(url + ": too large");
    return std::string(b.begin(), b.end());
  } catch (const ManifestError &) {
    throw;
  } catch (const std::exception &e) {
    throw ManifestError(e.what());
  }
}

std::vector<Profile> fetch_catalog(const std::vector<std::string> &sources) {
  dnix::Sources src(expand(sources));
  std::vector<std::string> errors;
  for (const char *name : {"catalog.json", "profiles.json"}) {
    try {
      std::vector<Profile> out;
      src.object(name, MANIFEST_LIMIT, [&](const dnix::Bytes &raw) { out = catalog_of(std::string(raw.begin(), raw.end()), name); });
      return out;
    } catch (const std::exception &e) {
      errors.push_back(std::string(name) + ": " + e.what());
    }
  }
  throw ManifestError("cannot download a catalog: " + join(errors, "; "));
}

std::vector<Profile> catalog_from_spec(const std::string &spec, const HttpGet &get) {
  std::string raw;
  try {
    raw = (starts(spec, "http://") || starts(spec, "https://")) ? get(spec, MANIFEST_LIMIT) : read_file_or_throw(spec, MANIFEST_LIMIT);
  } catch (const ManifestError &e) {
    if (std::string(e.what()).rfind("cannot read ", 0) == 0) throw ManifestError("cannot read catalog " + spec + ": " + e.what());
    throw;
  }
  return catalog_of(raw, spec);
}

Manifest fetch_manifest(const std::string &digest, const Media &media, const std::vector<std::string> &sources, const std::vector<std::string> &trusted_keys) {
  if (!re(digest, "[0-9a-f]{64}")) throw ManifestError("bad manifest digest '" + digest + "'");
  auto it = media.by_digest.find(digest);
  if (it != media.by_digest.end()) return it->second;
  if (sources.empty()) throw ManifestError("manifest " + short12(digest) + " is not on the medium and there is no source to download it from");
  std::string rel = "manifests/" + digest + ".json";
  try {
    dnix::Sources src(expand(sources));
    Manifest out;
    src.object(rel, MANIFEST_LIMIT, [&](const dnix::Bytes &raw) { out = parse_manifest(std::string(raw.begin(), raw.end()), "download", rel, trusted_keys, digest); });
    return out;
  } catch (const ManifestError &) {
    throw;
  } catch (const std::exception &e) {
    throw ManifestError("cannot download manifest " + short12(digest) + ": " + e.what());
  }
}

Manifest manifest_from_spec(const std::string &spec, const Media &media, const std::vector<std::string> &sources, const std::vector<std::string> &trusted_keys,
                            const HttpGet &get) {
  if (re(spec, "[0-9a-f]{64}")) return fetch_manifest(spec, media, sources, trusted_keys);
  bool url = starts(spec, "http://") || starts(spec, "https://");
  if (url || spec.find('/') != std::string::npos || (spec.size() > 5 && spec.compare(spec.size() - 5, 5, ".json") == 0)) {
    std::string raw;
    try {
      raw = url ? get(spec, MANIFEST_LIMIT) : read_file_or_throw(spec, MANIFEST_LIMIT);
    } catch (const ManifestError &e) {
      if (std::string(e.what()).rfind("cannot read ", 0) == 0) throw ManifestError("cannot read manifest " + spec + ": " + e.what());
      throw;
    }
    return parse_manifest(raw, starts(spec, "http") ? "download" : "file", spec, trusted_keys);
  }
  auto it = media.by_name.find(spec);
  if (it != media.by_name.end()) return it->second;
  std::vector<std::string> names;
  for (auto &kv : media.by_name) names.push_back(kv.first);
  throw ManifestError("no manifest named '" + spec + "' on the medium (have: " + (names.empty() ? "none" : join(names, ", ")) + ")");
}

const Profile &profile_for(const std::vector<Profile> &profiles, const std::string &arch, const Manifest *m, const std::string &name_in, const std::string &digest_in) {
  std::string digest = !digest_in.empty() ? digest_in : (m ? m->digest : ""), name = !name_in.empty() ? name_in : (m ? m->name : "");
  std::vector<const Profile *> hits;
  for (auto &p : profiles)
    if (p.arch == arch && ((!digest.empty() && p.manifest == digest) || (digest.empty() && !name.empty() && (p.id == name || p.id == name + "-" + arch)))) hits.push_back(&p);
  if (hits.size() != 1) {
    std::vector<std::string> ids;
    for (auto &p : profiles) if (p.arch == arch) ids.push_back(p.id);
    throw ManifestError("the catalog has " + std::string(hits.empty() ? "no" : "several") + " profile for " + (!name.empty() ? name : digest.substr(0, 12)) + " on " + arch +
                        " (it lists: " + (ids.empty() ? "none" : join(ids, ", ")) + ")");
  }
  return *hits[0];
}

const Profile *default_profile(const std::vector<Profile> &profiles, const std::string &arch) {
  std::vector<const Profile *> mine, d;
  for (auto &p : profiles) if (p.arch == arch) { mine.push_back(&p); if (p.is_default) d.push_back(&p); }
  if (mine.size() == 1) return mine[0];
  return d.size() == 1 ? d[0] : nullptr;
}

std::pair<Profile, std::vector<Profile>> choose_profile(Prompter &p, const Media &media, const std::string &arch, const std::vector<std::string> &sources,
                                                       const std::vector<std::string> &trusted_keys, bool allow_download, const HttpGet &get) {
  (void)trusted_keys;
  for (auto &prob : media.problems) p.say("Not offered: " + prob);
  std::vector<Profile> profiles = media.profiles;
  const char *DOWNLOAD = "(download)", *OTHER = "(other)";
  for (;;) {
    std::vector<const Profile *> mine;
    for (auto &x : profiles) if (x.arch == arch) mine.push_back(&x);
    std::vector<std::pair<std::string, std::string>> items;
    if (!mine.empty()) {
      if (const Profile *pre = default_profile(profiles, arch)) {
        p.say("Using " + pre->title + (mine.size() > 1 ? " (the default)" : ""));
        if (mine.size() == 1 || !p.yesno("Use another distribution instead", false)) return {*pre, profiles};
      }
      for (auto *x : mine) items.emplace_back(x->id, x->title + ": " + (x->description.empty() ? x->id : x->description));
    }
    if (allow_download) items.emplace_back(!sources.empty() ? DOWNLOAD : OTHER, !sources.empty() ? "download the list from the distribution sources" : "give a catalog path or URL");
    if (items.empty()) throw ManifestError("the medium offers no distribution for " + arch + " and there is no source to download one from");
    std::string pick = p.choose("Which distribution do you want to install", items);
    if (pick != DOWNLOAD && pick != OTHER) {
      for (auto *x : mine) if (x->id == pick) return {*x, profiles};
    }
    try {
      profiles = pick == DOWNLOAD ? fetch_catalog(sources) : catalog_from_spec(p.ask("Catalog path or URL"), get);
      bool any = false;
      for (auto &x : profiles) if (x.arch == arch) any = true;
      if (!any) p.say("That list has no distribution for " + arch + ".");
    } catch (const ManifestError &e) {
      p.say(std::string("Download failed: ") + e.what());
      profiles = media.profiles;
    }
  }
}

bool confirm_manifest(const Manifest &m, Prompter *p, bool confirmed) {
  if (!m.needs_confirmation() || confirmed) return true;
  if (p) {
    p->say("WARNING: " + m.warning());
    if (p->yesno("Install from this unsigned manifest anyway", false)) return true;
    throw ManifestError("the unsigned manifest " + m.name + " was not confirmed");
  }
  throw ManifestError("manifest " + m.name + " is not signed by a trusted key and no verified set names it; set confirm_unverified_manifest to install it anyway");
}

}  // namespace dinst
