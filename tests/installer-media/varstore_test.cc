// varstore_test: the variable store writer and reader against a synthetic empty store, and (when OVMF is installed) against the real template.
#include <cstdio>
#include <fstream>
#include <sstream>

#include "tests/installer-media/varstore.h"

static int failures = 0;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static std::string empty_store() {
  std::string img(0x84000, '\xff');
  for (size_t i = 0; i < 16; i++) img[i] = 0;
  img.replace(40, 4, "_FVH");
  img[48] = 72; img[49] = 0;   // HeaderLength
  const unsigned char guid[16] = {0x78, 0x2c, 0xf3, 0xaa, 0x7b, 0x94, 0x9a, 0x43, 0xa1, 0x80, 0x2e, 0x14, 0x4e, 0xc3, 0x77, 0x92};
  img.replace(72, 16, std::string(reinterpret_cast<const char *>(guid), 16));
  unsigned size = 0x3ffb8;
  img.replace(88, 4, std::string(reinterpret_cast<const char *>(&size), 4));
  return img;
}

int main() {
  std::string img = empty_store();
  CHECK(varstore::parse(img).empty());
  varstore::Variable order{varstore::global_guid(), varstore::ATTR_NV_BS_RT, std::string("\x05\x00\x01\x00", 4)};
  varstore::Variable entry{varstore::global_guid(), varstore::ATTR_NV_BS_RT, std::string(123, 'x')};
  std::string built = varstore::build(img, {{"BootOrder", order}, {"Boot0005", entry}});
  auto back = varstore::parse(built);
  CHECK(back.size() == 2);
  CHECK(back["BootOrder"].data == order.data && back["BootOrder"].attributes == 7 && back["Boot0005"].data == entry.data && back["Boot0005"].guid == varstore::global_guid());
  // a second write replaces by name and keeps the others
  order.data = std::string("\x07\x00", 2);
  auto again = varstore::parse(varstore::build(built, {{"BootOrder", order}}));
  CHECK(again.size() == 2 && again["BootOrder"].data == order.data && again["Boot0005"].data == entry.data);
  CHECK(built.size() == img.size());
  bool threw = false;
  try { varstore::parse(std::string(100, 'a')); } catch (const std::exception &) { threw = true; }
  CHECK(threw);
  std::ifstream real("/usr/share/OVMF/OVMF_VARS_4M.fd", std::ios::binary);
  if (real) {
    std::stringstream b;
    b << real.rdbuf();
    CHECK(varstore::parse(varstore::build(b.str(), {{"BootOrder", order}}))["BootOrder"].data == order.data);
  }
  printf("%s\n", failures ? "FAILED" : "PASSED");
  return failures ? 1 : 0;
}
