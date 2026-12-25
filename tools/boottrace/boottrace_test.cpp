// SPDX-License-Identifier: BSD-2-Clause
// Host checks for the boottrace decoder and stick manager (ported from tests/boottrace-tools.py).
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>

#include "decode.hpp"
#include "stick.hpp"

using namespace bt;
static int failures = 0;
#define CHECK(...) do { if (!(__VA_ARGS__)) { std::cerr << __FILE__ << ":" << __LINE__ << ": CHECK failed: " #__VA_ARGS__ "\n"; failures++; } } while (0)
#define HAS(s, sub) do { if ((s).find(sub) == std::string::npos) { std::cerr << __FILE__ << ":" << __LINE__ << ": missing \"" << (sub) << "\" in:\n" << (s) << "\n"; failures++; } } while (0)

static void put16(std::string& s, unsigned v) { s += char(v & 255); s += char(v >> 8 & 255); }
static void put32(std::string& s, uint32_t v) { put16(s, v & 0xFFFF); put16(s, v >> 16); }
static void pads(std::string& s, const std::string& t, size_t n) { s += t.substr(0, n); s += std::string(n - std::min(n, t.size()), '\0'); }

static std::string step(uint32_t seq, uint32_t index, const std::string& text, unsigned kind = 3) {
  std::string s;
  for (uint32_t v : {seq, index, 0u, 0u, index * 10}) put32(s, v);
  put16(s, kind); put16(s, 0);
  pads(s, text, 40);
  return s;
}

static std::string loader_rec(uint32_t flags = 0x9, uint32_t stp = 7, const std::string& text = "booting 0002") {
  std::string s = "DBTLDR01";
  for (uint32_t v : {77u, 2u, stp, flags, 1u, 0u, 1u, 3u, 1u, 2u, 0u, 2u, 0u, 1u}) put32(s, v);
  pads(s, text, 64);
  return s;
}

static const unsigned char GUIDB[16] = {0x38, 0xdf, 0x62, 0x92, 0x48, 0xe4, 0x99, 0x4c, 0xbd, 0xd0, 0xe7, 0x0e, 0xad, 0xa0, 0xfa, 0xa1};
static const unsigned char AUTHB[16] = {0x78, 0x2c, 0xf3, 0xaa, 0x7b, 0x94, 0x9a, 0x43, 0xa1, 0x80, 0x2e, 0x14, 0x4e, 0xc3, 0x77, 0x92};

static std::string var(const std::string& name, unsigned state, const std::string& payload) {
  std::string n;
  for (char c : name + std::string(1, '\0')) { n += c; n += '\0'; }
  std::string h;
  put16(h, 0x55AA); h += char(state); h += '\0'; put32(h, 7);
  h += std::string(8, '\0'); h += std::string(16, '\0'); put32(h, 0); put32(h, n.size()); put32(h, payload.size());
  h += std::string((const char*)GUIDB, 16);
  std::string blob = h + n + payload;
  blob += std::string((4 - blob.size() % 4) % 4, '\0');
  return blob;
}

static std::string store_of(const std::string& body) {
  std::string s(72, '\0');
  s += std::string((const char*)AUTHB, 16);
  put32(s, 28 + body.size() + 64);
  s += std::string(8, '\0') + body + std::string(64, '\xff');
  return s;
}

static std::string record(uint32_t status = 1, const std::string& msgs = "atrtc0: Warning: Couldn't map I/O.\n") {
  std::string crumbs;
  auto crumb = [&](uint32_t idx, uint32_t ms, unsigned kind, unsigned cpu, uint32_t a, const char* t) {
    put32(crumbs, idx); put32(crumbs, ms); put16(crumbs, kind); put16(crumbs, cpu); put32(crumbs, a); put32(crumbs, 0);
    pads(crumbs, t, 76);
  };
  crumb(41, 1200, 1, 0, 0x3800000, "configure_first");
  crumb(42, 1250, 3, 1, 0, "attach atrtc0 on isa1 drv atrtc ");
  std::string h = "DBTRACE1";
  put16(h, 1); put16(h, 128); put16(h, 96); put16(h, 2);
  uint32_t rest[] = {0, 7, status, 0, 42, 0xFFFFFFFFu, (uint32_t)msgs.size(), 1250, 200, 150, 12, 3};
  for (uint32_t v : rest) put32(h, v);
  pads(h, "FreeBSD 16.0-CURRENT #0 test", 64);
  std::string data = h + crumbs + msgs;
  std::string size;
  put32(size, data.size());
  return data.substr(0, 16) + size + data.substr(20);
}

