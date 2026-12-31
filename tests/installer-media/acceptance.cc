// Installer-medium acceptance under QEMU/OVMF: the real interactive installer, a pre-existing 'Windows' disk, and the proof of where the reboot lands.
//
//   acceptance --image IMAGE.img --work DIR [--fakeos fakeos.c] CASE...
//
// Cases (each starts from fresh disks and a fresh firmware NVRAM; nothing touches a real disk or a USB device, every disk is a file):
//   blank     the installer is told to use the blank disk; Windows is on another disk. PASS: the install succeeds, Daemonarchy is first in BootOrder, the
//             machine restarts into Daemonarchy's login prompt (not the fake Windows) and the Windows disk is unchanged.
//   windows   the installer is told to use the Windows disk (20 GiB). PASS: it is erased, the machine still boots Daemonarchy.
//   toosmall  the Windows disk is 8 GiB and is chosen: the installer must refuse (a profile needs 16 GiB) and say INSTALL FAILED, never "installed".
//   console   kernel messages must not reach the screen the installer draws on: with the medium booted (loader.conf boot_mute), a kernel message (the link
//             state of em0 changing) is absent from the console, present in dmesg, and shows on the console only after kern.consmute=0.
//   brand     the artwork: the loader and its menu say Daemonarchy, the kernel's boot splash (screendumps) is the Daemonarchy logo and not the FreeBSD one,
//             and the session opens with the Daemonarchy welcome screen.
//   ui        the 1.6.1 look on the 1.7 medium: screendumps of the visible terminal through the welcome (animated logo, transition) kept for review; and
//             `blank` also checks that the install ran under the dashboard.
//   vt        with a virtual VGA display: the session has switched to its own terminal by itself (screendumps through the QEMU monitor; no key press).
//   rescue    install onto a blank disk, then the recovery console (pkgs/sysutils/daemonarchy-rescue): the setup step put it on the consoles (the login prompt still
//             comes through it), a broken /usr/bin/login shows the menu with "Login unavailable", a wrong root password is refused, a password is reset, a root
//             shell opens with the new password, boot environment "old" is chosen once (bectl activate -t) and the machine lands in zroot/ROOT/old with the
//             old password, and `daemonarchy-rescue force on` shows the menu although the login works.
//   arm-dtrace  (--arch aarch64 --kit DIR) the arm64 medium boots a kernel and fasttrap.ko under test, loaded by the loader from a second disk, and a USDT program is
//             built and traced in the guest (USDT, is-enabled and pid entry/return probes). DIR holds kernel, fasttrap.ko, libdtrace.so.2, crt1.o, crti.o, crtn.o.
//   debug     the medium is booted, the installer left with Ctrl-C, `daemonarchy-debug listen` run, an agent key approved at the console and `id` run over ssh.
//
// The fake Windows disk: GPT with an ESP (FAT32, EFI/Microsoft/Boot/bootmgfw.efi), an MSR and an NTFS partition. bootmgfw.efi is fakeos.c, a UEFI
// program that prints FAKE-WINDOWS-BOOT-MANAGER. "Windows Boot Manager" is Boot0005, first in BootOrder; the medium's own entry (the one the firmware
// makes for it) follows, so the firmware reaches the medium once Windows' boot manager fails, as a one-time boot choice would.
// External tools: qemu-system-x86_64, OVMF (OVMF_CODE_4M.fd, OVMF_VARS_4M.fd), sgdisk, mkfs.vfat, mkntfs, mtools, clang and lld-link, ssh. The NVRAM is
// written and read by varstore.cc (this directory), so no Python is involved. A test tool: it is not part of the product.
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "tests/installer-media/varstore.h"

