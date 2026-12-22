// SPDX-License-Identifier: BSD-2-Clause
// Port of tests/gpu-report.py: the MSI Raider's real eglinfo/glxinfo/nvidia-smi output (hybrid Intel + NVIDIA).
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

#include "gpu_report.hpp"

using namespace gpureport;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { ++failures; std::cerr << "FAIL " << __LINE__ << ": " #c "\n"; } } while (0)
#define CHECK_EQ(a, b) do { auto x_ = (a); auto y_ = (b); if (!(x_ == y_)) { ++failures; std::cerr << "FAIL " << __LINE__ << ": " #a " == " #b "  got [" << x_ << "] want [" << y_ << "]\n"; } } while (0)

static const std::string FIX = "tests/fixtures/gpu-report/";
static std::string slurp(const std::string& p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }
static void spit(const std::string& p, const std::string& t) { std::ofstream f(p, std::ios::binary); f << t; }
static std::string replace_all(std::string s, const std::string& a, const std::string& b) {
  for (size_t p = 0; (p = s.find(a, p)) != std::string::npos; p += b.size()) s.replace(p, a.size(), b);
  return s;
}
static std::string tmpdir() {
  std::string t = std::string(std::getenv("TEST_TMPDIR") ? std::getenv("TEST_TMPDIR") : "/tmp") + "/gpuXXXXXX";
  std::vector<char> b(t.begin(), t.end()); b.push_back(0);
  return mkdtemp(b.data());
}
// A --from directory of the MSI captures; `wayland` replaces that capture, `drop_wayland` removes it.
static std::string staged(bool drop_wayland = false, const std::string* wayland = nullptr) {
  std::string d = tmpdir();
  const char* names[][2] = {{"msi-pciconf.txt", "pciconf.txt"}, {"msi-eglinfo-default.txt", "eglinfo-default.txt"},
                            {"msi-eglinfo-wayland.txt", "eglinfo-wayland.txt"}, {"msi-glxinfo.txt", "glxinfo.txt"},
                            {"msi-nvidia-smi.csv", "nvidia-smi.csv"}};
  for (auto& n : names) {
    std::string out = n[1];
    if (drop_wayland && out == "eglinfo-wayland.txt") continue;
    spit(d + "/" + out, (wayland && out == "eglinfo-wayland.txt") ? *wayland : slurp(FIX + n[0]));
  }
  spit(d + "/kldstat.txt", " 34    1 0xffffffff83800000   251420 i915kms.ko\n 35    3 0xffffffff83a52000    a6430 drm.ko\n"
                           " 42    2 0xffffffff83c00000  5b7b838 nvidia.ko\n 41    1 0xffffffff83b06000    15a30 nvidia-drm.ko\n");
  return d;
}
static std::string llvmpipe_wayland() {
  return replace_all(slurp(FIX + "msi-eglinfo-wayland.txt"), "Mesa Intel(R) Graphics (ARL)", "llvmpipe (LLVM 19.1.7, 256 bits)");
}
static int run_tool(const std::vector<std::string>& args, std::string* out) {
  std::string tmp = tmpdir() + "/out";
  pid_t pid = fork();
  if (pid == 0) {
    freopen(tmp.c_str(), "w", stdout);
    freopen("/dev/null", "w", stderr);
    std::vector<char*> a;
    std::string bin = "system/gpu-report/daemonarchy-gpu-report";
    a.push_back(const_cast<char*>(bin.c_str()));
    for (auto& s : args) a.push_back(const_cast<char*>(s.c_str()));
    a.push_back(nullptr);
    execv(bin.c_str(), a.data());
    _exit(127);
  }
  int st = 0; waitpid(pid, &st, 0);
  *out = slurp(tmp);
  return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

int main() {
  for (auto& c : std::vector<std::pair<const char*, const char*>>{
           {"llvmpipe (LLVM 19.1.7, 256 bits)", "software"}, {"softpipe", "software"}, {"zink Vulkan 1.3 (llvmpipe)", "software"},
           {"virgl (NVIDIA GeForce RTX 5080)", "virtual"}, {"SVGA3D; build: RELEASE", "virtual"}, {"Mesa Intel(R) Graphics (ARL)", "hardware"},
           {"NVIDIA GeForce RTX 5080 Laptop GPU/PCIe/SSE2", "hardware"}, {"AMD Radeon Pro 5500M", "hardware"}})
    CHECK_EQ(classify(c.first), std::string(c.second));
  CHECK_EQ(classify("", false), std::string("unknown"));

  { Report r = build_report(collect_saved(staged()));  // both PCI GPUs and the modules
    CHECK(r.hybrid);
    CHECK_EQ(r.gpus.size(), size_t(2));
    CHECK_EQ(r.gpus[0].vendor, std::string("Intel")); CHECK_EQ(r.gpus[0].device_id, std::string("0x7d67"));
    CHECK_EQ(r.gpus[1].vendor, std::string("NVIDIA")); CHECK_EQ(r.gpus[1].device_id, std::string("0x2c19"));
    CHECK((r.drivers == std::vector<std::string>{"drm", "i915kms", "nvidia", "nvidia-drm"}));
    CHECK_EQ(r.nvidia_smi.at(0).driver, std::string("595.104.02"));
    // software device present but not the session
    std::map<std::string, std::pair<std::string, std::string>> classes;
    for (auto& d : r.egl_devices) classes[d.value("platform")] = {d.value("vendor"), d.value("class")};
    CHECK((classes["Device #0"] == std::make_pair(std::string("NVIDIA"), std::string("hardware"))));
    CHECK((classes["Device #1"] == std::make_pair(std::string("Intel"), std::string("hardware"))));
    CHECK_EQ(classes["Device #3"].second, std::string("software"));
    CHECK(r.software_devices_present);
    CHECK_EQ(r.verdict, std::string("accelerated"));
    // the session is matched to the GPU it runs on
    CHECK_EQ(r.session.via, std::string("wayland"));
    CHECK(r.session.renderer.find("Intel(R) Graphics (ARL)") != std::string::npos);
    CHECK_EQ(r.session.vendor, std::string("Intel")); CHECK_EQ(r.session.classification, std::string("hardware"));
    CHECK_EQ(r.session.pci, std::string("vgapci0@pci0:0:2:0"));
    CHECK(r.session.api_version.rfind("4.6", 0) == 0);
  }
  { Report r = build_report(collect_saved(staged(true)));  // x11 when no wayland view
    CHECK_EQ(r.session.via, std::string("x11")); CHECK_EQ(r.verdict, std::string("accelerated")); }
  { std::string w = replace_all(llvmpipe_wayland(), "OpenGL core profile vendor: Intel", "OpenGL core profile vendor: Mesa");
    Report r = build_report(collect_saved(staged(false, &w)));
    CHECK_EQ(r.session.classification, std::string("software")); CHECK_EQ(r.verdict, std::string("software-fallback"));
    CHECK(render(r).find("never counts as acceleration") != std::string::npos); }
  { Report r = build_report({});
    CHECK_EQ(r.verdict, std::string("unknown")); CHECK(!r.has_session); CHECK(r.gpus.empty()); }

  { std::string d = staged(), out;
    CHECK_EQ(run_tool({"--from", d}, &out), 0);
    CHECK(out.find("Session renders with: Mesa Intel(R) Graphics (ARL)  [hardware, via wayland] on Arrow Lake-S") != std::string::npos);
    CHECK(out.find("Hybrid graphics") != std::string::npos);
    CHECK_EQ(run_tool({"--json", "--from", d}, &out), 0);
    CHECK(out.find("\"verdict\": \"accelerated\"") != std::string::npos);
    CHECK(out.rfind("{\n  \"gpus\": [\n    {\n      \"device\": ", 0) == 0);
    CHECK_EQ(run_tool({"--from", tmpdir()}, &out), 3);
    CHECK_EQ(run_tool({"--bogus"}, &out), 3); }
  { std::string w = llvmpipe_wayland(), out;
    CHECK_EQ(run_tool({"--from", staged(false, &w)}, &out), 2); }
  std::cout << (failures ? "FAILED\n" : "gpu_report_test: all passed\n");
  return failures ? 1 : 0;
}
