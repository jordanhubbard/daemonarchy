// daemonarchy-hwprobe [--pretty] [--section NAME] [--gpu-ids FILE] [--image FILE]...
// Prints the hardware inventory as JSON (schema daemonarchy/hwprobe@1). Reads only; writes nothing.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "hwprobe.h"

int main(int argc, char **argv) {
  bool pretty = false;
  std::string section, gpu_ids;
  std::vector<std::string> images;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    auto need = [&]() -> std::string {
      if (i + 1 >= argc) { fprintf(stderr, "daemonarchy-hwprobe: %s needs a value\n", a.c_str()); exit(2); }
      return argv[++i];
    };
    if (a == "--pretty") pretty = true;
    else if (a == "--section") section = need();
    else if (a == "--gpu-ids") gpu_ids = need();
    else if (a == "--image") images.push_back(need());
    else {
      fprintf(stderr, "usage: daemonarchy-hwprobe [--pretty] [--section cpu|board|firmware|tpm|apple|pci|network|gpu|disks|removable_media|nvme] [--gpu-ids FILE] [--image FILE]...\n");
      return a == "--help" || a == "-h" ? 0 : 2;
    }
  }
  hwprobe::Inputs in = hwprobe::collect_live();
  if (!gpu_ids.empty()) in.gpu_ids = hwprobe::read_file(gpu_ids);
  in.image_files = images;
  hwprobe::Json doc = hwprobe::build_inventory(in);
  if (!section.empty()) {
    for (auto &kv : doc.o)
      if (kv.first == section) { std::string t = kv.second.dump(pretty); fwrite(t.data(), 1, t.size(), stdout); if (!pretty) putchar('\n'); return 0; }
    fprintf(stderr, "daemonarchy-hwprobe: no section %s\n", section.c_str());
    return 2;
  }
  std::string t = doc.dump(pretty);
  fwrite(t.data(), 1, t.size(), stdout);
  if (!pretty) putchar('\n');
  return 0;
}