namespace {

using Clock = std::chrono::steady_clock;
using Argv = std::vector<std::string>;

const char *CODE = "/usr/share/OVMF/OVMF_CODE_4M.fd";
const char *VARS = "/usr/share/OVMF/OVMF_VARS_4M.fd";
bool g_arm = false;   // --arch aarch64: QEMU virt with AAVMF (the arm64 medium), only the arm-blank case

std::ofstream g_log;
void say(const std::string &m) {
  time_t t = time(nullptr);
  char b[16];
  strftime(b, sizeof b, "%H:%M:%S ", localtime(&t));
  std::string line = std::string(b) + m;
  std::cout << line << std::endl;
  if (g_log) g_log << line << std::endl;
}
[[noreturn]] void die(const std::string &m) { say("ERROR: " + m); exit(2); }


// Run a program; capture its stdout when out is given; return the exit status (-1: could not run).
int run(const Argv &argv, std::string *out = nullptr, bool quiet = true) {
  int p[2] = {-1, -1};
  if (out && pipe(p) != 0) return -1;
  fflush(nullptr);
  pid_t pid = fork();
  if (pid < 0) return -1;
  if (pid == 0) {
    if (out) { dup2(p[1], 1); close(p[0]); close(p[1]); }
    if (quiet) { int n = open("/dev/null", O_WRONLY); if (n >= 0) { if (!out) dup2(n, 1); dup2(n, 2); } }
    std::vector<char *> a;
    for (auto &s : argv) a.push_back(const_cast<char *>(s.c_str()));
    a.push_back(nullptr);
    execvp(a[0], a.data());
    _exit(127);
  }
  if (out) { close(p[1]); char b[4096]; ssize_t n; out->clear(); while ((n = read(p[0], b, sizeof b)) > 0) out->append(b, (size_t)n); close(p[0]); }
  int st = 0;
  waitpid(pid, &st, 0);
  return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}
void must(const Argv &argv) {
  if (run(argv) != 0) { std::string s; for (auto &a : argv) s += a + " "; die("failed: " + s); }
}

std::string unhex(const std::string &h) {
  std::string o;
  for (size_t i = 0; i + 1 < h.size(); i += 2) o += (char)std::stoi(h.substr(i, 2), nullptr, 16);
  return o;
}
void put(std::string &s, uint64_t v, int bytes) { for (int i = 0; i < bytes; i++) s += (char)((v >> (8 * i)) & 0xff); }
std::string utf16(const std::string &a, bool nul = true) {
  std::string o;
  for (unsigned char c : a) { o += (char)c; o += '\0'; }
  if (nul) o += std::string(2, '\0');
  return o;
}
std::string guid_le(const std::string &g) {   // 8-4-4-4-12 text to the mixed-endian bytes of an EFI GUID
  std::string h;
  for (char c : g) if (c != '-') h += c;
  std::string b = unhex(h), o;
  o = std::string{b[3], b[2], b[1], b[0], b[5], b[4], b[7], b[6]} + b.substr(8, 8);
  return o;
}
std::string random_guid() {
  std::ifstream f("/proc/sys/kernel/random/uuid");
  std::string g;
  std::getline(f, g);
  return g;
}

// ---- the EFI load options: device path nodes and the boot variables ----
std::string load_option(const std::string &desc, const std::string &dp) {
  std::string o;
  put(o, 1, 4); put(o, dp.size(), 2);
  return o + utf16(desc) + dp;
}
const std::string DP_END = std::string("\x7f\xff\x04\x00", 4);

std::string windows_option(const std::string &puid, uint64_t start, uint64_t size) {
  std::string hd;
  put(hd, 4, 1); put(hd, 1, 1); put(hd, 42, 2); put(hd, 1, 4); put(hd, start, 8); put(hd, size, 8);
  hd += guid_le(puid); put(hd, 2, 1); put(hd, 2, 1);
  std::string path = utf16("\\EFI\\Microsoft\\Boot\\bootmgfw.efi");
  std::string fp;
  put(fp, 4, 1); put(fp, 4, 1); put(fp, 4 + path.size(), 2);
  return load_option("Windows Boot Manager", hd + fp + path + DP_END);
}

// The firmware variables of an NVRAM file: name -> raw bytes.
std::map<std::string, std::string> nvram_vars(const std::string &file) {
  std::map<std::string, std::string> m;
  try {
    for (auto &kv : varstore::read(file)) m[kv.first] = kv.second.data;
  } catch (const std::exception &e) { die(std::string("cannot read the NVRAM ") + file + ": " + e.what()); }
  return m;
}
// BootOrder as (Boot####, description).
std::vector<std::pair<std::string, std::string>> boot_order(const std::string &nvram) {
  auto v = nvram_vars(nvram);
  std::vector<std::pair<std::string, std::string>> r;
  const std::string &bo = v["BootOrder"];
  for (size_t i = 0; i + 1 < bo.size(); i += 2) {
    unsigned n = (unsigned char)bo[i] | ((unsigned char)bo[i + 1] << 8);
    char name[16];
    snprintf(name, sizeof name, "Boot%04X", n);
    std::string raw = v.count(name) ? v[name] : "", d;
    for (size_t k = 6; k + 1 < raw.size(); k += 2) { if (!raw[k] && !raw[k + 1]) break; d += raw[k]; }
    r.push_back({name, d});
  }
  return r;
}
std::string order_text(const std::vector<std::pair<std::string, std::string>> &o) {
  std::string s;
  for (size_t i = 0; i < o.size(); i++) s += (i ? ", " : "") + o[i].first + " " + o[i].second;
  return s;
}

// ---- QEMU and its serial console ----
struct Disk { std::string path; bool snapshot = false; };

struct Machine {
  pid_t pid = -1;
  int fd = -1;
  std::string buf, monsock;
  Machine(const std::string &nvram, const std::vector<Disk> &disks, const std::string &log, const std::string &sock, int hostfwd = 0, bool vga = false, bool second_nic = false, bool usb_kbd = false) {
    unlink(sock.c_str());
    monsock = sock + ".mon";
    unlink(monsock.c_str());
    Argv a = {"qemu-system-x86_64", "-machine", "q35", "-accel", "tcg", "-cpu", "Nehalem", "-m", "6144", "-smp", "4",
              "-drive", std::string("if=pflash,format=raw,readonly=on,file=") + CODE, "-drive", "if=pflash,format=raw,file=" + nvram};
    if (g_arm) {
      // KVM when this user may open /dev/kvm (an ACL or the kvm group), TCG otherwise; a framebuffer, so that vt(4) has ttyv0 and ttyv1
      bool kvm = access("/dev/kvm", R_OK | W_OK) == 0;
      a = {"qemu-system-aarch64", "-machine", kvm ? "virt,gic-version=host" : "virt,gic-version=3", "-accel", kvm ? "kvm" : "tcg", "-cpu", kvm ? "host" : "max",
           "-m", "6144", "-smp", "4", "-drive", std::string("if=pflash,format=raw,unit=0,readonly=on,file=") + CODE, "-drive", "if=pflash,format=raw,unit=1,file=" + nvram,
           "-device", "ramfb"};
      // A USB keyboard, for the cases that type at the framebuffer console through the monitor (sendkey): the PL011 console has no carrier signal.
      if (usb_kbd) a.insert(a.end(), {"-device", "qemu-xhci", "-device", "usb-kbd"});
    }
    for (size_t i = 0; i < disks.size(); i++) {
      a.insert(a.end(), {"-drive", "file=" + disks[i].path + ",format=raw,if=none,id=d" + std::to_string(i) + (disks[i].snapshot ? ",snapshot=on" : ""),
                         "-device", "nvme,drive=d" + std::to_string(i) + ",serial=disk" + std::to_string(i)});
    }
    a.insert(a.end(), {"-netdev", std::string("user,id=n0") + (hostfwd ? ",hostfwd=tcp:127.0.0.1:" + std::to_string(hostfwd) + "-:2222" : ""), "-device", g_arm ? "virtio-net-pci,netdev=n0" : "e1000,netdev=n0",
                       "-display", "none", "-vga", g_arm ? "none" : vga ? "std" : "none", "-chardev", "socket,id=s0,path=" + sock + ",server=on,wait=off,logfile=" + log, "-serial", "chardev:s0", "-monitor", "unix:" + sock + ".mon,server,nowait", "-no-reboot"});
    if (second_nic) a.insert(a.end(), {"-netdev", "user,id=n1,net=10.0.3.0/24", "-device", "e1000,netdev=n1"});   // a second network, 10.0.3.0/24
    pid = fork();
    if (pid == 0) {
      int n = open("/dev/null", O_RDWR), e = open((log + ".err").c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
      dup2(n, 0); dup2(n, 1); dup2(e >= 0 ? e : n, 2);   // QEMU's complaints go beside the serial log
      std::vector<char *> v;
      for (auto &s : a) v.push_back(const_cast<char *>(s.c_str()));
      v.push_back(nullptr);
      execvp(v[0], v.data());
      _exit(127);
    }
    for (int i = 0; i < 100 && fd < 0; i++) {
      int s = socket(AF_UNIX, SOCK_STREAM, 0);
      sockaddr_un u{};
      u.sun_family = AF_UNIX;
      strncpy(u.sun_path, sock.c_str(), sizeof u.sun_path - 1);
      if (connect(s, (sockaddr *)&u, sizeof u) == 0) { fd = s; break; }
      close(s);
      usleep(200000);
    }
    if (fd < 0) die("cannot connect to the serial console " + sock);
    fcntl(fd, F_SETFL, O_NONBLOCK);
  }
  bool alive() { int st; return pid > 0 && waitpid(pid, &st, WNOHANG) == 0; }
  void pump(double secs) {
    auto end = Clock::now() + std::chrono::milliseconds((int)(secs * 1000));
    while (Clock::now() < end) {
      pollfd p{fd, POLLIN, 0};
      if (poll(&p, 1, 100) > 0) { char b[65536]; ssize_t n = read(fd, b, sizeof b); if (n > 0) buf.append(b, (size_t)n); }
    }
  }
  void send(const std::string &s, double delay = 1.5) { if (write(fd, s.data(), s.size()) < 0) {} pump(delay); }
  // One command of the QEMU monitor (HMP) and its answer ("" when the monitor does not answer).
  std::string hmp(const std::string &cmd, double timeout = 20) {
    int s = socket(AF_UNIX, SOCK_STREAM, 0);
    sockaddr_un u{};
    u.sun_family = AF_UNIX;
    strncpy(u.sun_path, monsock.c_str(), sizeof u.sun_path - 1);
    if (connect(s, (sockaddr *)&u, sizeof u) != 0) { close(s); return ""; }
    fcntl(s, F_SETFL, O_NONBLOCK);
    std::string got;
    auto end = Clock::now() + std::chrono::milliseconds((int)(timeout * 1000));
    bool sent = false;
    while (Clock::now() < end) {
      pollfd p{s, POLLIN, 0};
      if (poll(&p, 1, 200) > 0) { char b[65536]; ssize_t n = read(s, b, sizeof b); if (n > 0) got.append(b, (size_t)n); else if (n == 0) break; }
      size_t q = got.rfind("(qemu)");
      if (!sent && q != std::string::npos) { std::string c = cmd + "\n"; if (write(s, c.data(), c.size()) < 0) {} sent = true; got.clear(); }
      else if (sent && q != std::string::npos) break;
    }
    close(s);
    return got;
  }
  void stop() { if (pid > 0) { kill(pid, SIGTERM); int st; waitpid(pid, &st, 0); pid = -1; } if (fd >= 0) { close(fd); fd = -1; } }
  ~Machine() { stop(); }
};

// The console text without terminal escapes (cursor movement, attributes, the box-drawing charset switches).
std::string rendered(const std::string &raw) {
  static const std::regex esc("\x1b(\\[[0-9;?=]*[A-Za-z]|\\([0B])");
  std::string t;
  for (char c : raw) if (c != '\r') t += c;
  return std::regex_replace(t, esc, "");
}
bool found(const std::string &text, const std::string &re, size_t from = 0) {
  return from <= text.size() && std::regex_search(text.begin() + from, text.end(), std::regex(re));
}
bool wait_for(Machine &m, const std::string &re, double timeout) {
  auto end = Clock::now() + std::chrono::milliseconds((int)(timeout * 1000));
  while (Clock::now() < end) { m.pump(0.5); if (found(rendered(m.buf), re)) return true; if (!m.alive()) break; }
  return found(rendered(m.buf), re);
}

// ---- fixtures ----
struct Fixture {
  std::string work, fakeos_src, windows, target, nvram, puid;
  uint64_t esp_start = 0, esp_end = 0;
  int windows_gib = 20;
};

std::string build_fakeos(Fixture &f, long loops) {
  std::string obj = f.work + "/fakeos" + std::to_string(loops) + ".o", out = f.work + "/fakeos" + std::to_string(loops) + ".efi";
  must({"clang", "--target=x86_64-unknown-windows", "-DLOOPS=" + std::to_string(loops), "-ffreestanding", "-fno-stack-protector", "-fshort-wchar", "-mno-red-zone", "-c", f.fakeos_src, "-o", obj});
  must({"lld-link", "-subsystem:efi_application", "-entry:efi_main", "-nodefaultlib", obj, "-out:" + out});
  return out;
}
void write_at(const std::string &dst, const std::string &src, uint64_t sector) {
  int in = open(src.c_str(), O_RDONLY), out = open(dst.c_str(), O_WRONLY);
  if (in < 0 || out < 0) die("cannot copy " + src);
  lseek(out, (off_t)(sector * 512), SEEK_SET);
  char b[1 << 20];
  ssize_t n;
  while ((n = read(in, b, sizeof b)) > 0) if (write(out, b, (size_t)n) != n) die("write failed");
  close(in); close(out);
}
void make_windows_disk(Fixture &f) {
  must({"truncate", "-s", std::to_string(f.windows_gib) + "G", f.windows});
  must({"sgdisk", "-Z", f.windows});
  f.puid = random_guid();
  must({"sgdisk", "-n", "1:2048:+100M", "-t", "1:EF00", "-c", "1:EFI system partition", "-u", "1:" + f.puid, "-n", "2:0:+16M", "-t", "2:0C01", "-c", "2:Microsoft reserved partition",
        "-n", "3:0:+2G", "-t", "3:0700", "-c", "3:Basic data partition", f.windows});
  std::string pt;
  run({"sgdisk", "-p", f.windows}, &pt);
  std::map<int, std::pair<uint64_t, uint64_t>> parts;
  std::istringstream in(pt);
  std::string l;
  while (std::getline(in, l)) {
    std::istringstream w(l);
    int n; uint64_t a, b;
    if (w >> n >> a >> b) parts[n] = {a, b};
  }
  if (parts.size() < 3) die("sgdisk -p gave no partitions");
  f.esp_start = parts[1].first; f.esp_end = parts[1].second;
  std::string esp = f.work + "/esp.img", ntfs = f.work + "/ntfs.img";
  must({"truncate", "-s", std::to_string((parts[1].second - parts[1].first + 1) * 512), esp});
  must({"mkfs.vfat", "-F", "32", "-n", "SYSTEM", esp});
  must({"mmd", "-i", esp, "::/EFI", "::/EFI/Microsoft", "::/EFI/Microsoft/Boot"});
  must({"mcopy", "-i", esp, build_fakeos(f, 1), "::/EFI/Microsoft/Boot/bootmgfw.efi"});
  write_at(f.windows, esp, parts[1].first);
  must({"truncate", "-s", std::to_string((parts[3].second - parts[3].first + 1) * 512), ntfs});
  must({"mkntfs", "-F", "-Q", "-L", "Windows", ntfs});
  write_at(f.windows, ntfs, parts[3].first);
  unlink(esp.c_str()); unlink(ntfs.c_str());
}
void swap_fakeos(Fixture &f, const std::string &efi) {
  must({"mcopy", "-D", "o", "-i", f.windows + "@@" + std::to_string(f.esp_start * 512), efi, "::/EFI/Microsoft/Boot/bootmgfw.efi"});
}
// Boot the medium once with a fresh NVRAM: the firmware makes a boot entry for it; return that entry (the one with an NVMe device path).
std::string learn_stick_entry(Fixture &f, const std::string &image) {
  std::string nv = f.work + "/learn-vars.fd", blank = f.work + "/learn-blank.img";
  must({"cp", VARS, nv});
  must({"truncate", "-s", "1G", blank});
  {
    Machine m(nv, {{image, true}, {blank, false}}, f.work + "/learn.log", f.work + "/learn.sock");
    m.pump(45);
  }
  for (auto &kv : nvram_vars(nv))
    if (kv.first.size() == 8 && kv.first.compare(0, 4, "Boot") == 0 && isxdigit((unsigned char)kv.first[4]) && kv.second.find(utf16("NVMe", false)) != std::string::npos) return kv.second;
  die("the firmware made no boot entry for the medium");
}
void make_nvram(Fixture &f, const std::string &stick) {
  std::string bo;
  put(bo, 5, 2); put(bo, 1, 2);   // BootOrder: Boot0005 (Windows), Boot0001 (the medium)
  varstore::Variable w{varstore::global_guid(), varstore::ATTR_NV_BS_RT, windows_option(f.puid, f.esp_start, f.esp_end - f.esp_start + 1)};
  varstore::Variable m{varstore::global_guid(), varstore::ATTR_NV_BS_RT, stick};
  varstore::Variable o{varstore::global_guid(), varstore::ATTR_NV_BS_RT, bo};
  try { varstore::write(VARS, f.nvram, {{"Boot0005", w}, {"Boot0001", m}, {"BootOrder", o}}); }
  catch (const std::exception &e) { die(std::string("cannot write the NVRAM: ") + e.what()); }
}

// ---- the installer's dialogs ----
struct Dialog { const char *pattern; const char *action; };
const Dialog DIALOGS[] = {
    {"Press Enter to begin", "\r"},           // the welcome screen of the session
    {"Using Daemonarchy Base", "\r"},
    {"NOT SIGNED", "\r"},
    {"WHOLE DISK", "MENU"},
    {"Type the disk name \\((\\w+)\\)", "TYPE-DISK"},
    {"Host name", "\r"},
    {"Your account name", "tester\r"},
    {"Time zone", "\r"},
    {"Password for root", "PASSWORD"}, {"Again", "PASSWORD"}, {"Password for tester", "PASSWORD"},
    {"passwords were\\s+empty", "\r"},
    {"Daemonarchy was installed on", "\r"},       // the installer's own success screen
    {"installation FAILED|was cancelled", "\r"},
};
const char *PW = "devpass1\r";

// Answer the dialogs until the installer reports. Returns 1 for INSTALL SUCCEEDED, 0 for INSTALL FAILED, -1 on timeout. `failure` receives the text before INSTALL FAILED.
int drive_installer(Machine &m, int target_gib, std::string *failure, double timeout) {
  size_t mark = 0;
  std::set<std::string> answered;
  auto end = Clock::now() + std::chrono::milliseconds((int)(timeout * 1000));
  while (Clock::now() < end && m.alive()) {
    m.pump(1.0);
    std::string text = rendered(m.buf);
    if (found(text, "INSTALL SUCCEEDED", mark)) return 1;
    if (found(text, "INSTALL FAILED", mark)) { if (failure) *failure = text.substr(mark); return 0; }
    std::string tail = text.substr(std::min(mark, text.size()));
    bool did = false;
    for (auto &d : DIALOGS) {
      std::regex re(d.pattern);
      std::sregex_iterator it(tail.begin(), tail.end(), re), e;
      if (it == e) continue;
      std::smatch lastm;
      size_t pos = 0;
      for (; it != e; ++it) { lastm = *it; pos = (size_t)it->position(); }
      std::string key = std::string(d.pattern) + "@" + std::to_string(mark + pos);
      if (answered.count(key)) continue;
      answered.insert(key);
      say(std::string("dialog: ") + d.pattern + " -> " + (strcmp(d.action, "MENU") == 0 || strcmp(d.action, "TYPE-DISK") == 0 || strcmp(d.action, "PASSWORD") == 0 ? d.action : "Enter/text"));
      std::string action = d.action;
      // continue after this dialog, not after everything received: the next screen may already be in the buffer
      mark = std::min(text.size(), mark + pos + (size_t)lastm.length());
      if (action == "MENU") {
        std::vector<std::string> names;
        int want = -1;
        std::regex item("(nda\\d+|ada\\d+|da\\d+|cd\\d+)\\s+(?:\\S+\\s+)?(\\d+) GiB");   // the item text: name, size, model
        std::string from = tail.substr(pos);
        for (std::sregex_iterator i(from.begin(), from.end(), item), ie; i != ie; ++i) {
          std::string n = (*i)[1];
          bool seen = false;
          for (auto &x : names) if (x == n) seen = true;
          if (seen) continue;
          if (std::stoi((*i)[2]) == target_gib && want < 0) want = (int)names.size();
          names.push_back(n);
        }
        if (want < 0) die("no disk of " + std::to_string(target_gib) + " GiB in the installer's menu");
        std::string down;
        for (int i = 0; i < want; i++) down += "\x1bOB";   // the arrow key of a vt100 terminal in application mode
        m.send(down, 1.5);
        m.send("\r", 3);
      } else if (action == "TYPE-DISK") {
        m.send(std::string(lastm[1]) + "\r", 3);
      } else if (action == "PASSWORD") {
        m.send(PW, 3);
      } else {
        m.send(action, 3);
      }
      did = true;
      break;
    }
    if (did) continue;
    // a dialog the list does not know (the yes/no questions about sources and crash reports): Enter takes the default answer
    std::string t600 = tail.size() > 600 ? tail.substr(tail.size() - 600) : tail, t300 = tail.size() > 300 ? tail.substr(tail.size() - 300) : tail;
    if (found(t600, "\\[ OK \\]|Yes|Enter selects|Enter accepts|Enter continues|Enter confirms") && !found(t300, "INSTALL|installed")) {
      std::string sig = "u" + std::to_string(std::hash<std::string>()(tail.size() > 400 ? tail.substr(tail.size() - 400) : tail));
      if (answered.insert(sig).second) {
        std::string one;
        for (char c : t300) one += (c >= 32 && c < 127) ? c : ' ';
        say("unlisted dialog, Enter: " + one.substr(one.size() > 160 ? one.size() - 160 : 0));
        mark = text.size();
        m.send("\r", 3);
      }
    }
  }
  return -1;
}

// ---- cases ----
struct Result { bool pass = true; };
#define CHECK(res, cond, msg) do { bool ok_ = (cond); say(std::string(ok_ ? "ok:   " : "FAIL: ") + (msg)); if (!ok_) (res).pass = false; } while (0)

std::string sgdisk_p(const std::string &d) { std::string o; run({"sgdisk", "-p", d}, &o); return o; }

bool wait_after(Machine &m, size_t from, const std::string &re, double timeout);
std::string between(const std::string &text, const std::string &a, const std::string &b);

bool run_install_case(const std::string &image, const std::string &base, const std::string &fakeos, const std::string &name, bool onto_windows, int windows_gib, bool expect_refusal) {
  std::string work = base + "/" + name;
  must({"rm", "-rf", work});
  must({"mkdir", "-p", work});
  Fixture f;
  f.work = work; f.fakeos_src = fakeos; f.windows = work + "/windows.img"; f.target = work + "/target.img"; f.nvram = work + "/vars.fd"; f.windows_gib = windows_gib;
  make_windows_disk(f);
  must({"truncate", "-s", "24G", f.target});
  make_nvram(f, learn_stick_entry(f, image));
  auto order0 = boot_order(f.nvram);
  say("case " + name + ": fixtures built; the firmware's boot order: " + order_text(order0));
  Result r;
  CHECK(r, !order0.empty() && order0[0].second == "Windows Boot Manager", "Windows Boot Manager is first in BootOrder before the install");
  std::string before = sgdisk_p(f.windows);
  std::vector<Disk> disks = {{image, true}, {f.windows, false}, {f.target, false}};
  int rc;
  {
    Machine m(f.nvram, disks, work + "/stage1.log", work + "/s1.sock");
    std::string failure;
    rc = drive_installer(m, onto_windows ? windows_gib : 24, &failure, 3600);
    if (expect_refusal) {
      CHECK(r, rc == 0, "the installer reported INSTALL FAILED for a disk that is too small");
      CHECK(r, failure.find("at least 16 GiB") != std::string::npos, "it said why: the profile needs at least 16 GiB");
      CHECK(r, failure.find("installed base") == std::string::npos, "it never claimed the system was installed");
      CHECK(r, wait_for(m, "Try the installation again", 120) && found(rendered(m.buf), "Open a shell"), "the session offered what to do next: try again, a shell, remote debugging, restart");
      CHECK(r, sgdisk_p(f.windows) == before, "the too-small disk was not touched");
      return r.pass;
    }
    CHECK(r, rc == 1, "the installer reported INSTALL SUCCEEDED");
    if (rc != 1) return false;
    if (!onto_windows) CHECK(r, found(rendered(m.buf), "done \\(estimate"), "the install ran under the dashboard (its header says \"done (estimate)\"), not as a plain log");
    m.send("\r", 5);   // "press Enter to restart"
    for (auto until = Clock::now() + std::chrono::seconds(300); Clock::now() < until && m.alive();) { m.pump(0.5); std::this_thread::sleep_for(std::chrono::milliseconds(500)); }
    CHECK(r, !m.alive(), "the machine restarted by itself after the installer");
  }
  auto order = boot_order(f.nvram);
  say("boot order after the install: " + order_text(order));
  CHECK(r, !order.empty() && order[0].second.compare(0, 11, "Daemonarchy") == 0, "Daemonarchy is the first entry of BootOrder");
  bool windows_entry_kept = false;
  for (auto &o : order) if (o.second == "Windows Boot Manager") windows_entry_kept = true;
  CHECK(r, windows_entry_kept, "the Windows Boot Manager entry was left alone");
  if (!onto_windows) swap_fakeos(f, build_fakeos(f, 100000000));   // from now on Windows' boot manager never gives the machine back
  std::string landed;
  {
    Machine m(f.nvram, {{f.windows, false}, {f.target, false}}, work + "/stage2.log", work + "/s2.sock");
    auto end = Clock::now() + std::chrono::seconds(1500);
    while (Clock::now() < end && landed.empty() && m.alive()) {
      m.pump(2);
      std::string t = rendered(m.buf);
      if (t.find("FAKE-WINDOWS-BOOT-MANAGER") != std::string::npos) landed = "WINDOWS";
      else if (found(t, "login:")) landed = "DAEMONARCHY";
    }
    if (landed == "DAEMONARCHY") {   // the installed system: a root with the directories a FreeBSD root has, where a person mounts something
      size_t mark = rendered(m.buf).size();
      m.pump(5);
      m.send("root\r", 5);
      wait_after(m, mark, "Password:", 120);
      m.send(PW, 10);
      m.send("echo SK-\"begin\"; ls -d /mnt /media /proc /dev; mount -t tmpfs tmpfs /mnt && echo SK-\"mounted\" && umount /mnt && echo SK-\"unmounted\"; echo SK-\"end\"\r", 20);
      wait_for(m, "\nSK-end\n", 120);
      std::string sk = between(rendered(m.buf), "SK-begin", "SK-end");
      say("installed system: " + sk);
      CHECK(r, sk.find("/mnt") != std::string::npos && sk.find("/media") != std::string::npos && sk.find("No such file") == std::string::npos, "the installed system has /mnt and /media");
      CHECK(r, sk.find("SK-mounted") != std::string::npos && sk.find("SK-unmounted") != std::string::npos, "something can be mounted on /mnt (and unmounted again)");
    }
  }
  say("THE REBOOT LANDS IN: " + (landed.empty() ? std::string("neither") : landed));
  CHECK(r, landed == "DAEMONARCHY", "the reboot reaches the installed Daemonarchy, not the other operating system");
  if (onto_windows) CHECK(r, sgdisk_p(f.windows) != before, "the Windows disk was erased and re-used, as the prompt said");
  else CHECK(r, sgdisk_p(f.windows) == before, "the Windows disk's partition table is unchanged");
  return r.pass;
}


// The text of the console between two output markers (the markers are written as T-"x" in the commands so that only the output matches them).
std::string between(const std::string &text, const std::string &a, const std::string &b) {
  size_t i = text.rfind("\n" + a + "\n");
  if (i == std::string::npos) return "<no start marker>";
  size_t j = text.find("\n" + b + "\n", i);
  return j == std::string::npos ? "<no end marker>" : text.substr(i, j - i);
}

bool run_console_case(const std::string &image, const std::string &base, const std::string &fakeos) {
  std::string work = base + "/console";
  must({"rm", "-rf", work});
  must({"mkdir", "-p", work});
  std::string nvram = work + "/vars.fd", target = work + "/target.img";
  must({"cp", VARS, nvram});
  must({"truncate", "-s", "24G", target});
  (void)fakeos;
  Result r;
  Machine m(nvram, {{image, true}, {target, false}}, work + "/console.log", work + "/c.sock");
  CHECK(r, wait_for(m, "Press Enter to begin|Using Daemonarchy Base", 1500), "the medium boots to the installer's first dialog");
  std::string boot = rendered(m.buf);
  CHECK(r, boot.find("Copyright (c) 1992") == std::string::npos && boot.find("em0: <") == std::string::npos, "no kernel boot messages were written to the console");
  m.pump(70);   // init respawns a getty that cannot open its terminal every 30 seconds: two minutes would show it
  CHECK(r, rendered(m.buf).find("repeating too quickly") == std::string::npos, "no getty is respawning on a terminal this machine does not have");
  m.send("\x03", 5);
  m.send("echo TTYS-\"is\"; cat /etc/ttys | grep -v '^#'; echo TTYS-\"end\"\r", 8);
  wait_for(m, "\nTTYS-end\n", 60);
  say("/etc/ttys: " + between(rendered(m.buf), "TTYS-is", "TTYS-end"));
  m.send("echo MUTE-\"state\" $(sysctl -n kern.consmute)\r", 5);
  CHECK(r, wait_for(m, "MUTE-state 1", 60), "kern.consmute is 1 on the medium");
  m.send("echo T1-\"start\"; ifconfig em0 down; sleep 1; ifconfig em0 up; sleep 3; echo T1-\"end\"\r", 20);
  CHECK(r, wait_for(m, "\nT1-end\n", 120), "the first command ran");
  std::string muted = between(rendered(m.buf), "T1-start", "T1-end");
  CHECK(r, muted.find("link state changed") == std::string::npos && muted.find("<no") == std::string::npos, "a kernel message (em0 link state) did not reach the console while muted");
  m.send("echo DM-\"$(dmesg | grep -c 'link state changed')\"\r", 8);
  CHECK(r, wait_for(m, "\nDM-[1-9]", 60), "the message is in the kernel message buffer (dmesg)");
  m.send("sysctl kern.consmute=0 >/dev/null; echo T2-\"start\"; ifconfig em0 down; sleep 1; ifconfig em0 up; sleep 3; echo T2-\"end\"; sysctl kern.consmute=1 >/dev/null\r", 20);
  CHECK(r, wait_for(m, "\nT2-end\n", 120), "the second command ran");
  std::string loud = between(rendered(m.buf), "T2-start", "T2-end");
  CHECK(r, loud.find("link state changed") != std::string::npos, "the same message does show on the console once it is unmuted (the mute is what hid it)");
  return r.pass;
}

// The fraction of lit pixels (any colour channel above 64) of a PPM screendump of QEMU's display; -1 when it cannot be read.
double lit_fraction(const std::string &file, int *w = nullptr, int *h = nullptr) {
  std::ifstream in(file, std::ios::binary);
  std::string magic;
  int W, H, maxv;
  if (!(in >> magic >> W >> H >> maxv) || magic != "P6") return -1;
  in.get();
  std::string px((size_t)W * H * 3, '\0');
  in.read(&px[0], (std::streamsize)px.size());
  if (in.gcount() != (std::streamsize)px.size()) return -1;
  size_t lit = 0;
  for (size_t i = 0; i < px.size(); i += 3)
    if ((unsigned char)px[i] > 64 || (unsigned char)px[i + 1] > 64 || (unsigned char)px[i + 2] > 64) lit++;
  if (w) *w = W;
  if (h) *h = H;
  return (double)lit / ((double)W * H);
}

// The bounding box of the lit pixels of a PPM screendump; false when it cannot be read or nothing is lit.
bool lit_bbox(const std::string &file, int *W_, int *H_, int *x0, int *y0, int *x1, int *y1) {
  std::ifstream in(file, std::ios::binary);
  std::string magic;
  int W, H, maxv;
  if (!(in >> magic >> W >> H >> maxv) || magic != "P6") return false;
  in.get();
  std::string px((size_t)W * H * 3, '\0');
  in.read(&px[0], (std::streamsize)px.size());
  if (in.gcount() != (std::streamsize)px.size()) return false;
  int a = W, b = H, c = -1, d = -1;
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++) {
      const unsigned char *q = (const unsigned char *)&px[((size_t)y * W + x) * 3];
      if (q[0] > 64 || q[1] > 64 || q[2] > 64) { a = std::min(a, x); b = std::min(b, y); c = std::max(c, x); d = std::max(d, y); }
    }
  if (c < 0) return false;
  *W_ = W; *H_ = H; *x0 = a; *y0 = b; *x1 = c; *y1 = d;
  return true;
}

// The artwork: the loader names itself and its menu Daemonarchy (serial console), the kernel's boot splash is the Daemonarchy logo and not the FreeBSD one
// (screendumps of the framebuffer while the console is muted: the splash is the one lit block of exactly the logo's size, centred), and the session opens with
// the Daemonarchy welcome screen.
bool run_brand_case(const std::string &image, const std::string &base) {
  std::string work = base + "/brand";
  must({"rm", "-rf", work});
  must({"mkdir", "-p", work});
  std::string nvram = work + "/vars.fd", target = work + "/target.img";
  must({"cp", VARS, nvram});
  must({"truncate", "-s", "24G", target});
  Result r;
  Machine m(nvram, {{image, true}, {target, false}}, work + "/brand.log", work + "/b.sock", 0, true);
  bool splash = false;
  int n = 0;
  auto end = Clock::now() + std::chrono::seconds(1500);
  while (Clock::now() < end && m.alive() && !found(rendered(m.buf), "Press Enter to begin")) {
    m.pump(2);
    std::string f = work + "/shot" + std::to_string(n++) + ".ppm";
    m.hmp("screendump " + f);
    int W, H, x0, y0, x1, y1;
    if (lit_bbox(f, &W, &H, &x0, &y0, &x1, &y1)) {
      int w = x1 - x0 + 1, h = y1 - y0 + 1;
      if (w >= 430 && w <= 446 && h >= 196 && h <= 212 && std::abs((x0 + x1) / 2 - W / 2) < 12 && std::abs((y0 + y1) / 2 - H / 2) < 12) {
        say("screendump " + f + ": a centred block of " + std::to_string(w) + "x" + std::to_string(h) + " (the Daemonarchy logo is 438x204; the FreeBSD one is 257x219)");
        splash = true;
      }
    }
    if (splash) break;
    unlink(f.c_str());   // keep only the shot that matters
  }
  CHECK(r, splash, "the kernel's boot splash is the Daemonarchy logo");
  CHECK(r, wait_for(m, "Press Enter to begin", 1500), "the session opens with the Daemonarchy welcome screen");
  std::string t = rendered(m.buf);
  CHECK(r, found(t, "Daemonarchy/amd64 EFI loader") && !found(t, "FreeBSD/amd64 EFI loader"), "the loader names itself Daemonarchy");
  CHECK(r, found(t, "Welcome to Daemonarchy") && !found(t, "Welcome to FreeBSD"), "the loader menu is the Daemonarchy menu");
  CHECK(r, found(t, "████████▄"), "the block-letter logo is on the welcome screen");
  return r.pass;
}

// The session must switch consoles itself (no Alt+Fn: the MacBook has no function keys): with a virtual VGA display, the screen shows the installer's
// dialog on its own terminal (ttyv1) while ttyv0, the console terminal, holds a shell; switched back and forth from the serial shell, the screendumps tell them apart.
bool run_vt_case(const std::string &image, const std::string &base) {
  std::string work = base + "/vt";
  must({"rm", "-rf", work});
  must({"mkdir", "-p", work});
  std::string nvram = work + "/vars.fd", target = work + "/target.img";
  must({"cp", VARS, nvram});
  must({"truncate", "-s", "24G", target});
  Result r;
  Machine m(nvram, {{image, true}, {target, false}}, work + "/vt.log", work + "/v.sock", 0, true);
  CHECK(r, wait_for(m, "Press Enter to begin|Using Daemonarchy Base", 1500), "the medium boots to the installer's first dialog (serial)");
  m.pump(40);   // the virtual terminal's session starts at the same time; give it time to draw
  auto dump = [&](const char *name) {
    std::string f = work + "/" + name + ".ppm";
    m.hmp("screendump " + f);
    int w = 0, h = 0;
    double v = lit_fraction(f, &w, &h);
    say(std::string("screendump ") + name + ": " + std::to_string(w) + "x" + std::to_string(h) + ", lit " + std::to_string(v * 100) + "%");
    return v;
  };
  double first = dump("first");
  CHECK(r, first > 0.04, "the visible terminal shows the installer's dialog without any key pressed (the session switched itself)");
  m.send("\x03", 5);   // the serial session leaves the installer for a shell
  m.send("vidcontrol -s 1 < /dev/ttyv0; echo VT-\"one\"\r", 8);
  wait_for(m, "\nVT-one\n", 60);
  m.pump(5);
  double shell = dump("ttyv0");
  CHECK(r, shell >= 0 && shell < first / 3, "ttyv0, the console terminal, is the shell: far less of the screen is lit");
  m.send("vidcontrol -s 2 < /dev/ttyv0; echo VT-\"two\"\r", 8);
  wait_for(m, "\nVT-two\n", 60);
  m.pump(5);
  double back = dump("ttyv1");
  CHECK(r, back > first * 0.7 && back < first * 1.3, "back on ttyv1 the dialog is there again");
  return r.pass;
}

// The 1.6.1 look on the 1.7 medium: with a virtual VGA display, a series of screendumps of the visible terminal from the end of the boot splash through the
// session's welcome (the animated logo, then the welcome screen reached by a transition) is kept for review, and the screen must show the welcome screen at the end.
bool run_ui_case(const std::string &image, const std::string &base) {
  std::string work = base + "/ui";
  must({"rm", "-rf", work});
  must({"mkdir", "-p", work});
  std::string nvram = work + "/vars.fd", target = work + "/target.img";
  must({"cp", VARS, nvram});
  must({"truncate", "-s", "24G", target});
  Result r;
  Machine m(nvram, {{image, true}, {target, false}}, work + "/ui.log", work + "/u.sock", 0, true);
  int n = 0;
  double last = 0, best = 0;
  auto end = Clock::now() + std::chrono::seconds(1500);
  bool welcome = false;
  Clock::time_point welcome_at;
  while (Clock::now() < end && m.alive()) {
    m.pump(1.0);
    std::string f = work + "/ui" + std::string(n < 10 ? "0" : "") + std::to_string(n) + ".ppm";
    n++;
    m.hmp("screendump " + f);
    double v = lit_fraction(f);
    if (v >= 0) { last = v; best = std::max(best, v); }
    if (!welcome && found(rendered(m.buf), "Press Enter to begin")) { welcome = true; welcome_at = Clock::now(); }
    if (welcome && Clock::now() > welcome_at + std::chrono::seconds(20)) break;
  }
  say("kept " + std::to_string(n) + " screendumps in " + work + " (ui00.ppm ...); the last has " + std::to_string(last * 100) + "% of the pixels lit");
  CHECK(r, welcome, "the session reached the welcome screen");
  CHECK(r, last > 0.04, "the visible terminal shows the welcome screen (the logo and the line under it) at the end");
  return r.pass;
}

// daemonarchy-net on a machine with two NICs: `up` brings both up, `addresses` lists both, and with the first link down the default route moves to the second.
bool run_net_case(const std::string &image, const std::string &base, bool failover) {
  std::string work = base + (failover ? "/netfailover" : "/net");
  must({"rm", "-rf", work});
  must({"mkdir", "-p", work});
  std::string nvram = work + "/vars.fd", target = work + "/target.img";
  must({"cp", VARS, nvram});
  must({"truncate", "-s", "24G", target});
  Result r;
  Machine m(nvram, {{image, true}, {target, false}}, work + "/net.log", work + "/n.sock", 0, false, true);
  CHECK(r, wait_for(m, "Press Enter to begin|Using Daemonarchy Base", 1500), "the medium boots to the installer's first dialog");
  m.pump(5);
  m.send("\x03", 5);
  m.send("daemonarchy-net up; echo NET-\"up\" $?\r", 30);
  CHECK(r, wait_for(m, "\nNET-up 0\n", 180), "daemonarchy-net up finished with status 0");
  m.send("daemonarchy-net addresses; echo NET-\"addr-end\"\r", 10);
  wait_for(m, "\nNET-addr-end\n", 60);
  std::string addrs = between(rendered(m.buf), "NET-up 0", "NET-addr-end");
  CHECK(r, addrs.find("10.0.2.15") != std::string::npos && addrs.find("10.0.3.15") != std::string::npos, "`addresses` lists the address of both NICs");
  if (!failover) return r.pass;
  m.send("netstat -rn -f inet | grep '^default'; echo NET-\"route1\"\r", 10);
  wait_for(m, "\nNET-route1\n", 60);
  m.send("ifconfig em0 down; sleep 15; netstat -rn -f inet | grep '^default'; echo NET-\"route2\"\r", 40);
  wait_for(m, "\nNET-route2\n", 120);
  std::string after = between(rendered(m.buf), "NET-route1", "NET-route2");
  say("default route after em0 went down: " + after);
  if (after.find("em1") == std::string::npos) {   // say why: is devd running, is the rule there, what did netselect log
    m.send("service devd status; ls /etc/devd | grep -c netselect; daemonarchy-net netselect status; tail -n 20 /var/log/daemonarchy-net.log; echo NET-\"diag\"\r", 20);
    wait_for(m, "\nNET-diag\n", 60);
    say("diagnostics after the failed failover: " + between(rendered(m.buf), "NET-route2", "NET-diag"));
  }
  CHECK(r, after.find("em1") != std::string::npos, "with the first link down the default route is on the second NIC");
  return r.pass;
}

// wait for RE in the console text written after position FROM
bool wait_after(Machine &m, size_t from, const std::string &re, double timeout) {
  auto end = Clock::now() + std::chrono::milliseconds((int)(timeout * 1000));
  while (Clock::now() < end) { m.pump(0.5); if (found(rendered(m.buf), re, from)) return true; if (!m.alive()) break; }
  return found(rendered(m.buf), re, from);
}

// CYCLES listen / approve / ssh / stop rounds on one booted medium (the round that failed once on the real run was the first; looping finds races).
// The arm64 medium on a QEMU `virt` machine: boot it from AAVMF, install onto a blank NVMe disk through the real dialogs, restart without the medium and
// reach the installed system's login prompt; as root the architecture, the pool and the firmware's boot order are read (efibootmgr: Daemonarchy first).
bool run_arm_install_case(const std::string &image, const std::string &base) {
  std::string work = base + "/arm-blank";
  must({"rm", "-rf", work});
  must({"mkdir", "-p", work});
  std::string nvram = work + "/vars.fd", target = work + "/target.img";
  must({"cp", VARS, nvram});
  must({"truncate", "-s", "24G", target});
  Result r;
  int rc;
  {
    Machine m(nvram, {{image, true}, {target, false}}, work + "/stage1.log", work + "/s1.sock");
    std::string failure;
    CHECK(r, wait_for(m, "Press Enter to begin|Using Daemonarchy Base|NOT SIGNED", 1500), "the arm64 medium boots (AAVMF, BOOTAA64.EFI, the loader, the kernel, init) to the installer's first dialog");
    rc = r.pass ? drive_installer(m, 24, &failure, 3600) : -1;
    CHECK(r, rc == 1, "the installer reported INSTALL SUCCEEDED");
    if (rc != 1) return false;
    m.send("\r", 5);   // "press Enter to restart"
    for (int i = 0; i < 300 && m.alive(); i++) m.pump(1);
    for (int i = 0; i < 100 && m.alive(); i++) usleep(100000);   // the console closes a moment before QEMU is gone
    CHECK(r, !m.alive(), "the machine restarted by itself after the installer");
  }
  bool landed = false, first = false;
  {
    Machine m(nvram, {{target, false}}, work + "/stage2.log", work + "/s2.sock");
    landed = wait_for(m, "login:", 1500);
    if (landed) {
      m.send("root\r", 3);
      m.send(PW, 5);
      m.send("efibootmgr | grep -E 'BootOrder|Boot[0-9A-F]{4}'; uname -m; zpool list -H -o name,health\r", 8);
      std::string t = rendered(m.buf);
      std::smatch om, em;
      std::string tail = t.substr(t.rfind("BootOrder") == std::string::npos ? 0 : t.rfind("BootOrder"));
      if (std::regex_search(tail, om, std::regex("BootOrder\\s*:\\s*([0-9A-F]{4})")) && std::regex_search(tail, em, std::regex("Boot([0-9A-F]{4})\\* Daemonarchy")))
        first = om[1] == em[1];
      say("efibootmgr: " + (om.empty() ? std::string("no BootOrder line") : "first entry " + om[1].str()) + (em.empty() ? ", no Daemonarchy entry" : ", Daemonarchy is Boot" + em[1].str()));
      CHECK(r, found(t, "aarch64|arm64"), "uname -m of the installed system is aarch64");
      CHECK(r, found(t, "zroot\\s+ONLINE"), "the ZFS pool zroot is online");
    }
  }
  CHECK(r, landed, "the installed arm64 system boots from its own disk to a login prompt");
  CHECK(r, first, "Daemonarchy is the first entry of BootOrder");
  return r.pass;
}


// Type text at the framebuffer console (ttyv0) through the QEMU monitor. The serial line of a QEMU `virt` machine has no carrier signal, so a shell on it exits at once
// (older media); the framebuffer's terminal does not care. Only the characters in the table are typed.
void type_text(Machine &m, const std::string &text) {
  static const std::map<char, std::string> keys = {
      {' ', "spc"}, {'/', "slash"}, {'.', "dot"}, {'-', "minus"}, {';', "semicolon"}, {'=', "equal"}, {',', "comma"}, {'\\', "backslash"}, {'\'', "apostrophe"},
      {'\n', "ret"}, {'>', "shift-dot"}, {'<', "shift-comma"}, {'&', "shift-7"}, {'|', "shift-backslash"}, {'"', "shift-apostrophe"}, {'$', "shift-4"},
      {':', "shift-semicolon"}, {'_', "shift-minus"}, {'*', "shift-8"}, {'(', "shift-9"}, {')', "shift-0"}};
  for (char c : text) {
    std::string k;
    auto it = keys.find(c);
    if (it != keys.end()) k = it->second;
    else if (c >= 'A' && c <= 'Z') k = std::string("shift-") + (char)(c - 'A' + 'a');
    else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) k = std::string(1, c);
    else die(std::string("type_text: no key for '") + c + "'");
    m.hmp("sendkey " + k + " 20", 5);
  }
}