static std::string mkdtemp_() {
  char t[] = "/tmp/boottrace-test-XXXXXX";
  CHECK(mkdtemp(t));
  return t;
}
static void put(const std::string& p, const std::string& d) { std::ofstream(p, std::ios::binary) << d; }
static std::string get(const std::string& p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }
static long fsize(const std::string& p) { struct stat st; return stat(p.c_str(), &st) ? -1 : (long)st.st_size; }
static ino_t ino(const std::string& p) { struct stat st; stat(p.c_str(), &st); return st.st_ino; }
static bool present(const std::string& p) { struct stat st; return stat(p.c_str(), &st) == 0; }
static int shell(const std::string& c) { return system(c.c_str()); }
static bool have(const char* tool) { return shell(std::string("command -v ") + tool + " >/dev/null 2>&1") == 0; }

static std::string stick(std::vector<std::string> a) { std::ostringstream o; stick_main(a, o); return o.str(); }
static bool stick_exits(std::vector<std::string> a) {
  try { std::ostringstream o; stick_main(a, o); } catch (const Exit&) { return true; }
  return false;
}
static std::string dec(const std::vector<std::string>& a) {
  std::ostringstream o;
  decode_main(a, o);
  return o.str();
}
static size_t lines_of(const std::string& s) { size_t n = 0; for (char c : s) n += c == '\n'; return n; }
static bool is_match(const std::string& s, const std::string& re_prefix) { return s.rfind(re_prefix, 0) == 0; }

static void test_decoder() {
  CHECK(sizeof(int) >= 4);
  Record rec = decode(record());
  CHECK(rec.seq == 7);
  CHECK(rec.crumbs.back().kind == "attach");
  std::string text = report(rec, {});
  HAS(text, "Status: INCOMPLETE");
  HAS(text, "Last step: #42 1.250s cpu1 attach: attach atrtc0 on isa1");
  HAS(text, "[sub 0x3800000 order 0x0]");
  HAS(text, "Couldn't map I/O");
  HAS(text, "200 KiB, 12 KiB written, 3 breadcrumbs");
  HAS(text, "Persisted: coarse before debug.boottrace.from_sub");

  // a breadcrumb newer than the record
  std::string s;
  for (uint32_t v : {9u, 57u, 0x4800000u, 0u, 2000u}) put32(s, v);
  put16(s, 1); put16(s, 0); pads(s, "initclocks", 40);
  auto one = decode_step(s);
  CHECK(one);
  text = report(rec, {*one});
  HAS(text, "Last step: #57 2.000s cpu0 sysinit: initclocks [sub 0x4800000");
  HAS(text, "breadcrumb #9; the full record below is from step #42");

  // ring sorted by sequence
  auto ring = decode_ring({step(18, 60, "attach hpet0"), step(19, 61, "probe acpi_lid0"), step(17, 59, "attach atrtc0"),
                           std::nullopt, std::string()});
  CHECK(ring.size() == 3 && ring[0].seq == 17 && ring[1].seq == 18 && ring[2].seq == 19);
  text = report(rec, ring);
  HAS(text, "Last step: #61 0.610s cpu0 attach: probe acpi_lid0");
  HAS(text, "NVRAM breadcrumb ring, 3 newest (oldest first):\n  b17 #59");
  CHECK(text.find("b18 #60") < text.find("b19 #61"));

  // errors
  bool threw = false;
  try { decode(record().substr(0, 200)); } catch (const std::invalid_argument&) { threw = true; }
  CHECK(threw);
}

