#include "maint.h"

#include <archive.h>
#include <archive_entry.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <regex>
#include <sstream>

#include "pkgs/sysutils/apple-firmware/applefw.h"
#include "pkgs/sysutils/daemonarchy-pkg/dnix/hash.h"
#include "pkgs/sysutils/daemonarchy-pkg/dnix/json.h"

namespace fs = std::filesystem;

namespace maint {

const std::map<std::string, int64_t> kSourceOsversions = {
    {"bdcfeac3e1cb8ce3f05c32d8a7ad3597deb48bdf", 1600028},
    {"02984cfbe95c063f130ae20d7ea6ed520df88a8f", 1600029},
    {"faac40107e936c2e133bd938ca56097d3cfed1c4", 1600029},
    {"d63d77f4eb3cc29e16510f7bdec73602e27c2844", 1600029},
    {"68512eda0d047bba542749b26e5ce1926a5c2ef1", 1600029},
    {"f6f30e8e17139e03f1262cc48a5f8acb829bb467", 1600029},
    {"06e5befc60319b8a72f746dac31e01dbe75ae702", 1600029},
    {"303b3646270ffa4bf7cec65c5c1d28bd8000cbce", 1600029},
    {"cb38d6498a24606aba3b3ca22fceedc61b31f9bf", 1600029},  // 1.5.1: virtio barrier and arm64 AP-start bound
    {"6cbe1e6a71567c05f7ec119775a60a51a9968f18", 1600032},  // 1.6 selected CURRENT source; native boot qualification remains separate
};
const std::string kBase = "bdcfeac3e1cb8ce3f05c32d8a7ad3597deb48bdf";
const std::set<std::string> kManaged = {
    "boot/kernel.secure/kernel", "boot/loader.efi", "boot/loader_normal.efi",
    "boot/manifest", "boot/manifest.sig", "boot/manifest.certs",
    "boot/runtime.manifest", "boot/runtime.manifest.sig", "boot/runtime.manifest.certs",
    "boot/lua/local.lua", "boot/lua/brand-daemonarchy.lua", "boot/daemonarchy-secureboot.conf",
    "usr/local/sbin/daemonarchy-secureboot",
};
const std::set<std::string> kAppleBcm4364 = {
    "boot/firmware/brcmfmac4364b3-pcie.bin",
    "boot/firmware/brcmfmac4364b3-pcie.txt",
    "boot/firmware/brcmfmac4364b3-pcie.clm_blob",
    "boot/firmware/brcmfmac4364b3-pcie.txcap_blob",
};

namespace {

bool hex64(const std::string &s) {
  return s.size() == 64 && s.find_first_not_of("0123456789abcdef") == std::string::npos;
}

std::string removeprefix(const std::string &s, const std::string &p) { return s.rfind(p, 0) == 0 ? s.substr(p.size()) : s; }

// ---------------------------------------------------------------- subprocesses (base tools: openssl, sysctl, kenv, efivar, bectl)

struct Run {
  int status = 255;
  std::string out, err;
};

Run run_cmd(const std::vector<std::string> &argv, bool capture_err = false, bool force_c_locale = false) {
  int po[2], pe[2];
  if (pipe(po) != 0 || pipe(pe) != 0) throw Fail("cannot create a pipe");
  pid_t pid = fork();
  if (pid < 0) throw Fail("cannot fork");
  if (pid == 0) {
    int dn = open("/dev/null", O_RDWR);
    dup2(dn, 0);
    dup2(po[1], 1);
    dup2(capture_err ? pe[1] : dn, 2);
    close(po[0]); close(po[1]); close(pe[0]); close(pe[1]);
    if (force_c_locale) setenv("LC_ALL", "C", 1);
    std::vector<char *> a;
    for (const auto &s : argv) a.push_back(const_cast<char *>(s.c_str()));
    a.push_back(nullptr);
    execvp(a[0], a.data());
    _exit(127);
  }
  close(po[1]); close(pe[1]);
  Run r;
  char buf[8192];
  ssize_t n;
  while ((n = read(po[0], buf, sizeof buf)) > 0) r.out.append(buf, size_t(n));
  while ((n = read(pe[0], buf, sizeof buf)) > 0) r.err.append(buf, size_t(n));
  close(po[0]); close(pe[0]);
  int st = 0;
  waitpid(pid, &st, 0);
  r.status = WIFEXITED(st) ? WEXITSTATUS(st) : 255;
  return r;
}

// Like subprocess.run(check=True) with output left alone: the command inherits no stdin and prints nothing here.
void check_cmd(const std::vector<std::string> &argv) {
  Run r = run_cmd(argv);
  if (r.status != 0) throw Fail("Command '" + argv[0] + "' failed with status " + std::to_string(r.status));
}

std::string output(const std::vector<std::string> &argv) {
  Run r = run_cmd(argv);
  if (r.status != 0) throw Fail("Command '" + argv[0] + "' failed with status " + std::to_string(r.status));
  std::string s = r.out;
  size_t b = s.find_first_not_of(" \t\r\n"), e = s.find_last_not_of(" \t\r\n");
  return b == std::string::npos ? "" : s.substr(b, e - b + 1);
}

struct TempDir {
  fs::path path;
  explicit TempDir(const char *prefix) {
    const char *t = std::getenv("TMPDIR");
    std::string tmpl = std::string(t && *t ? t : "/tmp") + "/" + prefix + "XXXXXX";
    std::vector<char> b(tmpl.begin(), tmpl.end());
    b.push_back(0);
    if (!mkdtemp(b.data())) throw Fail("cannot create a temporary directory");
    path = b.data();
  }
  ~TempDir() { std::error_code ec; fs::remove_all(path, ec); }
};

void copy_file_bytes(const fs::path &from, const fs::path &to) {
  std::error_code ec;
  fs::copy_file(from, to, fs::copy_options::overwrite_existing, ec);
  if (ec) throw Fail("cannot copy " + from.string() + ": " + ec.message());
}

void verify_signature(const fs::path &source, const fs::path &signature, const fs::path &certificate) {
  TempDir t("daemonarchy-verify-");
  Run pub = run_cmd({"openssl", "x509", "-in", certificate.string(), "-noout", "-pubkey"});
  if (pub.status != 0) throw Fail("Cannot read the trusted certificate");
  fs::path key = t.path / "public.pem";
  std::ofstream(key, std::ios::binary) << pub.out;
  Run v = run_cmd({"openssl", "dgst", "-sha256", "-verify", key.string(), "-signature", signature.string(), source.string()});
  if (v.status != 0) throw Fail("Signature verification failed");
}

// ---------------------------------------------------------------- archive

struct Member {
  std::string name;
  bool regular;
  int64_t size;
};

struct ArchiveReader {
  archive *a = nullptr;
  explicit ArchiveReader(const fs::path &p) {
    a = archive_read_new();
    archive_read_support_format_tar(a);
    archive_read_support_filter_xz(a);
    if (archive_read_open_filename(a, p.c_str(), 65536) != ARCHIVE_OK) {
      std::string e = archive_error_string(a) ? archive_error_string(a) : "unreadable";
      archive_read_free(a);
      throw Fail("Cannot read the bundle archive: " + e);
    }
  }
  ~ArchiveReader() { archive_read_free(a); }
};

std::vector<Member> list_members(const fs::path &bundle) {
  ArchiveReader r(bundle);
  std::vector<Member> out;
  archive_entry *e;
  int rc;
  while ((rc = archive_read_next_header(r.a, &e)) == ARCHIVE_OK || rc == ARCHIVE_WARN) {
    out.push_back({archive_entry_pathname(e), archive_entry_filetype(e) == AE_IFREG, archive_entry_size(e)});
    archive_read_data_skip(r.a);
  }
  if (rc != ARCHIVE_EOF) throw Fail("Cannot read the bundle archive");
  return out;
}

std::string read_member_data(const fs::path &bundle, const std::string &name, int64_t limit) {
  ArchiveReader r(bundle);
  archive_entry *e;
  while (archive_read_next_header(r.a, &e) == ARCHIVE_OK) {
    if (name == archive_entry_pathname(e)) {
      std::string data;
      char buf[65536];
      ssize_t n;
      while ((n = archive_read_data(r.a, buf, sizeof buf)) > 0) {
        data.append(buf, size_t(n));
        if (int64_t(data.size()) > limit) throw Fail("Bundle entries must be bounded regular files");
      }
      return data;
    }
    archive_read_data_skip(r.a);
  }
  throw Fail("Bundle member missing: " + name);
}

Metadata parse_metadata(const std::string &text) {
  const std::string bad = "Unsupported boot bundle or snapshot";
  dnix::Json j;
  try {
    j = dnix::Json::parse(text);
  } catch (const dnix::Error &) {
    throw Fail(bad);
  }
  auto num = [&](const char *k, int64_t *out) {
    const dnix::Json *v = j.find(k);
    if (!v || !v->is(dnix::Json::Int)) return false;
    *out = v->i;
    return true;
  };
  auto str = [&](const char *k, std::string *out) {
    const dnix::Json *v = j.find(k);
    if (!v || !v->is(dnix::Json::String)) return false;
    *out = v->s;
    return true;
  };
  Metadata m;
  int64_t schema = 0, proto = 0;
  const dnix::Json *files = j.find("files");
  if (!j.is(dnix::Json::Object) || !files || !files->is(dnix::Json::Object) || !num("schema", &schema) || schema != 1 ||
      !num("loader_protocol", &proto) || proto != 1 || !str("base_source", &m.base_source) || !num("osversion", &m.osversion) ||
      !str("stock_kernel_sha256", &m.stock_kernel_sha256))
    throw Fail(bad);
  auto src = kSourceOsversions.find(m.base_source);
  if (src == kSourceOsversions.end() || m.osversion != src->second || !hex64(m.stock_kernel_sha256) ||
      files->o.size() != kManaged.size())
    throw Fail(bad);
  for (const auto &[k, v] : files->o) {
    if (!kManaged.count(k) || !v.is(dnix::Json::String) || !hex64(v.s)) throw Fail(bad);
    m.files[k] = v.s;
  }
  return m;
}

Metadata unpack_snapshot(const fs::path &bundle, const fs::path &signature, const fs::path &certificate,
                         const fs::path &destination) {
  // Verify the complete archive before parsing even its metadata or paths.
  verify_signature(bundle, signature, certificate);
  auto members = list_members(bundle);
  std::set<std::string> names;
  for (const auto &m : members) names.insert(m.name);
  std::set<std::string> want = kManaged;
  want.insert("bundle.json");
  if (names != want || names.size() != members.size()) throw Fail("Bundle contains missing, duplicate or unexpected paths");
  for (const auto &m : members)
    if (!m.regular || m.size > int64_t(256) * 1024 * 1024) throw Fail("Bundle entries must be bounded regular files");
  Metadata meta = parse_metadata(read_member_data(bundle, "bundle.json", int64_t(256) * 1024 * 1024));
  for (const auto &m : members) {
    fs::path path = destination / m.name;
    fs::create_directories(path.parent_path());
    std::string data = read_member_data(bundle, m.name, int64_t(256) * 1024 * 1024);
    std::ofstream(path, std::ios::binary) << data;
    chmod(path.c_str(), 0644);
    if (m.name != "bundle.json" && digest(path) != meta.files.at(m.name)) throw Fail("Bundle digest mismatch: " + m.name);
  }
  return meta;
}

// Path components of ROOT are a prefix of those of P.
bool is_relative_to(const fs::path &p, const fs::path &root) {
  auto pi = p.begin();
  for (auto ri = root.begin(); ri != root.end(); ++ri, ++pi) {
    if (ri->empty()) continue;  // trailing separator
    if (pi == p.end() || *pi != *ri) return false;
  }
  return true;
}

fs::path inside(const fs::path &root, const std::string &relative) {
  fs::path path = root / relative;
  std::error_code ec;
  fs::path resolved = fs::weakly_canonical(path, ec);
  if (ec || !is_relative_to(resolved, root)) throw Fail("Path escapes installation: " + relative);
  return path;
}

fs::path resolve_strict(const fs::path &p) {
  std::error_code ec;
  fs::path r = fs::canonical(p, ec);
  if (ec) throw Fail("No such file or directory: " + p.string());
  return r;
}

bool path_exists(const fs::path &p) { return fs::exists(p); }  // follows symlinks, like Path.exists()

std::vector<std::string> lines_of(const fs::path &p) {
  std::ifstream in(p);
  if (!in) throw Fail("Cannot read " + p.string());
  std::vector<std::string> out;
  for (std::string l; std::getline(in, l);) {
    if (!l.empty() && l.back() == '\r') l.pop_back();  // splitlines also splits on \r
    out.push_back(l);
  }
  return out;
}

bool manifest_line(const std::string &line, std::string *name, std::string *hash) {
  static const std::regex re(R"((\S+) sha256=([0-9a-f]{64}))");
  std::smatch m;
  if (!std::regex_match(line, m, re)) return false;
  *name = m[1];
  *hash = m[2];
  return true;
}

bool starts_with(const std::string &s, const std::string &p) { return s.rfind(p, 0) == 0; }
bool ends_with(const std::string &s, const std::string &p) {
  return s.size() >= p.size() && s.compare(s.size() - p.size(), p.size(), p) == 0;
}

bool has_dotdot(const std::string &rel) {
  for (const auto &c : fs::path(rel))
    if (c == "..") return true;
  return false;
}

void native_root() {
  struct utsname u;
  if (uname(&u) != 0 || std::string(u.sysname) != "FreeBSD" || geteuid() != 0)
    throw Fail("This command requires root on native FreeBSD");
}

void status() {
  native_root();
  std::string method = output({"sysctl", "-n", "machdep.bootmethod"});
  std::string kernel = output({"kenv", "kernelname"});
  std::string policy;
  {
    Run r = run_cmd({"sysctl", "-n", "security.mac.veriexec.state"});
    if (r.status != 0) {
      policy = "absent";
    } else {
      size_t b = r.out.find_first_not_of(" \t\r\n"), e = r.out.find_last_not_of(" \t\r\n");
      policy = b == std::string::npos ? "" : r.out.substr(b, e - b + 1);
    }
  }
  std::string firmware = "unavailable (BIOS)";
  if (method == "UEFI") {
    Run p = run_cmd({"efivar", "-p", "-N", "-b", "-n", "8be4df61-93ca-11d2-aa0d-00e098032b8c-SecureBoot"}, true, true);
    if (p.status != 0) {
      if (p.err.find("No such file or directory") == std::string::npos) throw Fail("Cannot read firmware Secure Boot state");
      firmware = "unavailable (no SecureBoot variable)";
    } else {
      if (p.out != std::string(1, '\0') && p.out != "\x01") throw Fail("Firmware returned an unknown Secure Boot state");
      firmware = p.out == "\x01" ? "enforced" : "disabled";
    }
  }
  std::cout << "Firmware Secure Boot: " << firmware << "\nKernel: " << kernel << "\nModule policy: " << policy << "\n";
  if (firmware == "enforced") {
    std::set<std::string> have;
    std::istringstream in(policy);
    for (std::string w; in >> w;) have.insert(w);
    bool ok = have.count("loaded") && have.count("active") && have.count("enforce") && have.count("locked") &&
              ends_with(kernel, "/boot/kernel.secure/kernel");
    if (!ok) throw Fail("Enforced firmware did not boot the complete verified profile");
  }
}

}  // namespace

std::string digest(const fs::path &file) {
  std::ifstream in(file, std::ios::binary);
  if (!in) throw Fail("No such file or directory: " + file.string());
  dnix::Sha256 h;
  std::vector<char> buf(1 << 20);
  while (in.read(buf.data(), std::streamsize(buf.size())) || in.gcount() > 0) h.update(buf.data(), size_t(in.gcount()));
  return dnix::hex(h.finish());
}

Metadata unpack(const fs::path &bundle, const fs::path &signature, const fs::path &certificate, const fs::path &destination) {
  TempDir t("daemonarchy-input-");
  fs::path frozen = t.path / "bundle.txz", frozen_sig = t.path / "bundle.sig", frozen_cert = t.path / "certificate.pem";
  copy_file_bytes(bundle, frozen);
  copy_file_bytes(signature, frozen_sig);
  copy_file_bytes(certificate, frozen_cert);
  return unpack_snapshot(frozen, frozen_sig, frozen_cert, destination);
}

void verify_firmware_stage(const fs::path &staged, const fs::path &directory) {
  std::error_code ec;
  if (directory.empty() || fs::is_symlink(directory, ec))
    throw Fail("A private, non-symlinked firmware stage is required");
  fs::path dir = resolve_strict(directory);
  try {
    applefw::verify_stage(dir, "MacBookPro16,1", applefw::production(), std::cout);
  } catch (const applefw::Refused &e) {
    throw Fail(e.what());
  }
  std::map<std::string, std::map<std::string, std::string>> signed_;
  for (const char *manifest : {"boot/manifest", "boot/runtime.manifest"}) {
    std::map<std::string, std::string> entries;
    for (const auto &line : lines_of(staged / manifest)) {
      std::string name, hash;
      if (!manifest_line(line, &name, &hash)) throw Fail(std::string("Malformed signed manifest: ") + manifest);
      if (entries.count(name)) throw Fail(std::string("Duplicate signed manifest entry: ") + manifest);
      entries[name] = hash;
    }
    signed_[manifest] = entries;
  }
  for (const auto &relative : kAppleBcm4364) {
    std::string name = removeprefix(relative, "boot/firmware/");
    std::string expected = digest(dir / name);
    auto a = signed_["boot/manifest"].find("firmware/" + name);
    auto b = signed_["boot/runtime.manifest"].find("/boot/firmware/" + name);
    if (a == signed_["boot/manifest"].end() || a->second != expected || b == signed_["boot/runtime.manifest"].end() ||
        b->second != expected)
      throw Fail("Private MacBook firmware differs from the signed release: " + name);
  }
}

void verify_tree(const fs::path &root_in, const Metadata &m, bool require_apple) {
  fs::path root = resolve_strict(root_in);
  if (digest(inside(root, "boot/kernel/kernel")) != m.stock_kernel_sha256)
    throw Fail("Stock kernel differs from the bundle's qualified snapshot");
  for (const auto &[name, expected] : m.files)
    if (digest(inside(root, name)) != expected) throw Fail("Managed boot file mismatch: " + name);
  std::map<std::string, std::string> boot_fp, runtime_fp;
  struct M { const char *manifest, *prefix; };
  for (const M &mf : {M{"boot/manifest", "boot/"}, M{"boot/runtime.manifest", ""}}) {
    for (const auto &line : lines_of(inside(root, mf.manifest))) {
      std::string name, expected;
      if (!manifest_line(line, &name, &expected)) throw Fail(std::string("Malformed manifest entry in ") + mf.manifest);
      size_t first = name.find_first_not_of('/');
      std::string relative = mf.prefix + (first == std::string::npos ? "" : name.substr(first));
      if (has_dotdot(relative) || !starts_with(relative, "boot/")) throw Fail("Manifest path escapes /boot");
      fs::path path = inside(root, relative);
      if (require_apple && kAppleBcm4364.count(relative) && !path_exists(path))
        throw Fail("Required MacBook firmware is missing: " + relative);
      // Shared media can omit signed files for other hardware. A MacBook target explicitly requires its four signed board
      // files below.
      if (!path_exists(path) && ((starts_with(relative, "boot/modules/") && ends_with(relative, ".ko")) ||
                                 (kAppleBcm4364.count(relative) && !require_apple)))
        continue;
      if (digest(path) != expected) throw Fail("Signed fingerprint mismatch: " + relative);
      (std::string(mf.manifest) == "boot/manifest" ? boot_fp : runtime_fp)[relative] = expected;
    }
  }
  if (require_apple) {
    for (const auto &n : kAppleBcm4364)
      if (!boot_fp.count(n)) throw Fail("MacBook firmware is absent from the signed boot inventory");
    for (const auto &n : kAppleBcm4364)
      if (!runtime_fp.count(n) || runtime_fp[n] != boot_fp[n])
        throw Fail("MacBook firmware is absent from the signed runtime inventory");
    fs::path prov = inside(root, "var/db/daemonarchy/firmware/provenance.json");
    std::error_code ec;
    if (fs::is_symlink(prov, ec) || !fs::is_regular_file(prov) || fs::file_size(prov) > 16384)
      throw Fail("MacBook firmware provenance is missing or invalid");
    std::ifstream in(prov);
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const std::string bad = "MacBook firmware provenance differs from the signed files";
    dnix::Json rec;
    try { rec = dnix::Json::parse(text); } catch (const dnix::Error &) { throw Fail(bad); }
    auto is_str = [&](const char *k, const std::string &want) {
      const dnix::Json *v = rec.find(k);
      return v && v->is(dnix::Json::String) && v->s == want;
    };
    const dnix::Json *files = rec.find("files");
    if (!rec.is(dnix::Json::Object) || !is_str("schema", "daemonarchy/apple-recovery-firmware@1") ||
        !is_str("model", "MacBookPro16,1") || !is_str("pci_device", "14e4:4464") ||
        !is_str("apple_subsystem", "106b:07bf") || !is_str("recovery_image_sha256", applefw::production().image_sha256) ||
        !files || !files->is(dnix::Json::Object) || files->o.size() != kAppleBcm4364.size())
      throw Fail(bad);
    for (const auto &n : kAppleBcm4364) {
      const dnix::Json *h = files->find(removeprefix(n, "boot/firmware/"));
      if (!h || !h->is(dnix::Json::String) || h->s != boot_fp[n]) throw Fail(bad);
    }
  }
  std::error_code ec;
  fs::path fw = root / "boot/firmware";
  if (fs::is_directory(fw, ec))
    for (const auto &e : fs::directory_iterator(fw)) {
      std::string n = e.path().filename().string();
      if (starts_with(n, "brcmfmac4364b3-pcie.")) {
        std::string relative = fs::relative(e.path(), root).generic_string();
        if (!boot_fp.count(relative)) throw Fail("Installed firmware is absent from the signed inventory: " + relative);
      }
    }
  fs::path mods = root / "boot/modules";
  if (fs::is_directory(mods, ec))
    for (const auto &e : fs::directory_iterator(mods)) {
      if (e.path().extension() == ".ko") {
        std::string relative = fs::relative(e.path(), root).generic_string();
        if (!boot_fp.count(relative)) throw Fail("Installed module is absent from the signed inventory: " + relative);
      }
    }
  fs::path boot = root / "boot";
  if (fs::is_directory(boot, ec))
    for (auto it = fs::recursive_directory_iterator(boot); it != fs::recursive_directory_iterator(); ++it) {
      if (starts_with(it->path().filename().string(), "loader.ve.")) {
        bool efi = false;
        for (const auto &c : fs::relative(it->path(), boot)) efi = efi || c == "efi";
        if (!efi) throw Fail("Verification-control files are forbidden");
      }
    }
}

void install(const fs::path &root_in, const fs::path &staged, const Metadata &m, bool require_apple) {
  fs::path root = resolve_strict(root_in);
  if (root == "/" || is_relative_to(resolve_strict(staged), root))
    throw Fail("Install only into an offline target or mounted boot environment");
  if (digest(inside(root, "boot/kernel/kernel")) != m.stock_kernel_sha256)
    throw Fail("Target stock kernel does not match the qualified snapshot");
  for (const auto &name : kManaged) {
    fs::path target = inside(root, name);
    fs::create_directories(target.parent_path());
    // Replace rather than following an existing file symlink.
    fs::path temporary = target;
    temporary += ".daemonarchy-new";
    std::error_code ec;
    if (fs::exists(fs::symlink_status(temporary, ec))) throw Fail("Pending temporary file already exists: " + temporary.string());
    copy_file_bytes(staged / name, temporary);
    chmod(temporary.c_str(), name == "usr/local/sbin/daemonarchy-secureboot" ? 0755 : 0644);
    fs::rename(temporary, target);
  }
  verify_tree(root, m, require_apple);
}

bool parse_args(int argc, char **argv, Args *a, std::string *error) {
  static const std::set<std::string> commands = {"status", "verify", "install", "stage", "activate", "firmware-stage"};
  bool have_root = false;
  (void)have_root;
  for (int i = 1; i < argc; i++) {
    std::string f = argv[i];
    auto value = [&](fs::path *out) {
      if (i + 1 >= argc) return false;
      *out = argv[++i];
      return true;
    };
    fs::path v;
    if (f == "--signature") { if (!value(&a->signature)) { *error = "--signature needs a value"; return false; } }
    else if (f == "--certificate") { if (!value(&a->certificate)) { *error = "--certificate needs a value"; return false; } }
    else if (f == "--root") { if (!value(&a->root)) { *error = "--root needs a value"; return false; } }
    else if (f == "--firmware-stage") { if (!value(&a->firmware_stage)) { *error = "--firmware-stage needs a value"; return false; } }
    else if (f == "--environment") { if (!value(&v)) { *error = "--environment needs a value"; return false; } a->environment = v.string(); }
    else if (f == "--require-apple-bcm4364") a->require_apple_bcm4364 = true;
    else if (!f.empty() && f[0] == '-') { *error = "unrecognized argument " + f; return false; }
    else if (a->command.empty()) a->command = f;
    else if (a->bundle.empty()) a->bundle = f;
    else { *error = "unexpected argument " + f; return false; }
  }
  if (!commands.count(a->command)) { *error = "command must be one of status, verify, install, stage, activate, firmware-stage"; return false; }
  if (a->command != "status" && (a->bundle.empty() || a->signature.empty() || a->certificate.empty())) {
    *error = "A bundle, --signature and --certificate are required";
    return false;
  }
  if ((a->command == "stage" || a->command == "activate") && a->environment.empty()) { *error = "--environment is required"; return false; }
  if (a->command == "firmware-stage" && a->firmware_stage.empty()) { *error = "--firmware-stage is required"; return false; }
  return true;
}

int run(const Args &a) {
  try {
    if (a.command == "status") {
      status();
      return 0;
    }
    TempDir t("daemonarchy-bundle-");
    fs::path staged = t.path;
    Metadata meta = unpack(resolve_strict(a.bundle), resolve_strict(a.signature), resolve_strict(a.certificate), staged);
    if (a.command == "firmware-stage") {
      verify_firmware_stage(staged, a.firmware_stage);
      std::cout << "PASS: private MacBook firmware matches the signed boot inventory\n";
    } else if (a.command == "verify") {
      verify_tree(a.root, meta, a.require_apple_bcm4364);
      std::cout << "PASS: signed bundle and installed boot files match\n";
    } else if (a.command == "install") {
      install(a.root, staged, meta, a.require_apple_bcm4364);
      std::cout << "PASS: offline boot profile installed and validated; EFI setup remains required\n";
    } else {
      native_root();
      const std::string &be = a.environment;
      static const std::regex re("[A-Za-z0-9][A-Za-z0-9_.-]{0,62}");
      if (!std::regex_match(be, re)) throw Fail("Use a simple boot environment name");
      if (a.command == "stage") check_cmd({"bectl", "create", "-r", be});  // no running /boot writes, no activation
      fs::path mountpoint = staged / "mounted-be";
      fs::create_directory(mountpoint);
      check_cmd({"bectl", "mount", be, mountpoint.string()});
      try {
        if (a.command == "stage") install(mountpoint, staged, meta, a.require_apple_bcm4364);
        else verify_tree(mountpoint, meta, a.require_apple_bcm4364);
      } catch (...) {
        check_cmd({"bectl", "unmount", be});
        throw;
      }
      check_cmd({"bectl", "unmount", be});
      if (a.command == "activate") {
        // The installed EFI entry must use the qualified pool selector.
        std::string pool = output({"kenv", "daemonarchy_rootpool"});
        if (pool.empty() || pool.find_first_not_of("0123456789") != std::string::npos)
          throw Fail("EFI active-boot-environment selection has not been configured");
        check_cmd({"bectl", "activate", be});
        std::cout << "Validated and activated " << be << "; previous environment retained; reboot manually\n";
      } else {
        std::cout << "Validated " << be << "; current boot selection unchanged. Activate separately after review\n";
      }
    }
  } catch (const std::exception &e) {
    std::cerr << "Maintenance failed; boot selection was not changed: " << e.what() << "\n";
    return 1;
  }
  return 0;
}

}  // namespace maint