// What the guest runs, written to the payload disk as r.sh. Its output goes to /mnt/out.txt (the payload disk), which the host reads after the guest has powered off.
const char *kDtraceGuestScript = R"GUEST(exec > /mnt/out.txt 2>&1
echo "== uname"; uname -a
sysctl kern.module_path=/boot/modules
kldload dtrace && kldload /mnt/fasttrap.ko && kldload sdt && kldload fbt
echo "== kldstat"; kldstat
mkdir /tmp/t && cd /tmp/t
cp /mnt/usdt_test.c /mnt/testprov.d .
echo "== build"
mkdir /tmp/bin && ln -s "$(which ld.lld)" /tmp/bin/ld && PATH=/tmp/bin:$PATH && export PATH
clang -nostdinc -O1 -c usdt_test.c -o usdt_test.o
LD_LIBRARY_PATH=/mnt; export LD_LIBRARY_PATH
dtrace -G -s testprov.d -o testprov.o usdt_test.o
ld.lld -o usdt_test -dynamic-linker /libexec/ld-elf.so.1 /mnt/crt1.o /mnt/crti.o usdt_test.o testprov.o /usr/lib/dtrace/drti.o /lib/libc.so.7 /mnt/crtn.o
echo "== run without dtrace"; ./usdt_test | head -n 3
echo "== D: testprov probes (USDT, is-enabled)"
dtrace -n 'testprov$target:::probe1 { printf("probe1 arg0=%d arg1=%s", arg0, copyinstr(arg1)); } testprov$target:::probe2 { printf("probe2 arg0=%d", arg0); }' -c ./usdt_test
echo "== D: pid entry"
dtrace -n 'pid$target::work:entry { printf("work(%d)", arg0); }' -c ./usdt_test
echo "== D: pid return"
dtrace -n 'pid$target::work:return { printf("work returned %d at +%x", arg1, arg0); }' -c ./usdt_test
echo "== end"
cd /; umount /mnt
)GUEST";

