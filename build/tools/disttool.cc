// disttool: the build-time distribution tools (were build/dist/dist.py, mkindex.py, measure.py and build/closure/mkdist.py).
//   pack PATH... --out DIR --name N --version V   NAR + chunk each store path, write manifests, print the set digest
//   unpack DIGEST --from SRC... --target DIR      rebuild every path of the set that is not in DIR yet      (the dnix library)
//   verify DIGEST --from SRC...                   fetch and check everything, write nothing                  (the dnix library)
//   stat DIGEST --from SRC...                     sizes and chunk counts of a set;  stat --tree PATH  chunks a tree
//   measure single|pair|versions ...              chunk statistics and compression against xz and zstd of the whole NAR
//   mkindex --list FILE --store DIR --index FILE  store directories and the package index
//   serve STORE [--dist DIR --set DIGEST]...      the read-only LAN peer server (was scripts/peer-serve.py)
//   discover FAMILY                               base URLs of LAN peers that hold FAMILY (was scripts/peer-discover.py)
//   resolve | closure | set | apps | restricted | catalog | dist-set    the manifest-to-set tool (mkdist.h)
// This signs nothing and reads no key; signatures are added at the release step. Readers of the format are dnix (pkgs/sysutils/daemonarchy-pkg).
#include <algorithm>
#include <cstdio>
#include <iostream>
#include <map>
#include <set>

#include "build/tools/distindex.h"
#include "build/tools/distlib.h"
#include "build/tools/mkdist.h"
#include "build/tools/peers.h"
#include "build/tools/util.h"
#include "pkgs/sysutils/daemonarchy-pkg/dnix/dist.h"
#include "pkgs/sysutils/daemonarchy-pkg/dnix/hash.h"

