// SPDX-License-Identifier: BSD-2-Clause
// extension-bundle: build, sign, verify and stage installer extension feeds (release tooling; nothing is uploaded).
//   extension-bundle build  SRC... --out DIR --feed TAG --arch ARCH [--generated TIME]
//   extension-bundle sign   DIR --key PRIVATE_KEY
//   extension-bundle verify DIR --pubkey PUBLIC_KEY [--feed TAG]
//   extension-bundle stage  SRC... --out DIR --feed TAG --arch ARCH --key KEY --pubkey PUB [--generated TIME]
//   extension-bundle table  DIR
// The feed tag is extensions-<os>-<arch>-X.Y.Z. Every file in a feed is xz-compressed or a signature. This replaces
// scripts/extension-bundle.py; sealing game manifests is //system/visual:daemonarchy-plugin-seal.
#include <sys/stat.h>

#include <cstdio>
#include <string>
#include <vector>

#include "bundle.hpp"
#include "system/farmd-cpp/sha256.hpp"

using namespace daeext;

static long size_of(const std::string& p) { struct stat st; return stat(p.c_str(), &st) == 0 ? static_cast<long>(st.st_size) : -1; }
static bool exists(const std::string& p) { struct stat st; return stat(p.c_str(), &st) == 0; }
static std::string digest(const std::string& p) { bool ok = false; return farmd::sha256_file_hex(p, &ok); }

struct Opts { std::vector<std::string> src; std::string out, feed, arch, generated, key, pubkey, dir; };

static int build(const Opts& o) {
  mkdir(o.out.c_str(), 0755);
  std::vector<Json> entries;
  for (auto& s : o.src) entries.push_back(build_bundle(s, o.out));
  if (!spit_file(o.out + "/" + INDEX_NAME, compress(build_index(entries, o.feed, o.arch, o.generated)))) throw BundleError("cannot write the index");
  return 0;
}

static int sign(const std::string& dir, const std::string& key) {
  Json index = parse_index(slurp(dir + "/" + INDEX_NAME));
  sign_file(dir + "/" + INDEX_NAME, key);
  for (auto& e : index.get("extensions").arr()) sign_file(dir + "/" + e.get("bundle").get("file").as_string(), key);
  return 0;
}

static int verify(const std::string& dir, const std::string& pubkey, const std::string& feed) {
  Json index = verify_feed(dir, pubkey, feed);
  std::printf("verified %zu extensions in feed %s\n", index.get("extensions").arr().size(), index.get("feed").str().c_str());
  return 0;
}

static int table(const std::string& dir) {
  Json index = parse_index(slurp(dir + "/" + INDEX_NAME));
  struct Row { std::string name; long size, raw; std::string sha; };
  std::vector<Row> rows = {{INDEX_NAME, size_of(dir + "/" + INDEX_NAME), 0, digest(dir + "/" + INDEX_NAME)}};
  for (auto& e : index.get("extensions").arr()) {
    const Json& b = e.get("bundle");
    rows.push_back({b.get("file").as_string(), static_cast<long>(b.get("bytes").as_int()), static_cast<long>(b.get("raw_bytes").as_int()), b.get("sha256").as_string()});
  }
  size_t n = rows.size();
  for (size_t i = 0; i < n; ++i)
    if (exists(dir + "/" + rows[i].name + ".sig")) rows.push_back({rows[i].name + ".sig", size_of(dir + "/" + rows[i].name + ".sig"), 0, digest(dir + "/" + rows[i].name + ".sig")});
  std::printf("feed %s  arch %s  generated %s\n", index.get("feed").str().c_str(), index.get("arch").str().c_str(), index.get("generated").str().c_str());
  std::printf("%-44s %9s %13s  sha256\n", "asset", "bytes", "uncompressed");
  long packed = 0, raws = 0;
  for (auto& r : rows) {
    if (r.raw) std::printf("%-44s %9ld %13ld  %s\n", r.name.c_str(), r.size, r.raw, r.sha.c_str());
    else std::printf("%-44s %9ld %13s  %s\n", r.name.c_str(), r.size, "-", r.sha.c_str());
    if (r.name.size() > 7 && r.name.compare(r.name.size() - 7, 7, ".tar.xz") == 0) packed += r.size;
    raws += r.raw;
  }
  std::printf("bundles: %ld bytes compressed, %ld bytes uncompressed (%.0f%% of the raw size)\n", packed, raws, raws ? 100.0 * packed / raws : 0.0);
  return 0;
}

int main(int argc, char** argv) {
  if (argc < 2) { std::fprintf(stderr, "usage: extension-bundle build|sign|verify|stage|table ...\n"); return 2; }
  std::string cmd = argv[1];
  Opts o;
  for (int i = 2; i < argc; ++i) {
    std::string a = argv[i];
    auto val = [&](std::string& dst) { if (i + 1 < argc) dst = argv[++i]; };
    if (a == "--out") val(o.out); else if (a == "--feed") val(o.feed); else if (a == "--arch") val(o.arch);
    else if (a == "--generated") val(o.generated); else if (a == "--key") val(o.key); else if (a == "--pubkey") val(o.pubkey);
    else if (a.rfind("--", 0) == 0) { std::fprintf(stderr, "unknown option %s\n", a.c_str()); return 2; }
    else if (cmd == "build" || cmd == "stage") o.src.push_back(a);
    else o.dir = a;
  }
  bool ok = (cmd == "build" && !o.src.empty() && !o.out.empty() && !o.feed.empty() && !o.arch.empty()) ||
            (cmd == "stage" && !o.src.empty() && !o.out.empty() && !o.feed.empty() && !o.arch.empty() && !o.key.empty() && !o.pubkey.empty()) ||
            (cmd == "sign" && !o.dir.empty() && !o.key.empty()) || (cmd == "verify" && !o.dir.empty() && !o.pubkey.empty()) ||
            (cmd == "table" && !o.dir.empty());
  if (!ok) { std::fprintf(stderr, "usage: extension-bundle build|sign|verify|stage|table ... (see the header of bundle_main.cpp)\n"); return 2; }
  try {
    if (cmd == "build") return build(o);
    if (cmd == "sign") return sign(o.dir, o.key);
    if (cmd == "verify") return verify(o.dir, o.pubkey, o.feed);
    if (cmd == "table") return table(o.dir);
    build(o); sign(o.out, o.key); verify(o.out, o.pubkey, o.feed);
    return table(o.out);
  } catch (const BundleError& e) {
    std::fprintf(stderr, "error: %s\n", e.what());
    return 1;
  }
}