// The aarch64 fasttrap provider, user-land tracing (docs/roadmap/arm64-dtrace-userspace.md): the arm64 medium is booted with the kernel and fasttrap.ko under test (loaded
// by the loader from a second disk, so no installed system and no real hardware is involved), a USDT program is built and traced inside the guest.
// KIT holds: kernel, fasttrap.ko, libdtrace.so.2 (the build with the dt_link.c fix), crt1.o, crti.o, crtn.o. The sources are in tests/dtrace-aarch64.
bool run_arm_dtrace_case(const std::string &image, const std::string &base, const std::string &kit, const std::string &srcdir) {
  std::string work = base + "/arm-dtrace";
  must({"rm", "-rf", work});
  must({"mkdir", "-p", work});
  Result r;
  std::string payload = work + "/payload.img", fat = work + "/fat.img", script = work + "/r.sh", nvram = work + "/vars.fd";
  {
    std::ofstream o(script);
    o << kDtraceGuestScript;
  }
  must({"truncate", "-s", "190M", fat});
  must({"mkfs.vfat", "-F", "32", "-n", "DTRKIT", fat});
  for (const char *f : {"kernel", "fasttrap.ko", "libdtrace.so.2", "crt1.o", "crti.o", "crtn.o"}) must({"mcopy", "-i", fat, kit + "/" + f, "::/"});
  for (const char *f : {"usdt_test.c", "testprov.d"}) must({"mcopy", "-i", fat, srcdir + "/" + f, "::/"});
  must({"mcopy", "-i", fat, script, "::/r.sh"});
  must({"truncate", "-s", "200M", payload});
  must({"sgdisk", "-Z", payload});
  must({"sgdisk", "-n", "1:2048:+190M", "-t", "1:0700", "-c", "1:DTRKIT", payload});
  must({"dd", "if=" + fat, "of=" + payload, "bs=1M", "seek=1", "conv=notrunc", "status=none"});
  must({"cp", VARS, nvram});
  {
    Machine m(nvram, {{image, true}, {payload, false}}, work + "/guest.log", work + "/g.sock", 0, true, false, true);
    // The loader menu counts down three seconds: leave it for the prompt, boot the kernel under test from the payload disk (partition 1 of the second disk).
    bool menu = wait_for(m, "Autoboot in", 600);
    CHECK(r, menu, "the loader menu is shown (AAVMF, BOOTAA64.EFI)");
    if (!menu) return false;
    m.send("3", 3);
    m.send("boot disk1p1:/kernel\r", 3);
    bool up = wait_for(m, "Network ready|Using Daemonarchy Base", 900);
    CHECK(r, up, "the kernel under test boots the medium to the installer's session");
    if (!up) return false;
    m.pump(10);
    m.hmp("sendkey alt-f1", 5);   // ttyv0 holds a shell
    m.pump(3);
    type_text(m, "sysctl kern.module_path=/boot/modules;mount -t msdosfs /dev/nda1p1 /mnt;sh /mnt/r.sh;poweroff\n");
    for (int i = 0; i < 600 && m.alive(); i++) m.pump(1);
    CHECK(r, !m.alive(), "the guest ran the script and powered off");
  }
  std::string out;
  run({"mcopy", "-i", payload + "@@1048576", "::/out.txt", "-"}, &out);
  { std::ofstream o(work + "/out.txt"); o << out; }
  say("guest output:\n" + out);
  CHECK(r, found(out, "aarch64|arm64") && found(out, "fasttrap"), "fasttrap.ko loaded into the kernel under test");
  CHECK(r, found(out, "testprov[0-9]+:usdt_test:main:probe1|testprov[0-9]+.*probe1") || found(out, "probe1 arg0=0 arg1=hello"), "the USDT probe fired through dtrace(1)");
  CHECK(r, found(out, "probe1 arg0=0 arg1=hello") && found(out, "probe1 arg0=9 arg1=hello"), "probe1 fired for the first and the last iteration with its integer and string arguments");
  CHECK(r, found(out, "probe2 arg0=1\\b") && found(out, "probe2 arg0=28\\b"), "probe2 fired with the value of work()");
  CHECK(r, found(out, "usdt_test: probe1 is enabled"), "the is-enabled probe read as enabled while a consumer was attached");
  CHECK(r, found(out, "usdt_test: probe1 is not enabled"), "the is-enabled probe read as not enabled without a consumer");
  CHECK(r, found(out, "work\\(0\\)") && found(out, "work\\(9\\)"), "pid$target::work:entry fired with x0 as arg0");
  CHECK(r, found(out, "work returned 1 at") && found(out, "work returned 28 at"), "pid$target::work:return fired with the return value");
  return r.pass;
}