static void test_vars_and_efivarfs() {
  std::string d = mkdtemp_();
  std::string st = store_of(var(VARNAME, 0x3F, record()) + var("DBTStep00", 0x3C, step(1, 50, "stale copy")) +
                            var("DBTStep00", 0x3F, step(3, 52, "attach c")) + var("DBTStep01", 0x3F, step(2, 51, "attach b")) +
                            var("DBTLoader", 0x3F, loader_rec()));
  put(d + "/vars.fd", st);
  std::string out = dec({d + "/vars.fd", "--vars"});
  HAS(out, "Last step: #52");
  HAS(out, "NVRAM breadcrumb ring, 2 newest");
  CHECK(out.find("stale copy") == std::string::npos);
  HAS(out, "Loader self-report (EFI variable DBTLoader): cycle 2 (epoch 77) reached 'booting'; stick via raw blocks (SLOTS.MAP); flags running,block-map");
  HAS(out, "wrote next=3 traces=1 pending=0002, status 0, read-back ok");
  put(d + "/vars.fd", store_of(var(VARNAME, 0x3F, record()) + var("DBTStep", 0x3F, step(9, 57, "initclocks", 1))));
  HAS(dec({d + "/vars.fd", "--vars"}), "Last step: #57");

  // copies are counted, the live one is decoded
  auto sv = scan_vars(store_of(var(VARNAME, 0x3C, record(1)) + var(VARNAME, 0x3F, record(2))));
  CHECK(sv.first == 2 && sv.second && decode(*sv.second).status == 2);

  // efivarfs reads its siblings
  std::string attr("\x07\0\0\0", 4), g = GUID_TEXT;
  put(d + "/" + VARNAME + "-" + g, attr + record());
  put(d + "/DBTStep05-" + g, attr + step(40, 90, "attach nvme0"));
  put(d + "/DBTStep06-" + g, attr + step(41, 91, "probe xhci0"));
  put(d + "/DBTLoader-" + g, attr + loader_rec(0x2, 8, "STICK WRITES ARE NOT PERSISTING."));
  out = dec({d + "/" + VARNAME + "-" + g, "--efivarfs"});
  HAS(out, "Last step: #91");
  HAS(out, "flags NOT-PERSISTING");
  shell("rm -rf " + d);
}

static void test_stick_dir() {
  std::string d = mkdtemp_();
  stick({"init", d});
  // keys
  put(d + "/k1.pub", "ssh-ed25519 AAAAC3Nza one@host\n# c\n\necdsa-sha2-nistp256 AAAA two@host\n");
  stick({"keys", d, d + "/k1.pub"});
  CHECK(lines_of(get(d + "/KEYS/authorized_keys")) == 2);
  put(d + "/k2.pub", "ssh-ed25519 AAAAC3Nza one@host\nssh-ed25519 BBBB three@host\n");
  stick({"keys", d, d + "/k2.pub"});
  CHECK(lines_of(get(d + "/KEYS/authorized_keys")) == 3);
  stick({"keys", d, d + "/k2.pub", "--replace"});
  CHECK(lines_of(get(d + "/KEYS/authorized_keys")) == 2);
  put(d + "/bad", "-----BEGIN OPENSSH PRIVATE KEY-----\nabc\n");
  CHECK(stick_exits({"keys", d, d + "/bad"}));
  put(d + "/junk", "hello world\n");
  CHECK(stick_exits({"keys", d, d + "/junk"}));
  CHECK(lines_of(get(d + "/KEYS/authorized_keys")) == 2);

  // network
  CHECK(stick_exits({"network", d}));
  put(d + "/ADDRESS.TXT", "address=10.0.2.15\nport=2222\n");
  HAS(stick({"network", d}), "address=10.0.2.15");

  // experiments
  auto exps = parse_experiments("[a]\nread-conf /boot/d/1\nx.y=1\n\n[b]\nunset z\n");
  CHECK(exps.size() == 2 && exps[0].name == "a" && exps[1].name == "b" && exps[0].lines.size() == 2);
  bool t1 = false, t2 = false;
  try { parse_experiments("boot -s\n"); } catch (const std::invalid_argument&) { t1 = true; }
  try { parse_experiments("[a]\nboot -s\n"); } catch (const std::invalid_argument&) { t2 = true; }
  CHECK(t1 && t2);

  // init, queue, traces
  put(d + "/q.txt", "[one]\nread-conf /boot/d/1\n[two]\nhint.hpet.0.disabled=1\n");
  ino_t before = ino(d + "/STATE.TXT");
  stick({"queue", d, d + "/q.txt"});
  std::string state = get(d + "/STATE.TXT");
  CHECK(is_match(state, "next=1\ntraces=0\npending=\nepoch="));
  CHECK(fsize(d + "/STATE.TXT") == (long)STATE_SIZE);
  CHECK(ino(d + "/STATE.TXT") == before);  // rewritten in place, not replaced
  CHECK(fsize(d + "/TRACES/0200.TXT") == (long)SLOT_SIZE);
  HAS(get(d + "/QUEUE/0002.CNF"), "hint.hpet.0.disabled=1");
  put(d + "/TRACES/0001.TXT", "experiment: 0001\nStatus: INCOMPLETE: x\nLast step: #3 attach\n");
  put(d + "/STATE.TXT", "next=2\ntraces=1\npending=0001\n");
  stick({"queue", d, d + "/q.txt"});
  CHECK(present(d + "/TRACES/0001.TXT"));
  CHECK(is_match(get(d + "/STATE.TXT"), "next=1\ntraces=1\npending=\nepoch="));
  stick({"queue", d, d + "/q.txt", "--reset-traces"});
  CHECK(get(d + "/TRACES/0001.TXT").compare(0, EMPTY.size(), EMPTY) == 0);
  CHECK(fsize(d + "/TRACES/0001.TXT") == (long)SLOT_SIZE);
  shell("rm -rf " + d);
}

