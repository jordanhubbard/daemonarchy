// SPDX-License-Identifier: BSD-2-Clause
// Port of tests/platform-boot.py: staging, the installer handoff and the producer refusals, on regular-file fixtures with a
// nonbootable loader. These do not qualify Pi booting. Every refusal must leave its destination exactly as it was.
#include <archive.h>
#include <archive_entry.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <sstream>

#include "system/platform-boot/platform_boot.h"

namespace fs = std::filesystem;
using namespace platform_boot;

static int failures = 0;
static int checks = 0;
#define CHECK(...) do { ++checks; if (!(__VA_ARGS__)) { fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #__VA_ARGS__); ++failures; } } while (0)

static std::string slurp(const fs::path &p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }
static void put(const fs::path &p, const std::string &data) {
  fs::create_directories(p.parent_path());
  fs::remove(p);
  std::ofstream f(p, std::ios::binary);
  f << data;
}
static std::map<std::string, std::string> snapshot(const fs::path &root) {
  std::map<std::string, std::string> s;
  if (!fs::exists(root)) return s;
  for (auto &e : fs::recursive_directory_iterator(root, fs::directory_options::none)) {
    std::string rel = fs::relative(e.path(), root).string();
    s[rel] = e.is_symlink() ? "link:" + fs::read_symlink(e.path()).string() : e.is_regular_file() ? "file:" + slurp(e.path()) : "dir";
  }
  return s;
}

struct Member { std::string name; std::string data; bool dir = false; bool link = false; };
static std::string make_zip(const fs::path &path, const std::vector<Member> &members) {
  struct archive *a = archive_write_new();
  archive_write_set_format_zip(a);
  archive_write_open_filename(a, path.c_str());
  for (auto &m : members) {
    struct archive_entry *e = archive_entry_new();
    archive_entry_set_pathname(e, m.name.c_str());
    archive_entry_set_filetype(e, m.dir ? AE_IFDIR : m.link ? AE_IFLNK : AE_IFREG);
    archive_entry_set_perm(e, m.link ? 0777 : 0644);
    if (m.link) archive_entry_set_symlink(e, m.data.c_str());
    if (!m.dir && !m.link) archive_entry_set_size(e, static_cast<la_int64_t>(m.data.size()));
    archive_write_header(a, e);
    if (!m.dir && !m.link && !m.data.empty()) archive_write_data(a, m.data.data(), m.data.size());
    archive_entry_free(e);
  }
  archive_write_close(a);
  archive_write_free(a);
  return digest(slurp(path));
}

static std::string fixture_loader() {
  std::string l(128, '\0');
  l[0] = 'M'; l[1] = 'Z'; l[60] = 64;
  l.replace(64, 6, std::string("PE\0\0\x64\xaa", 6));
  return l;
}
static std::string x64(std::string l) { l[68] = 0x64; l[69] = static_cast<char>(0x86); return l; }

using Payload = std::map<std::string, std::string>;
static Payload pi4_payload() {
  Payload p;
  for (auto n : {"RPI_EFI.fd", "start4.elf", "fixup4.dat", "bcm2711-rpi-4-b.dtb"}) p[n] = std::string(n) + "\n";
  p["config.txt"] = "arm_64bit=1\r\nenable_gic=1\r\narmstub=RPI_EFI.fd\r\ndtoverlay=upstream-pi4\r\n";
  p["overlays/upstream-pi4.dtbo"] = "fixture overlay";
  p["firmware/LICENCE.txt"] = "fixture licence";
  return p;
}
static std::vector<Member> members(const Payload &p) {
  std::vector<Member> m = {{"overlays/", "", true}, {"firmware/", "", true}};
  for (auto &kv : p) m.push_back({kv.first, kv.second});
  return m;
}

struct World {
  fs::path root, target, bundle, zip;
  std::string zip_hash, loader = fixture_loader();
  Bound bound;
};