bool run_debug_case(const std::string &image, const std::string &base, const std::string &fakeos, int cycles) {
  std::string work = base + (cycles > 1 ? "/debugloop" : "/debug");
  must({"rm", "-rf", work});
  must({"mkdir", "-p", work});
  Fixture f;
  f.work = work; f.fakeos_src = fakeos; f.nvram = work + "/vars.fd";
  must({"cp", VARS, f.nvram});
  std::string target = work + "/target.img", key = work + "/agent_key";
  must({"truncate", "-s", "24G", target});
  must({"ssh-keygen", "-q", "-t", "ed25519", "-N", "", "-f", key});
  chmod(key.c_str(), 0600);   // a default ACL on the work directory can widen the mode; ssh refuses a private key others can read
  Result r;
  Machine m(f.nvram, {{image, true}, {target, false}}, work + "/debug.log", work + "/d.sock", 2223);
  CHECK(r, wait_for(m, "Press Enter to begin|Using Daemonarchy Base", 1500), "the medium boots to the installer's first dialog");
  m.pump(5);
  m.send("\x03", 5);   // Ctrl-C leaves the installer for a shell
  int failures = 0;
  for (int cycle = 1; cycle <= cycles; cycle++) {
    size_t mark = rendered(m.buf).size();
    m.send("daemonarchy-debug listen 2222\r", 5);
    bool listening = wait_after(m, mark, "Server key: ", 180);
    auto ssh_once = [&](double timeout) {
      int pfd[2];
      if (pipe(pfd) != 0) die("pipe");
      int pid = fork();
      if (pid == 0) {
        dup2(pfd[1], 1); dup2(pfd[1], 2); close(pfd[0]); close(pfd[1]);
        execlp("ssh", "ssh", "-v", "-p", "2223", "-i", key.c_str(), "-o", "IdentitiesOnly=yes", "-o", "StrictHostKeyChecking=no", "-o", "UserKnownHostsFile=/dev/null", "-o", "ConnectTimeout=120",
               "root@127.0.0.1", "echo AGENT-IN; id; uname -a", (char *)nullptr);
        _exit(127);
      }
      close(pfd[1]);
      fcntl(pfd[0], F_SETFL, O_NONBLOCK);
      std::string out;
      auto end = Clock::now() + std::chrono::milliseconds((int)(timeout * 1000));
      bool approved = false;
      while (Clock::now() < end) {
        if (!approved && found(rendered(m.buf), "An agent presents the key", mark)) { approved = true; say("cycle " + std::to_string(cycle) + ": approving"); m.send("y\r", 5); }
        char b[4096];
        ssize_t n = read(pfd[0], b, sizeof b);
        if (n > 0) out.append(b, (size_t)n);
        int st;
        if (waitpid(pid, &st, WNOHANG) == pid) { while ((n = read(pfd[0], b, sizeof b)) > 0) out.append(b, (size_t)n); break; }
        m.pump(1);
      }
      close(pfd[0]);
      return out;
    };
    std::string out = listening ? ssh_once(300) : "";
    bool ok = out.find("AGENT-IN") != std::string::npos && out.find("uid=0(root)") != std::string::npos;
    std::string verbose;   // the client's own account (-v), kept for a failing cycle only
    for (size_t i = 0, j; i < out.size(); i = j + 1) {
      j = out.find('\n', i);
      if (j == std::string::npos) j = out.size();
      std::string line = out.substr(i, j - i);
      if (line.compare(0, 6, "debug1") != 0 || line.find("auth") != std::string::npos || line.find("ey") != std::string::npos) verbose += line + "|";
    }
    say("cycle " + std::to_string(cycle) + ": " + (ok ? "agent ran `id` as root" : "FAILED; client: " + verbose));
    m.send("\r", 5);   // Enter stops the listener
    if (!ok) {   // what the listener and sshd say about it, for whoever reads this log
      failures++;
      say("QEMU monitor: " + m.hmp("info status"));
      m.send("echo SSHD-\"LOG\"; tail -n 20 /var/db/daemonarchy/remote-debug/sshd.log; ls -la /var/db/daemonarchy/remote-debug /var/db/daemonarchy/remote-debug/pending /var/db/daemonarchy/remote-debug/approved; echo SSHD-\"END\"\r", 8);
      wait_for(m, "\nSSHD-END\n", 60);
      say("sshd.log and state: " + between(rendered(m.buf), "SSHD-LOG", "SSHD-END"));
    }
  }
  CHECK(r, failures == 0, "every one of " + std::to_string(cycles) + " rounds: the approved agent ran `id` as root over ssh");
  return r.pass;
}