static void test_summaries_and_map() {
  std::string old = "Daemonarchy hardware trace 0001\nexperiment: 0001\nnvram: write #3\n\nStatus: INCOMPLETE: x\n"
                    "Last step: #3 attach\nRecent steps (oldest first):\n  #3 attach\n";
  CHECK(summarize(old) == std::make_tuple(std::string("0001"), std::string("INCOMPLETE: x"), std::string("#3 attach"), std::string()));
  CHECK(ring(old).empty());
  std::string nw = "Daemonarchy hardware trace 0002\nexperiment: 0002\nloader now: cycle 3, stick via raw blocks (SLOTS.MAP) (ok)\n"
                   "Status: INCOMPLETE: y\nLast step: #9 probe\nNVRAM breadcrumb ring, 2 newest (oldest first):\n  b4 #8 attach\n"
                   "  b5 #9 probe\nLast kernel messages:\n  z\n";
  CHECK(std::get<3>(summarize(nw)) == "cycle 3, stick via raw blocks (SLOTS.MAP) (ok)");
  CHECK((ring(nw) == std::vector<std::string>{"b4 #8 attach", "b5 #9 probe"}));

  std::vector<std::tuple<std::string, uint64_t, uint64_t>> files{{"STATE.TXT", 8192, 512}, {"TRACES/0001.TXT", 16384, 16384}};
  std::string text = make_map(2048, 4096, 4096, files);
  ParsedMap m = parse_map(text + std::string(100, '\n'));
  CHECK(m.files["TRACES/0001.TXT"] == std::make_pair<uint64_t, uint64_t>(16384, 16384));
  auto with = [&](std::vector<std::tuple<std::string, uint64_t, uint64_t>> f) { return f; };
  auto extra = files; extra.emplace_back("X", 8192, 512);
  std::string replaced = text;
  replaced.replace(replaced.find("part_lba=2048"), 13, "part_lba=2049");
  std::vector<std::string> bad{replaced,                                            // checksum
                               make_map(2048, 4096, 4096, extra),                   // overlap
                               make_map(2048, 4096, 4096, with({{"X", 8193, 512}})),  // unaligned
                               make_map(2048, 20, 4096, with({{"X", 8192, 4096}})),   // outside
                               make_map(2048, 4096, 4096, with({{"X", 2048, 512}})),  // metadata
                               make_map(2048, 4096, 4096, {})};
  for (auto& b : bad) {
    bool threw = false;
    try { parse_map(b); } catch (const std::invalid_argument&) { threw = true; }
    CHECK(threw);
  }
}