static void make_world(const fs::path &root, const std::string &loader) {
  put(root / "usr/local/share/daemonarchy-installer/ABI", ABI);
  put(root / "boot/loader.efi", loader);
  put(root / "boot/kernel/kernel", "fixture kernel");
  put(root / LIBEXEC / "platform-boot", "helper program bytes");
  put(root / LIBEXEC / "install", "#!/bin/sh\ninstaller\n");
}
static Bound bound_for(const fs::path &root) { return {(root / LIBEXEC / "platform-boot").string(), (root / LIBEXEC / "install").string()}; }

static void make_target(const fs::path &target, const std::string &loader) {
  put(target / "boot/loader.efi", loader);
  put(target / "boot/efi/EFI/BOOT/BOOTAA64.EFI", loader);
  put(target / "boot/efi/EFI/FreeBSD/loader.efi", loader);
}

static void unlock(const fs::path &root) {
  if (!fs::exists(root)) return;
  chmod(root.c_str(), 0755);
  for (auto &e : fs::recursive_directory_iterator(root)) if (!e.is_symlink()) chmod(e.path().c_str(), e.is_directory() ? 0755 : 0644);
}

template <class F> static bool refuses(F &&f, const std::string &needle = "") {
  try { f(); } catch (const Error &e) { return needle.empty() || std::string(e.what()).find(needle) != std::string::npos; } catch (...) { return false; }
  return false;
}
// The operation must throw and the tree must be unchanged.
template <class F> static bool refuses_intact(const fs::path &tree, F &&f, const std::string &needle = "") {
  auto before = snapshot(tree);
  bool threw = refuses(f, needle);
  return threw && snapshot(tree) == before;
}