// Run `cmd` at a shell prompt of the console and return what it printed (between two markers; the echo of the typed line carries quotes, the output does not).
std::string shell_out(Machine &m, const std::string &cmd, const std::string &tag) {
  m.send(cmd + "; echo EN-\"" + tag + "\"\r", 2);
  if (!wait_for(m, "\nEN-" + tag + "\n", 120)) return "<no end marker>";
  std::string t = rendered(m.buf);
  size_t j = t.rfind("\nEN-" + tag + "\n");
  size_t i = t.rfind("EN-\"" + tag + "\"", j);
  return i == std::string::npos ? "<no start>" : t.substr(i, j - i + 1);
}

// Log in on the serial console as root (wait for the prompt first) and wait for a shell.
bool console_login(Machine &m, const std::string &pw, double timeout) {
  if (!wait_for(m, "login:", timeout)) return false;
  m.send("root\r", 2);
  if (!wait_for(m, "assword:", 60)) return false;
  m.send(pw + "\r", 4);
  m.send("echo LI-\"ok\"\r", 2);
  return wait_for(m, "\nLI-ok\n", 120);
}

bool run_rescue_case(const std::string &image, const std::string &base) {
  std::string work = base + "/rescue";
  must({"rm", "-rf", work});
  must({"mkdir", "-p", work});
  std::string nvram = work + "/vars.fd", target = work + "/target.img";
  must({"cp", VARS, nvram});
  must({"truncate", "-s", "24G", target});
  Result r;
  {
    Machine m(nvram, {{image, true}, {target, false}}, work + "/stage1.log", work + "/s1.sock");
    std::string failure;
    int rc = drive_installer(m, 24, &failure, 3600);
    CHECK(r, rc == 1, "the installer reported INSTALL SUCCEEDED");
    if (rc != 1) return false;
    m.send("\r", 5);
    for (auto until = Clock::now() + std::chrono::seconds(300); Clock::now() < until && m.alive();) { m.pump(0.5); std::this_thread::sleep_for(std::chrono::milliseconds(500)); }
  }
  {  // the installed system: the setup step's work is there, the login prompt comes through the recovery console, then the login is broken on purpose
    Machine m(nvram, {{target, false}}, work + "/stage2.log", work + "/s2.sock");
    CHECK(r, console_login(m, "devpass1", 1500), "the installed system's login prompt (through the recovery console) accepts root");
    std::string o = shell_out(m, "cat /etc/ttys /etc/gettytab | grep -c daemonarchy.Rescue", "t");
    CHECK(r, o.find("\n3\n") != std::string::npos, "the rescue setup step put the recovery console in /etc/ttys (two lines) and /etc/gettytab");
    o = shell_out(m, "cat /var/db/daemonarchy/rescue/accounts", "a");
    CHECK(r, o.find("tester") != std::string::npos && o.find("root") != std::string::npos, "the account record names root and the installed user");
    shell_out(m, "bectl create old && echo MARK-be=default > /etc/which-be && mv /usr/bin/login /usr/bin/login.orig && sync", "b");
    m.send("reboot\r", 5);
    for (auto until = Clock::now() + std::chrono::seconds(300); Clock::now() < until && m.alive();) m.pump(1);
  }
  {  // the login is broken: the menu
    Machine m(nvram, {{target, false}}, work + "/stage3.log", work + "/s3.sock");
    CHECK(r, wait_for(m, "Daemonarchy rescue", 1500) && found(rendered(m.buf), "Login unavailable: /usr/bin/login"), "the rescue menu is shown and says why: Login unavailable");
    m.pump(3);
    m.send("3\r", 3);
    for (int i = 0; i < 3; i++) { if (wait_for(m, "root password:", 30)) m.send("wrong\r", 4); }
    CHECK(r, found(rendered(m.buf), "Wrong password"), "a wrong root password is refused");
    m.send("2\r", 3);
    CHECK(r, wait_for(m, "Accounts:", 30), "reset a password: the accounts are listed");
    m.send("1\r", 3);
    CHECK(r, wait_for(m, "New password for root", 30), "it asks for the new password");
    m.send("newpass1\r", 2);
    wait_for(m, "Again:", 30);
    m.send("newpass1\r", 4);
    CHECK(r, wait_for(m, "The password of root is changed", 60), "the password is reset");
    m.send("3\r", 3);
    CHECK(r, wait_for(m, "root password:", 30), "the shell asks for root's password");
    m.send("newpass1\r", 5);
    m.send("echo SH-\"ok\"; mv /usr/bin/login.orig /usr/bin/login; bectl list; echo SH-\"end\"\r", 3);
    CHECK(r, wait_for(m, "\nSH-ok\n", 60), "a root shell opens with the NEW password (crypt check works, the reset took)");
    wait_for(m, "\nSH-end\n", 60);
    m.send("exit\r", 3);
    wait_for(m, "Choose \\[1-8\\]", 30);
    m.send("1\r", 4);
    CHECK(r, wait_for(m, "b2\\. old", 60), "the boot menu lists the boot environment old and the generation entry");
    m.send("b2\r", 3);
    wait_for(m, "permanent boot environment", 60);
    m.send("n\r", 5);
    CHECK(r, wait_for(m, "boots once", 60), "bectl activate -t made old the boot environment for the next boot only");
    wait_for(m, "Reboot now", 30);
    m.send("y\r", 5);
    for (auto until = Clock::now() + std::chrono::seconds(300); Clock::now() < until && m.alive();) m.pump(1);
  }
  {  // booted into old: the old password works, the root dataset is old, the marker made after the clone is absent
    Machine m(nvram, {{target, false}}, work + "/stage4.log", work + "/s4.sock");
    CHECK(r, console_login(m, "devpass1", 1500), "the machine boots and root logs in with the password from before the reset (that is boot environment old)");
    std::string o = shell_out(m, "kenv vfs.root.mountfrom; ls /etc/which-be", "d");
    CHECK(r, o.find("zfs:zroot/ROOT/old") != std::string::npos, "the machine landed in zroot/ROOT/old");
    m.send("reboot\r", 5);
    for (auto until = Clock::now() + std::chrono::seconds(300); Clock::now() < until && m.alive();) m.pump(1);
  }
  {  // one-time: back in default with the reset password and the login restored; force on shows the menu although the login works
    Machine m(nvram, {{target, false}}, work + "/stage5.log", work + "/s5.sock");
    CHECK(r, console_login(m, "newpass1", 1500), "the next boot is the default environment again: the reset password and the restored login work");
    std::string o = shell_out(m, "kenv vfs.root.mountfrom; cat /etc/which-be", "e");
    CHECK(r, o.find("zfs:zroot/ROOT/default") != std::string::npos && o.find("MARK-be=default") != std::string::npos, "the root is zroot/ROOT/default");
    m.send("daemonarchy-rescue force on; exit\r", 5);
    CHECK(r, wait_for(m, "The recovery menu was requested", 300), "force on: the menu is shown although the login works");
  }
  return r.pass;
}

}  // namespace