static void test_block_map() {
  if (!(have("sgdisk") && have("mkfs.fat") && have("mcopy"))) {
    std::cerr << "skip block map: sgdisk, mkfs.fat and mtools are needed\n";
    return;
  }
  std::string d = mkdtemp_(), img = d + "/stick.img";
  { std::ofstream f(img, std::ios::binary); }
  CHECK(truncate(img.c_str(), 1 << 20) == 0);
  stick({"add-partition", img, "--size-mib", "64"});
  stick({"init", img});
  ParsedMap m = check_map(img);
  GptPart p = gpt_partition(img);
  CHECK(m.part_lba == p.first && m.part_sectors == p.count);
  CHECK((int)m.files.size() == 1 + SLOTS);
  auto raw = [&](const ParsedMap& mm, const std::string& name) {
    auto e = mm.files.at(name);
    std::ifstream f(img, std::ios::binary);
    f.seekg(mm.part_lba * 512 + e.first);
    std::string b(e.second, '\0');
    f.read(b.data(), b.size());
    return b;
  };
  Volume vol(img);
  CHECK(raw(m, "STATE.TXT") == *vol.read("STATE.TXT"));
  CHECK(raw(m, "TRACES/0200.TXT") == *vol.read("TRACES/0200.TXT"));
  CHECK(raw(m, "TRACES/0007.TXT").compare(0, EMPTY.size(), EMPTY) == 0);

  // queue rewrites in place
  put(d + "/q.txt", "[one]\nread-conf /boot/d/1\n");
  stick({"queue", img, d + "/q.txt"});
  CHECK(check_map(img) == m);
  std::string state = raw(m, "STATE.TXT");
  CHECK(is_match(state, "next=1\ntraces=0\npending=\nepoch="));
  { Volume v2(img); CHECK(*v2.read("STATE.TXT") == state); }
  {  // what the loader writes raw, mtools sees
    auto e = m.files.at("TRACES/0001.TXT");
    std::fstream f(img, std::ios::in | std::ios::out | std::ios::binary);
    f.seekp(m.part_lba * 512 + e.first);
    f << padded("Daemonarchy hardware trace 0001\n", e.second);
  }
  { Volume v2(img); CHECK(v2.read("TRACES/0001.TXT")->compare(0, 32, "Daemonarchy hardware trace 0001\n") == 0); }

  // a corrupt map is rejected, and rewritten by write-map
  {
    int fd = open(img.c_str(), O_RDONLY);
    Fat32 fat(fd, m.part_lba * 512);
    auto ext = fat.extent(MAP_NAME);
    close(fd);
    std::fstream f(img, std::ios::in | std::ios::out | std::ios::binary);
    f.seekp(m.part_lba * 512 + ext.first + 60);
    f << "9";
  }
  bool threw = false;
  try { check_map(img); } catch (const std::invalid_argument&) { threw = true; }
  CHECK(threw);
  CHECK(stick_exits({"status", img}));
  stick({"write-map", img});
  check_map(img);

  // a fragmented file is refused
  std::string spec = img + "@@" + std::to_string(p.first * 512);
  put(d + "/c", std::string(8192, 'c'));
  CHECK(shell("MTOOLS_SKIP_CHECK=1 mcopy -i '" + spec + "' " + d + "/c ::/C >/dev/null 2>&1") == 0);
  {
    int fd = open(img.c_str(), O_RDWR);
    Fat32 fat(fd, p.first * 512);
    uint32_t first = std::get<0>(*fat.lookup("C"));
    uint64_t at = p.first * 512 + (uint64_t)fat.reserved * fat.bps + (uint64_t)first * 4;
    uint32_t v = first + 2;
    CHECK(pwrite(fd, &v, 4, at) == 4);  // C jumps from its first cluster to its third
    Fat32 again(fd, p.first * 512);
    bool frag = false;
    try { again.extent("C"); } catch (const std::invalid_argument& e) { frag = std::strstr(e.what(), "not contiguous"); }
    CHECK(frag);
    close(fd);
  }
  shell("rm -rf " + d);
}

static void test_windows_reader() {
  if (!have("pwsh")) { std::cerr << "skip windows reader: PowerShell is not installed\n"; return; }
  std::string d = mkdtemp_();
  put(d + "/r.bin", record());
  std::string script = get("tools/windows/read-boottrace.ps1");
  auto a = script.find("function Get-CString"), b = script.find("[DaemonarchyFirmware]::EnablePrivilege()");
  CHECK(a != std::string::npos && b != std::string::npos);
  std::string body = "$VarName = 'DaemonarchyBootTrace'\n" + script.substr(a, b - a) +
                     "\nFormat-BootTrace ([IO.File]::ReadAllBytes('" + d + "/r.bin')) $null\n";
  put(d + "/body.ps1", body);
  CHECK(shell("pwsh -NoProfile -File " + d + "/body.ps1 > " + d + "/out.txt 2>/dev/null") == 0);
  std::string out = get(d + "/out.txt");
  HAS(out, "Last step: #42 1.250s cpu1 attach: attach atrtc0");
  HAS(out, "[sub 0x3800000 order 0x0]");
  HAS(out, "200 KiB, 12 KiB written, 3 breadcrumbs");
  shell("rm -rf " + d);
}

int main() {
  test_decoder();
  test_vars_and_efivarfs();
  test_stick_dir();
  test_summaries_and_map();
  test_block_map();
  test_windows_reader();
  if (failures) { std::cerr << failures << " check(s) failed\n"; return 1; }
  std::cout << "ok\n";
  return 0;
}
