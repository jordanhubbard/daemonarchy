// Signed archive and offline-tree failure checks; native BE tests are separate. Carried over from
// secureboot/tests/test_maintenance.py. Bundles are written with libarchive and signed with a disposable key via openssl.
#include <archive.h>
#include <archive_entry.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

#include "maint.h"
#include "pkgs/sysutils/daemonarchy-pkg/dnix/hash.h"

namespace fs = std::filesystem;
using namespace maint;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

// The call throws Fail whose message contains WHAT.
#define CHECK_FAILS(expr, text)                                                                               \
  do {                                                                                                         \
    bool ok_ = false;                                                                                          \
    try { expr; } catch (const Fail &e_) { ok_ = std::string(e_.what()).find(text) != std::string::npos; }     \
    if (!ok_) { std::fprintf(stderr, "%s:%d: expected failure \"%s\": %s\n", __FILE__, __LINE__, text, #expr); failures++; } \
  } while (0)

static fs::path keys, work, bundle, sig, cert, keyfile;
using Files = std::map<std::string, std::string>;

static std::string sha(const std::string &d) { return dnix::hex(dnix::sha256(d.data(), d.size())); }
static void write(const fs::path &p, const std::string &d) {
  fs::create_directories(p.parent_path());
  std::ofstream(p, std::ios::binary) << d;
}
static void sh(const std::string &cmd) {
  if (std::system((cmd + " >/dev/null 2>&1").c_str()) != 0) {
    std::fprintf(stderr, "command failed: %s\n", cmd.c_str());
    std::exit(2);
  }
}

static Files contents;
static std::string meta_json;
struct Meta {
  std::string base_source = kBase;
  int osversion = 1600028;
  std::string stock = sha("stock");
  Files files;  // name -> sha
  std::string json() const {
    std::ostringstream o;
    o << "{\"schema\":1,\"loader_protocol\":1,\"base_source\":\"" << base_source << "\",\"osversion\":" << osversion
      << ",\"stock_kernel_sha256\":\"" << stock << "\",\"files\":{";
    bool first = true;
    for (const auto &[k, v] : files) { o << (first ? "" : ",") << "\"" << k << "\":\"" << v << "\""; first = false; }
    return o.str() + "}}";
  }
};
static Meta meta;

static void setup() {
  contents.clear();
  for (const auto &n : kManaged) contents[n] = n;
  contents["boot/manifest"] = "kernel.secure/kernel sha256=" + sha(contents["boot/kernel.secure/kernel"]) + "\n";
  contents["boot/runtime.manifest"] = "/boot/kernel.secure/kernel sha256=" + sha(contents["boot/kernel.secure/kernel"]) + "\n";
  meta = Meta();
  work = fs::path(keys) / ("w" + std::to_string(rand()));
  fs::create_directories(work);
  bundle = work / "bundle.txz";
  sig = work / "bundle.sig";
}
static void refresh_files() {
  meta.files.clear();
  for (const auto &[k, v] : contents) meta.files[k] = sha(v);
}

static void archive_it(const Files &extra = {}) {
  Files all = contents;
  all["bundle.json"] = meta.json();
  for (const auto &[k, v] : extra) all[k] = v;
  archive *a = archive_write_new();
  archive_write_set_format_pax_restricted(a);
  archive_write_add_filter_xz(a);
  archive_write_open_filename(a, bundle.c_str());
  for (const auto &[name, data] : all) {
    archive_entry *e = archive_entry_new();
    archive_entry_set_pathname(e, name.c_str());
    archive_entry_set_size(e, int64_t(data.size()));
    archive_entry_set_filetype(e, AE_IFREG);
    archive_entry_set_perm(e, 0644);
    archive_write_header(a, e);
    archive_write_data(a, data.data(), data.size());
    archive_entry_free(e);
  }
  archive_write_close(a);
  archive_write_free(a);
  sh("openssl dgst -sha256 -sign " + keyfile.string() + " -out " + sig.string() + " " + bundle.string());
}

static std::pair<fs::path, Metadata> unpack_() {
  fs::path dest = work / "staged";
  fs::create_directories(dest);
  Metadata m = unpack(bundle, sig, cert, dest);
  return {dest, m};
}

static fs::path target() {
  fs::path t = work / "target";
  fs::create_directories(t / "boot/kernel");
  write(t / "boot/kernel/kernel", "stock");
  return t;
}

static size_t count_entries(const fs::path &d) {
  size_t n = 0;
  for (auto it = fs::directory_iterator(d); it != fs::directory_iterator(); ++it) n++;
  return n;
}

static void fresh() { setup(); refresh_files(); }

int main() {
  char tmpl[] = "/tmp/maint_test_XXXXXX";
  keys = mkdtemp(tmpl);
  keyfile = keys / "key";
  cert = keys / "cert.pem";
  sh("openssl req -x509 -newkey rsa:2048 -nodes -days 1 -subj '/CN=Disposable bundle test/' -keyout " + keyfile.string() +
     " -out " + cert.string());

  {  // signed offline install and verify
    fresh(); archive_it();
    auto [src, m] = unpack_();
    auto t = target();
    install(t, src, m);
    verify_tree(t, m);
    write(t / "boot/kernel.secure/kernel", "changed");
    CHECK_FAILS(verify_tree(t, m), "mismatch");
  }
  struct Src { const char *hash; int osv; };
  for (Src s : {Src{"02984cfbe95c063f130ae20d7ea6ed520df88a8f", 1600029}, Src{"faac40107e936c2e133bd938ca56097d3cfed1c4", 1600029},
                Src{"d63d77f4eb3cc29e16510f7bdec73602e27c2844", 1600029}}) {
    fresh(); meta.base_source = s.hash; meta.osversion = s.osv; archive_it();   // selected source and osversion
    CHECK(unpack_().second.osversion == s.osv);
    fresh(); meta.base_source = s.hash; archive_it();                          // old osversion is rejected
    CHECK_FAILS(unpack_(), "Unsupported boot bundle");
  }
  {  // an altered archive fails before extraction
    fresh(); archive_it();
    { std::ofstream(bundle, std::ios::binary | std::ios::app) << "changed"; }
    CHECK_FAILS(unpack_(), "Signature verification failed");
    CHECK(count_entries(work / "staged") == 0);
  }
  {  // install into a mountpoint under the private staging directory
    fresh(); archive_it();
    auto [src, m] = unpack_();
    fs::path t = src / "mounted-be";
    fs::create_directories(t / "boot/kernel");
    write(t / "boot/kernel/kernel", "stock");
    install(t, src, m);
    verify_tree(t, m);
  }
  {  // signed archive path escape
    fresh(); archive_it({{"../../outside", "escape"}});
    CHECK_FAILS(unpack_(), "unexpected paths");
  }
  {  // signed wrong snapshot
    fresh(); meta.base_source = std::string(40, '0'); archive_it();
    CHECK_FAILS(unpack_(), "snapshot");
  }
  {  // digest mismatch
    fresh(); contents["boot/loader.efi"] = "changed after hashing";
    // metadata keeps the old hash of the original content
    Files orig = contents; orig["boot/loader.efi"] = "boot/loader.efi";
    meta.files.clear();
    for (const auto &[k, v] : orig) meta.files[k] = sha(v);
    archive_it();
    CHECK_FAILS(unpack_(), "digest mismatch");
  }
  {  // target snapshot mismatch preserves the target
    fresh(); archive_it();
    auto [src, m] = unpack_();
    auto t = target();
    write(t / "boot/kernel/kernel", "another snapshot");
    CHECK_FAILS(install(t, src, m), "snapshot");
    CHECK(!fs::exists(t / "boot/loader.efi"));
  }
  {  // target directory escape
    fresh(); archive_it();
    auto [src, m] = unpack_();
    auto t = target();
    fs::path outside = work / "outside";
    fs::create_directories(outside);
    fs::create_directory_symlink(outside, t / "boot/kernel.secure");
    CHECK_FAILS(install(t, src, m), "escapes");
    CHECK(count_entries(outside) == 0);
  }
  {  // an unsigned installed module prevents activation validation
    fresh(); archive_it();
    auto [src, m] = unpack_();
    auto t = target();
    install(t, src, m);
    write(t / "boot/modules/extra.ko", "unsigned");
    CHECK_FAILS(verify_tree(t, m), "absent from the signed inventory");
  }
  {  // optional signed firmware is required on a MacBook target
    fresh();
    std::map<std::string, std::string> payloads;
    for (const auto &n : kAppleBcm4364) payloads[n] = n;
    for (const auto &[n, d] : payloads) {
      contents["boot/manifest"] += n.substr(5) + " sha256=" + sha(d) + "\n";
      contents["boot/runtime.manifest"] += "/" + n + " sha256=" + sha(d) + "\n";
    }
    refresh_files();
    archive_it();
    auto [src, m] = unpack_();
    auto t = target();
    install(t, src, m);
    verify_tree(t, m);
    CHECK_FAILS(verify_tree(t, m, true), "Required MacBook firmware is missing");
    for (const auto &[n, d] : payloads) write(t / n, d);
    CHECK_FAILS(verify_tree(t, m, true), "provenance");
    std::ostringstream p;
    p << "{\"schema\":\"daemonarchy/apple-recovery-firmware@1\",\"model\":\"MacBookPro16,1\",\"pci_device\":\"14e4:4464\","
         "\"apple_subsystem\":\"106b:07bf\",\"recovery_image_sha256\":\"591f07a9a4a58d855a2e53b86a5f5da854a250000a66a9382adaf106c20f839b\","
         "\"files\":{";
    bool first = true;
    for (const auto &[n, d] : payloads) { p << (first ? "" : ",") << "\"" << n.substr(14) << "\":\"" << sha(d) << "\""; first = false; }
    p << "}}";
    write(t / "var/db/daemonarchy/firmware/provenance.json", p.str());
    verify_tree(t, m, true);
    write(t / payloads.begin()->first, "modified");
    CHECK_FAILS(verify_tree(t, m, true), "Signed fingerprint mismatch");
  }
  {  // unsigned MacBook firmware prevents validation
    fresh(); archive_it();
    auto [src, m] = unpack_();
    auto t = target();
    install(t, src, m);
    write(t / "boot/firmware/brcmfmac4364b3-pcie.bin", "unsigned");
    CHECK_FAILS(verify_tree(t, m), "absent from the signed inventory");
  }
  {  // command line
    const char *argv[] = {"maintenance", "verify", "b.txz", "--signature", "s", "--certificate", "c", "--root", "/x"};
    Args a;
    std::string err;
    CHECK(parse_args(9, const_cast<char **>(argv), &a, &err) && a.command == "verify" && a.root == "/x");
    const char *bad[] = {"maintenance", "stage", "b.txz", "--signature", "s", "--certificate", "c"};
    CHECK(!parse_args(7, const_cast<char **>(bad), &a, &err));
  }
  std::error_code ec;
  fs::remove_all(keys, ec);
  return failures ? 1 : 0;
}