int main(int argc, char **argv) {
  std::string image, work, fakeos = "tests/installer-media/fakeos.c", kit, dtrace_src = "tests/dtrace-aarch64";
  std::vector<std::string> cases;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    if (a == "--image" && i + 1 < argc) image = argv[++i];
    else if (a == "--work" && i + 1 < argc) work = argv[++i];
    else if (a == "--fakeos" && i + 1 < argc) fakeos = argv[++i];
    else if (a == "--kit" && i + 1 < argc) kit = argv[++i];
    else if (a == "--dtrace-src" && i + 1 < argc) dtrace_src = argv[++i];
    else if (a == "--arch" && i + 1 < argc) {
      std::string v = argv[++i];
      if (v == "aarch64") { g_arm = true; CODE = "/usr/share/AAVMF/AAVMF_CODE.fd"; VARS = "/usr/share/AAVMF/AAVMF_VARS.fd"; }
      else if (v != "amd64") { fprintf(stderr, "--arch is amd64 or aarch64\n"); return 64; }
    }
    else cases.push_back(a);
  }
  if (image.empty() || work.empty() || cases.empty()) {
    fprintf(stderr, "usage: acceptance --image IMAGE.img --work DIR [--fakeos fakeos.c] [--arch amd64|aarch64] arm-blank|arm-dtrace|blank|windows|toosmall|console|vt|brand|net|netfailover|debug|debugloop|rescue|all...\n");
    return 64;
  }
  if (cases.size() == 1 && cases[0] == "all") cases = {"blank", "windows", "toosmall", "console", "vt", "brand", "net", "netfailover", "debug", "rescue"};
  if (image[0] != '/') image = std::string(getcwd(nullptr, 0)) + "/" + image;
  if (work[0] != '/') work = std::string(getcwd(nullptr, 0)) + "/" + work;
  if (fakeos[0] != '/') fakeos = std::string(getcwd(nullptr, 0)) + "/" + fakeos;
  if (!kit.empty() && kit[0] != '/') kit = std::string(getcwd(nullptr, 0)) + "/" + kit;
  if (dtrace_src[0] != '/') dtrace_src = std::string(getcwd(nullptr, 0)) + "/" + dtrace_src;
  must({"mkdir", "-p", work});
  g_log.open(work + "/acceptance.log", std::ios::app);
  bool all = true;
  for (auto &c : cases) {
    bool ok;
    if (c == "blank") ok = run_install_case(image, work, fakeos, "blank", false, 20, false);
    else if (c == "windows") ok = run_install_case(image, work, fakeos, "windows", true, 20, false);
    else if (c == "toosmall") ok = run_install_case(image, work, fakeos, "toosmall", true, 8, true);
    else if (c == "debug") ok = run_debug_case(image, work, fakeos, 1);
    else if (c == "net") ok = run_net_case(image, work, false);
    else if (c == "netfailover") ok = run_net_case(image, work, true);
    else if (c == "vt") ok = run_vt_case(image, work);
    else if (c == "brand") ok = run_brand_case(image, work);
    else if (c == "ui") ok = run_ui_case(image, work);
    else if (c == "debugloop") ok = run_debug_case(image, work, fakeos, 12);
    else if (c == "rescue") ok = run_rescue_case(image, work);
    else if (c == "console") ok = run_console_case(image, work, fakeos);
    else if (c == "arm-blank") ok = run_arm_install_case(image, work);
    else if (c == "arm-dtrace") ok = run_arm_dtrace_case(image, work, kit, dtrace_src);
    else { fprintf(stderr, "unknown case %s\n", c.c_str()); return 64; }
    say("CASE " + c + ": " + (ok ? "PASS" : "FAIL"));
    all = all && ok;
  }
  say(std::string("RESULT: ") + (all ? "PASS" : "FAIL"));
  return all ? 0 : 1;
}