int main() {
  char tmpl[] = "/tmp/platform_boot_test_XXXXXX";
  fs::path base = mkdtemp(tmpl);
  std::string loader = fixture_loader();
  Payload payload = pi4_payload();
  fs::path zip = base / "RPi4_UEFI_Firmware_fixture.zip";
  std::string zip_hash = make_zip(zip, members(payload));
  fs::path world0 = base / "world0";
  make_world(world0, loader);
  Manifest manifest = stage(world0.string(), zip.string(), zip_hash, "pi4");

  int n = 0;
  auto fresh = [&]() {
    World w;
    fs::path dir = base / ("case" + std::to_string(++n));
    w.root = dir / "world";
    w.target = dir / "target";
    fs::create_directories(dir);
    fs::copy(world0, w.root, fs::copy_options::recursive | fs::copy_options::copy_symlinks);
    unlock(w.root);
    w.bundle = w.root / RELATIVE;
    make_target(w.target, loader);
    w.zip = zip;
    w.zip_hash = zip_hash;
    w.loader = loader;
    w.bound = bound_for(w.root);
    return w;
  };
  auto bundle_path = [&](World &w) { return w.bundle.string(); };
  auto do_install = [&](World &w, bool shared = false, std::string abi = ABI) {
    return install(bundle_path(w), w.target.string(), abi, shared, std::nullopt, w.bound);
  };
  auto rewrite = [&](World &w, const std::string &from, const std::string &to) {
    std::string text = slurp(w.bundle / "manifest.json");
    size_t at = text.find(from);
    CHECK(at != std::string::npos);
    if (at != std::string::npos) text.replace(at, from.size(), to);
    put(w.bundle / "manifest.json", text);
  };

  // Staging binds the source files and the live installer.
  {
    World w = fresh();
    CHECK(manifest.source.name == zip.filename().string());
    CHECK(manifest.source.bytes == static_cast<int64_t>(fs::file_size(zip)));
    CHECK(manifest.source.sha256 == zip_hash);
    CHECK(manifest.files.size() == payload.size());
    for (auto &[name, data] : payload) {
      CHECK(slurp(world0 / RELATIVE / "files" / name) == data);
      CHECK(manifest.files.at(name).second == digest(data));
    }
    CHECK(manifest.helper_sha256 == digest(slurp(world0 / LIBEXEC / "platform-boot")));
    CHECK(manifest.installer_sha256 == digest(slurp(world0 / LIBEXEC / "install")));
    for (auto &kv : manifest.files) CHECK(kv.first.rfind("EFI", 0) != 0);
    Manifest again = load(bundle_path(w), ABI, false, std::nullopt, w.bound);
    CHECK(manifest_json(again, false) == manifest_json(manifest, false));
    // The staged tree is read-only.
    struct stat st;
    stat((world0 / RELATIVE / "files/start4.elf").c_str(), &st);
    CHECK((st.st_mode & 0777) == 0444);
  }

  auto stage_refuses = [&](const std::string &label, const fs::path &firmware, const std::string &pin,
                           const std::function<void(World &)> &mutate = nullptr, const std::string &needle = "") {
    World w = fresh();
    fs::remove_all(w.bundle);
    if (mutate) mutate(w);
    bool ok = refuses_intact(w.root, [&] { stage(w.root.string(), firmware.string(), pin, "pi4"); }, needle);
    if (!ok) fprintf(stderr, "stage refusal case: %s\n", label.c_str());
    CHECK(ok);
  };
  stage_refuses("wrong pin", zip, std::string(64, '0'), nullptr, "differs from its pin");
  stage_refuses("no pin", zip, "", nullptr, "pin is required");
  stage_refuses("amd64 root", zip, zip_hash, [](World &w) { put(w.root / "usr/local/share/daemonarchy-installer/ABI", "FreeBSD:16:amd64"); }, "aarch64 live root");
  stage_refuses("x64 loader", zip, zip_hash, [&](World &w) { put(w.root / "boot/loader.efi", x64(loader)); }, "AArch64 PE");
  stage_refuses("no helper", zip, zip_hash, [](World &w) { fs::remove(w.root / LIBEXEC / "platform-boot"); });
  {
    World w = fresh();  // an existing bundle is never replaced
    CHECK(refuses_intact(w.root, [&] { stage(w.root.string(), zip.string(), zip_hash, "pi4"); }, "already exists"));
  }
  auto zip_refused = [&](const std::string &label, std::vector<Member> m, const std::string &needle = "") {
    fs::path bad = base / ("bad-" + label + ".zip");
    std::string pin = make_zip(bad, m);
    stage_refuses(label, bad, pin, nullptr, needle);
  };
  {
    auto m = members(payload);
    m.erase(std::remove_if(m.begin(), m.end(), [](const Member &x) { return x.name == "start4.elf"; }), m.end());
    zip_refused("missing", m, "start4.elf");
    auto t = members(payload); t.push_back({"../outside", "x"}); zip_refused("traversal", t, "unsafe");
    auto o = members(payload); o.push_back({"EFI/BOOT/BOOTAA64.EFI", loader}); zip_refused("outside", o, "outside");
    auto c = members(payload); c.push_back({"overlays/UPSTREAM-pi4.dtbo", "alias"}); zip_refused("alias", c, "duplicate");
    auto cfg = payload; cfg["config.txt"] += "armstub=other.fd\n";
    zip_refused("config", members(cfg), "does not select");
    auto l = members(payload); l.push_back({"overlays/link.dtbo", "/etc/passwd", false, true}); zip_refused("symlink", l, "special member");
    auto dir_override = payload; dir_override["config.txt"] = "arm_64bit=1\nenable_gic=1\narmstub=RPI_EFI.fd\nbogus=1\n";
    zip_refused("directive", members(dir_override), "unsupported");
    auto missing_overlay = payload; missing_overlay.erase("overlays/upstream-pi4.dtbo");
    zip_refused("overlay", members(missing_overlay), "overlay missing");
  }
  {
    fs::path bad = base / "notzip.zip";
    put(bad, "not a zip");
    stage_refuses("not a zip", bad, digest("not a zip"), nullptr, "unreadable");
  }

  // Installation.
  {
    World w = fresh();
    auto original = snapshot(w.bundle);
    auto efi = snapshot(w.target / "boot/efi/EFI");
    std::string report = do_install(w);
    CHECK(report.find("\"physical_boot_qualified\": false") != std::string::npos);
    CHECK(report.find(zip_hash) != std::string::npos);
    for (auto &[name, data] : payload) {
      CHECK(slurp(w.target / "boot/efi" / name) == data);
      CHECK(report.find("\"" + name + "\"") != std::string::npos);
    }
    CHECK(snapshot(w.target / "boot/efi/EFI") == efi);
    CHECK(snapshot(w.bundle) == original);
  }
  {
    World w = fresh();  // the target's loader comes from base.txz; only its own consistency matters
    std::string other = loader + "base.txz build";
    put(w.target / "boot/loader.efi", other);
    put(w.target / "boot/efi/EFI/BOOT/BOOTAA64.EFI", other);
    CHECK(do_install(w).find(digest(other)) != std::string::npos);
  }
  auto refuse_install = [&](const std::string &label, const std::function<void(World &)> &mutate, const std::string &needle = "",
                            const std::function<std::string(World &)> &run = nullptr) {
    World w = fresh();
    mutate(w);
    bool ok = refuses_intact(w.target, [&] { run ? run(w) : do_install(w); }, needle);
    if (!ok) fprintf(stderr, "install refusal case: %s\n", label.c_str());
    CHECK(ok);
  };
  refuse_install("fallback mismatch", [&](World &w) { put(w.target / "boot/efi/EFI/BOOT/BOOTAA64.EFI", loader + "x"); }, "differs from the installed loader");
  refuse_install("target loader not arm", [&](World &w) {
    put(w.target / "boot/loader.efi", x64(loader));
    put(w.target / "boot/efi/EFI/BOOT/BOOTAA64.EFI", x64(loader));
  }, "AArch64");
  refuse_install("corruption", [&](World &w) { put(w.bundle / "files/start4.elf", "corrupt"); }, "digest mismatch");
  refuse_install("wrong abi", [](World &) {}, "aarch64", [&](World &w) { return do_install(w, false, "FreeBSD:16:amd64"); });
  refuse_install("shared", [](World &) {}, "shared ESP", [&](World &w) { return do_install(w, true); });
  refuse_install("preexisting", [&](World &w) { put(w.target / "boot/efi/config.txt", "preserve"); }, "preexisting");
  refuse_install("source symlink", [&](World &w) {
    fs::remove(w.bundle / "files/start4.elf");
    fs::create_symlink(w.target / "boot/loader.efi", w.bundle / "files/start4.elf");
  });
  refuse_install("unmanifested", [&](World &w) { put(w.bundle / "files/overlays/extra.dtbo", "extra"); }, "unmanifested");
  refuse_install("implementation digest", [&](World &w) { put(w.root / LIBEXEC / "platform-boot", "different helper"); }, "implementation differs");
  refuse_install("installer digest", [&](World &w) { put(w.root / LIBEXEC / "install", "different installer"); }, "implementation differs");
  refuse_install("duplicate key", [&](World &w) {
    std::string t = slurp(w.bundle / "manifest.json");
    put(w.bundle / "manifest.json", "{\"schema\":\"duplicate\"," + t.substr(1));
  }, "duplicate");
  refuse_install("old schema", [&](World &w) { rewrite(w, "payload@2", "payload@1"); }, "unsupported platform firmware manifest");
  refuse_install("manifest traversal", [&](World &w) { rewrite(w, "\"start4.elf\"", "\"../outside\""); }, "");
  refuse_install("missing overlay", [&](World &w) { fs::remove(w.bundle / "files/overlays/upstream-pi4.dtbo"); });
  refuse_install("truncated manifest", [&](World &w) { put(w.bundle / "manifest.json", "{"); }, "unsupported");
  refuse_install("fifo", [&](World &w) { fs::remove(w.bundle / "files/start4.elf"); mkfifo((w.bundle / "files/start4.elf").c_str(), 0644); },
                 "bounded regular platform firmware file required");
  {
    World w = fresh();  // a parent of the ESP that is a symlink is never followed
    fs::rename(w.target / "boot/efi", w.target / "../external");
    fs::create_directory_symlink(w.target / "../external", w.target / "boot/efi");
    auto external = snapshot(w.target / ".." / "external");
    CHECK(refuses([&] { do_install(w); }));
    CHECK(snapshot(w.target / ".." / "external") == external);
  }
  {
    World w = fresh();  // the machine product must match the medium's board
    CHECK(refuses([&] { install(bundle_path(w), w.target.string(), ABI, false, std::string("Raspberry Pi 5 Model B"), w.bound); }, "carries Pi 4 firmware"));
    CHECK(refuses([&] { load(bundle_path(w), ABI, false, std::string("Unknown Board"), w.bound); }, "carries Pi 4 firmware"));
    CHECK(!refuses([&] { load(bundle_path(w), ABI, false, std::string("Raspberry Pi 400"), w.bound); }));
    CHECK(product_board("Raspberry Pi 5 Model B") == std::optional<std::string>("pi5"));
    CHECK(!product_board("Nothing"));
  }
  {
    World w = fresh();  // the host root is never an installation target
    CHECK(refuses([&] { install(bundle_path(w), "/", ABI, false, std::nullopt, w.bound); }));
  }
  // The Pi 5 payload: three files, and the clock is left to the firmware (force_turbo=0).
  {
    Payload p5;
    p5["RPI_EFI.fd"] = "efi";
    p5["bcm2712-rpi-5-b.dtb"] = "dtb";
    p5["config.txt"] = "armstub=RPI_EFI.fd\r\nforce_turbo=1\r\nframebuffer_depth=32\n";
    fs::path z5 = base / "rpi5.zip";
    std::string pin = make_zip(z5, members(p5));
    fs::path world5 = base / "world5";
    make_world(world5, loader);
    Manifest m5 = stage(world5.string(), z5.string(), pin, "pi5");
    CHECK(m5.platform == "pi5-uefi");
    std::string cfg = slurp(world5 / RELATIVE / "files/config.txt");
    CHECK(cfg == "armstub=RPI_EFI.fd\r\nforce_turbo=0\r\nframebuffer_depth=32\n");
    CHECK(refuses([&] { stage((base / "w5b").string(), z5.string(), pin, "pi5"); }));
    World w = fresh();
    CHECK(refuses([&] { stage(w.root.string(), z5.string(), pin, "pi4"); }));
    CHECK(refuses([&] { board_spec("pi3"); }, "unsupported Raspberry Pi board"));
    auto twice = p5;
    twice["config.txt"] += "force_turbo=1\n";
    fs::path z6 = base / "rpi5b.zip";
    std::string pin6 = make_zip(z6, members(twice));
    fs::path world6 = base / "world6";
    make_world(world6, loader);
    CHECK(refuses([&] { stage(world6.string(), z6.string(), pin6, "pi5"); }, "exactly once"));
  }
  // The manifest on disk and the command output share one shape: sorted keys.
  {
    std::string compact = manifest_json(manifest, false);
    CHECK(compact.rfind("{\"ABI\": \"FreeBSD:16:aarch64\", \"files\": {", 0) == 0);
    CHECK(slurp(world0 / RELATIVE / "manifest.json") == manifest_json(manifest, true) + "\n");
  }
  for (auto &e : {base / "world0", base / "world5"}) unlock(e);
  fs::remove_all(base);
  return failures ? 1 : (std::cout << "platform_boot_test: ok (" << checks << " checks)\n", 0);
}
