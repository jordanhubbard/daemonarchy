// SPDX-License-Identifier: BSD-2-Clause
// debkmods on a synthetic .deb (ar of debian-binary, control.tar.xz, data.tar.xz with xz-compressed modules, one of them under a GNU long name):
// the modules come out byte for byte, a wrong digest is refused, a missing module and an unknown output name are refused, the hash file is written.
#include <cstring>

#include "testing.h"

namespace {
std::string xz(const std::string &d) { std::string o; CHECK_EQ(bt::run_pipe({"xz", "-zc"}, d, &o), 0); return o; }
std::string octal_field(size_t v, size_t n) { char b[32]; snprintf(b, sizeof b, "%0*zo", int(n - 1), v); return std::string(b, n - 1) + '\0'; }
std::string tar_entry(const std::string &name, const std::string &data, char type = '0') {
  std::string h(512, '\0');
  memcpy(&h[0], name.data(), std::min<size_t>(name.size(), 100));
  memcpy(&h[100], "0000644", 8);
  memcpy(&h[124], octal_field(data.size(), 12).data(), 12);
  h[156] = type;
  memcpy(&h[148], "        ", 8);
  size_t sum = 0;
  for (char c : h) sum += static_cast<unsigned char>(c);
  memcpy(&h[148], octal_field(sum, 7).data(), 7);
  h[155] = ' ';
  std::string body = data + std::string((512 - data.size() % 512) % 512, '\0');
  return h + body;
}
std::string ar_member(const std::string &name, const std::string &data) {
  char h[61];
  snprintf(h, sizeof h, "%-16s%-12d%-6d%-6d%-8s%-10zu`\n", (name + "/").c_str(), 0, 0, 0, "100644", data.size());
  return std::string(h, 60) + data + (data.size() & 1 ? "\n" : "");
}
const std::string kLong = "./lib/modules/6.12.96+rpt-rpi-v8/kernel/drivers/gpu/drm/vc4/a-rather-long-directory-name-to-need-a-gnu-long-name/vc4.ko.xz";

struct Fixture {
  std::string dir, deb, table, ko_a = "module a\n", ko_b = std::string(3000, 'b');
  Fixture() {
    dir = tt::tmpdir();
    std::string tar = tar_entry("./etc/other", "x") + tar_entry("././@LongLink", kLong + '\0', 'L') + tar_entry("placeholder", xz(ko_b)) +
                      tar_entry("./lib/modules/a.ko.xz", xz(ko_a)) + std::string(1024, '\0');
    deb = dir + "/pi.deb";
    tt::put(deb, "!<arch>\n" + ar_member("debian-binary", "2.0\n") + ar_member("control.tar.xz", xz("c")) + ar_member("data.tar.xz", xz(tar)));
    table = dir + "/table";
    tt::put(table, "a.ko\tlib/modules/a.ko.xz\t" + tt::sha(ko_a) + "\nb.ko\t" + kLong.substr(2) + "\t" + tt::sha(ko_b) + "\n");
  }
  int run(const std::vector<std::string> &extra, std::string *err = nullptr) {
    std::vector<std::string> a = {getenv("DEBKMODS"), "EXTRACT", deb};
    a.insert(a.end(), extra.begin(), extra.end());
    std::string out, e;
    int rc = bt::run_capture(a, "", &out, &e);
    if (err) *err = e;
    return rc;
  }
};
}  // namespace

TEST(modules_are_extracted_byte_for_byte_and_hashed) {
  Fixture f;
  CHECK_EQ(f.run({f.dir + "/out/a.ko", f.dir + "/out/b.ko", "--table", f.table, "--sha256-file", f.dir + "/sums"}), 0);
  CHECK_EQ(bt::read_file(f.dir + "/out/a.ko"), f.ko_a);
  CHECK_EQ(bt::read_file(f.dir + "/out/b.ko"), f.ko_b);
  CHECK_EQ(bt::read_file(f.dir + "/sums"), tt::sha(f.ko_a) + "  a.ko\n" + tt::sha(f.ko_b) + "  b.ko\n");
}

TEST(a_directory_holding_one_deb_is_accepted) {
  Fixture f;
  std::string e;
  std::vector<std::string> a = {getenv("DEBKMODS"), "EXTRACT", f.dir, f.dir + "/o/a.ko", "--table", f.table};
  CHECK_EQ(bt::run_capture(a, "", &e, &e), 0);
  CHECK_EQ(bt::read_file(f.dir + "/o/a.ko"), f.ko_a);
}

TEST(uncompressed_modules_are_verified_and_extracted) {
  Fixture f;
  std::string tar = tar_entry("./lib/modules/a.ko", f.ko_a) + std::string(1024, '\0');
  tt::put(f.deb, "!<arch>\n" + ar_member("data.tar.xz", xz(tar)));
  tt::put(f.table, "a.ko\tlib/modules/a.ko\t" + tt::sha(f.ko_a) + "\n");
  CHECK_EQ(f.run({f.dir + "/plain/a.ko", "--table", f.table}), 0);
  CHECK_EQ(bt::read_file(f.dir + "/plain/a.ko"), f.ko_a);
  tt::put(f.table, "a.ko\tlib/modules/a.ko\t" + std::string(64, '0') + "\n");
  std::string err;
  CHECK(f.run({f.dir + "/bad/a.ko", "--table", f.table}, &err) != 0);
  CHECK(err.find("sha256 mismatch") != std::string::npos);
}

TEST(a_module_with_the_wrong_digest_is_refused_and_not_written) {
  Fixture f;
  tt::put(f.table, "a.ko\tlib/modules/a.ko.xz\t" + std::string(64, '0') + "\n");
  std::string err;
  CHECK(f.run({f.dir + "/o/a.ko", "--table", f.table}, &err) != 0);
  CHECK(err.find("sha256 mismatch") != std::string::npos);
  struct stat st;
  CHECK(stat((f.dir + "/o/a.ko").c_str(), &st) != 0);
}

TEST(a_missing_member_and_an_unknown_name_are_refused) {
  Fixture f;
  tt::put(f.table, "a.ko\tlib/modules/nope.ko.xz\t" + tt::sha(f.ko_a) + "\n");
  std::string err;
  CHECK(f.run({f.dir + "/o/a.ko", "--table", f.table}, &err) != 0);
  CHECK(err.find("missing module") != std::string::npos);
  CHECK(f.run({f.dir + "/o/unknown.ko"}, &err) != 0);
  CHECK(err.find("unknown output module") != std::string::npos);
}

TEST_MAIN()