namespace bt {
namespace {

ChunkParams params_of(const Opts &o) {
  ChunkParams p;
  if (o.has("--min")) p.min = std::stoll(o.get("--min"));
  if (o.has("--avg")) p.avg = std::stoll(o.get("--avg"));
  if (o.has("--max")) p.max = std::stoll(o.get("--max"));
  return p;
}

int pack_main(const Args &args) {
  Opts o = parse_opts(args, {"--out", "--name", "--version", "--store-dir", "--abi", "--stratum", "--level", "--min", "--avg", "--max"}, {"--no-numpy"});
  for (const char *r : {"--out", "--name", "--version"}) if (!o.has(r)) throw Fail(std::string("the following arguments are required: ") + r);
  if (o.positional.empty()) throw Fail("the following arguments are required: paths");
  ChunkStore store(o.get("--out"), o.has("--level") ? std::stoi(o.get("--level")) : 3);
  PackStats st;
  std::string digest = pack(store, o.positional, o.get("--name"), o.get("--version"), o.get("--store-dir", "/nix/store"), o.get("--abi", "unspecified"),
                            o.get("--stratum", "app"), params_of(o), &st, nullptr);
  std::cout << digest << "\n";
  std::cerr << "chunks " << st.chunks << " new " << st.new_chunks << " reused " << st.reused << " compressed " << st.compressed << "\n";
  return 0;
}

int unpack_main(const std::string &verb, const Args &args) {
  Opts o = parse_opts(args, {"--from", "--target"}, {});
  if (o.positional.size() != 1) throw Fail("usage: disttool " + verb + " DIGEST --from SRC... [--target DIR]");
  if (o.all("--from").empty()) throw Fail("no source: give --from SRC");
  if (verb == "unpack" && !o.has("--target")) throw Fail("the following arguments are required: --target");
  dnix::Sources sources(o.all("--from"));
  auto res = dnix::unpack(o.positional[0], sources, verb == "unpack" ? o.get("--target") : "", nullptr, [](const std::string &m) { std::cerr << m << "\n"; });
  std::cout << res.set_name << ": " << res.paths << " paths, " << res.skipped << " skipped, " << res.chunks << " chunks, " << res.bytes << " bytes\n";
  return 0;
}

int stat_main(const Args &args) {
  Opts o = parse_opts(args, {"--from", "--tree", "--min", "--avg", "--max"}, {"--no-numpy"});
  if (o.has("--tree")) {
    TreeStat r = stat_tree(o.get("--tree"), params_of(o));
    char buf[256];
    snprintf(buf, sizeof buf, "chunks %ld bytes %lld avg %lld min %lld max %lld seconds %.2f", r.chunks, r.bytes, r.avg, r.min, r.max, r.seconds);
    std::cout << buf << "\n";
    return 0;
  }
  if (o.positional.size() != 1 || o.all("--from").empty()) throw Fail("stat needs DIGEST --from SRC, or --tree PATH");
  dnix::Sources sources(o.all("--from"));
  dnix::Json sm = sources.manifest("sets", o.positional[0]);
  std::map<std::string, int64_t> unique;
  long total_chunks = 0;
  int64_t nar_bytes = 0;
  struct Row { std::string path; int64_t size; size_t chunks; };
  std::vector<Row> rows;
  for (const auto &d : sm.at("paths").a) {
    dnix::Json m = sources.manifest("paths", d.s);
    total_chunks += (long)m.at("chunks").a.size();
    nar_bytes += m.at("narSize").i;
    for (const auto &c : m.at("chunks").a) unique[c.a[0].s] = c.a[1].i;
    rows.push_back({m.at("storePath").s, m.at("narSize").i, m.at("chunks").a.size()});
  }
  int64_t ub = 0;
  for (const auto &kv : unique) ub += kv.second;
  std::cout << sm.at("name").s << " " << sm.at("version").s << ": " << rows.size() << " paths, NAR " << nar_bytes << " bytes, " << total_chunks << " chunk refs, "
            << unique.size() << " unique chunks, " << ub << " unique bytes\n";
  for (const auto &r : rows) std::cout << "  " << r.path << " " << r.size << " bytes " << r.chunks << " chunks\n";
  return 0;
}

// ---- measure: chunk statistics against the whole-NAR compressors (was build/dist/measure.py)

std::string nar_bytes_of(const std::string &path) {
  std::string all;
  nar_stream(path, [&](const std::string &b) { all += b; });
  return all;
}

std::vector<std::pair<std::string, std::string>> chunks_of(const std::string &nar, const ChunkParams &p) {   // (digest, raw)
  std::vector<std::pair<std::string, std::string>> out;
  Chunker c(p, [&](const std::string &raw) { out.push_back({sha256_hex_of(raw), raw}); });
  c.feed(nar);
  c.finish();
  return out;
}

size_t xz_size(const std::string &nar, int threads) {
  std::string out;
  if (run_pipe({"xz", "-6", "-T" + std::to_string(threads), "-c"}, nar, &out) != 0) throw Fail("xz failed");
  return out.size();
}

ChunkParams parse_params(const std::string &t) {
  auto f = split(t, ',');
  if (f.size() != 3) throw Fail("--params wants MIN,AVG,MAX, got " + t);
  ChunkParams p;
  p.min = std::stoll(f[0]); p.avg = std::stoll(f[1]); p.max = std::stoll(f[2]);
  return p;
}

int measure_main(const Args &args) {
  if (args.empty()) throw Fail("usage: disttool measure single|pair|versions [--params MIN,AVG,MAX ...] ...");
  std::string verb = args[0];
  Opts o = parse_opts(Args(args.begin() + 1, args.end()), {"--params", "--level", "--xz-threads", "--label"}, {});
  std::vector<ChunkParams> params;
  for (const auto &t : o.all("--params")) params.push_back(parse_params(t));
  if (params.empty()) params.push_back(ChunkParams());
  int level = o.has("--level") ? std::stoi(o.get("--level")) : 3, xz_threads = o.has("--xz-threads") ? std::stoi(o.get("--xz-threads")) : 1;
  char buf[1024];
  auto pct = [](double a, double b) { return b > 0 ? 100.0 * a / b : 0.0; };
  if (verb == "single") {
    if (o.positional.empty()) throw Fail("measure single needs PATH...");
    for (const auto &path : o.positional) {
      std::string nar = nar_bytes_of(path);
      size_t xz = xz_size(nar, xz_threads), zs = zstd_compress(nar, level).size();
      snprintf(buf, sizeof buf, "%s NAR %zu bytes  xz-6/T%d %zu (%.1f%%)  zstd-%d %zu (%.1f%%)", base_name(path).c_str(), nar.size(), xz_threads, xz, pct((double)xz, (double)nar.size()), level,
               zs, pct((double)zs, (double)nar.size()));
      std::cout << buf << "\n";
      for (const auto &p : params) {
        std::vector<size_t> sizes;
        std::set<std::string> seen;
        size_t comp = 0;
        for (const auto &c : chunks_of(nar, p)) {
          sizes.push_back(c.second.size());
          if (seen.insert(c.first).second) comp += zstd_compress(c.second, level).size();
        }
        size_t sum = 0, mn = sizes.empty() ? 0 : sizes[0], mx = 0;
        for (size_t s : sizes) { sum += s; mn = std::min(mn, s); mx = std::max(mx, s); }
        snprintf(buf, sizeof buf, "  params %lld/%lld/%lld: %zu chunks, avg %zu min %zu max %zu, chunked+zstd-%d %zu bytes (%.1f%% of NAR)", (long long)p.min, (long long)p.avg, (long long)p.max,
                 sizes.size(), sum / std::max<size_t>(1, sizes.size()), mn, mx, level, comp, pct((double)comp, (double)nar.size()));
        std::cout << buf << "\n";
      }
    }
    return 0;
  }
  if ((verb != "pair" && verb != "versions") || o.positional.size() != 2) throw Fail("measure " + verb + " needs OLD NEW");
  std::string old_nar = nar_bytes_of(o.positional[0]), new_nar = nar_bytes_of(o.positional[1]);
  if (verb == "pair") {
    for (const auto &p : params) {
      std::set<std::string> old_set;
      for (const auto &c : chunks_of(old_nar, p)) old_set.insert(c.first);
      std::set<std::string> seen;
      size_t total = 0, shared = 0, comp = 0;
      for (const auto &c : chunks_of(new_nar, p)) {
        total += c.second.size();
        if (old_set.count(c.first) || seen.count(c.first)) shared += c.second.size();
        else comp += zstd_compress(c.second, level).size();
        seen.insert(c.first);
      }
      size_t whole = zstd_compress(new_nar, level).size();
      snprintf(buf, sizeof buf, "params %lld/%lld/%lld: NEW %zu bytes, %zu bytes (%.1f%%) already in OLD; to ship NEW: %zu bytes as chunks vs %zu as whole zstd NAR (%.1f%%)", (long long)p.min,
               (long long)p.avg, (long long)p.max, total, shared, pct((double)shared, (double)std::max<size_t>(1, total)), comp, whole, pct((double)comp, (double)std::max<size_t>(1, whole)));
      std::cout << buf << "\n";
    }
    return 0;
  }
  size_t ozs = zstd_compress(old_nar, level).size(), nzs = zstd_compress(new_nar, level).size(), oxz = xz_size(old_nar, xz_threads), nxz = xz_size(new_nar, xz_threads);
  std::cout << o.get("--label") << " whole NAR: old " << old_nar.size() << " bytes (zstd-" << level << " " << ozs << ", xz-6 " << oxz << "); new " << new_nar.size() << " bytes (zstd-" << level
            << " " << nzs << ", xz-6 " << nxz << "); old+new kept as whole NARs: zstd " << ozs + nzs << ", xz " << oxz + nxz << "\n";
  for (const auto &p : params) {
    std::map<std::string, std::pair<size_t, size_t>> csize;   // digest -> (raw, compressed), each distinct chunk compressed once
    auto run = [&](const std::string &nar) {
      std::vector<std::string> order;
      for (const auto &c : chunks_of(nar, p)) {
        if (!csize.count(c.first)) csize[c.first] = {c.second.size(), zstd_compress(c.second, level).size()};
        order.push_back(c.first);
      }
      return order;
    };
    auto old_o = run(old_nar), new_o = run(new_nar);
    std::set<std::string> old_set(old_o.begin(), old_o.end()), new_set(new_o.begin(), new_o.end());
    size_t new_alone = 0, old_alone = 0, fetch = 0, new_raw = 0, shared_raw = 0, both = 0;
    for (const auto &d : new_set) { new_alone += csize[d].second; if (!old_set.count(d)) fetch += csize[d].second; }
    for (const auto &d : old_set) old_alone += csize[d].second;
    for (const auto &d : new_o) { new_raw += csize[d].first; if (old_set.count(d)) shared_raw += csize[d].first; }
    std::set<std::string> u = old_set;
    u.insert(new_set.begin(), new_set.end());
    for (const auto &d : u) both += csize[d].second;
    snprintf(buf, sizeof buf,
             "%s params %lld/%lld/%lld: new %zu chunks (%zu distinct), mean %zu; new alone %zu bytes (%.1f%% of NAR); to download with old present %zu bytes (%.1f%% of new alone; %.1f%% of "
             "new's raw bytes are in old); both kept: %zu bytes (old alone %zu, sum of separate %zu, dedupe saves %.1f%%)",
             o.get("--label").c_str(), (long long)p.min, (long long)p.avg, (long long)p.max, new_o.size(), new_set.size(), new_raw / std::max<size_t>(1, new_o.size()), new_alone,
             pct((double)new_alone, (double)new_nar.size()), fetch, pct((double)fetch, (double)std::max<size_t>(1, new_alone)), pct((double)shared_raw, (double)std::max<size_t>(1, new_raw)), both,
             old_alone, old_alone + new_alone, 100.0 * (1 - (double)both / (double)std::max<size_t>(1, old_alone + new_alone)));
    std::cout << buf << "\n";
  }
  return 0;
}

}  // namespace
}  // namespace bt

int main(int argc, char **argv) {
  bt::Args args(argv + 1, argv + argc);
  if (args.empty()) {
    std::cerr << "usage: disttool pack|unpack|verify|stat|measure|mkindex|serve|discover|resolve|closure|set|apps|restricted|catalog|dist-set ...\n";
    return 2;
  }
  std::string verb = args[0];
  args.erase(args.begin());
  try {
    int rc = bt::disttool_mkdist_verb(verb, args);
    if (rc >= 0) return rc;
    if (verb == "pack") return bt::pack_main(args);
    if (verb == "unpack" || verb == "verify") return bt::unpack_main(verb, args);
    if (verb == "stat") return bt::stat_main(args);
    if (verb == "measure") return bt::measure_main(args);
    if (verb == "mkindex") return bt::mkindex_main(args);
    if (verb == "serve") return bt::serve_main(args);
    if (verb == "discover") return bt::discover_main(args);
  } catch (const std::exception &e) {
    std::cerr << "dist: " << e.what() << "\n";
    return 1;
  }
  std::cerr << "disttool: unknown verb " << verb << "\n";
  return 2;
}
