// SPDX-License-Identifier: BSD-2-Clause
#include "gpu_report.hpp"
#include "pi_report.hpp"

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>

namespace gpureport {

const char* const USAGE =
    "Report which GPU the desktop really renders on, and whether that is accelerated.\n"
    "\n"
    "  daemonarchy-gpu-report [--json] [--from DIR]\n"
    "\n"
    "Collects, where present: pciconf -lv (display devices), kldstat (GPU drivers),\n"
    "eglinfo -B (every EGL platform and device), eglinfo -B -p wayland and glxinfo -B\n"
    "for the running session, and nvidia-smi. For each renderer it records vendor,\n"
    "renderer string, GL/GLES/EGL versions and a classification:\n"
    "\n"
    "  hardware   a real GPU driver\n"
    "  software   llvmpipe, softpipe, lavapipe, swrast: never counts as acceleration\n"
    "  virtual    a virtual GPU (virgl, VMware SVGA, Parallels): accelerated by the host\n"
    "\n"
    "The session renderer (the one the desktop actually uses) is matched to the PCI\n"
    "display device it runs on, which matters on hybrid laptops. Exit status: 0 the\n"
    "session renders on hardware or a virtual GPU, 2 it fell back to software, 3 nothing\n"
    "could be determined. --from DIR reads saved outputs (pciconf.txt, kldstat.txt,\n"
    "eglinfo-default.txt, eglinfo-wayland.txt, glxinfo.txt, nvidia-smi.csv) instead of\n"
    "running the commands; missing files are skipped. Read-only; it opens no window.\n"
    "\n"
    "On a Raspberry Pi, run without arguments, it instead logs each step towards GPU\n"
    "acceleration, to /var/log/daemonarchy-gpu.log and GPULOG.TXT on the EFI partition.\n"
    "On a Pi 5 it loads v3dprobe.ko and reads the VideoCore identification registers.\n";

void Fields::set(const std::string& key, const std::string& value) {
  for (auto& kv : items)
    if (kv.first == key) { kv.second = value; return; }
  items.emplace_back(key, value);
}
const std::string* Fields::get(const std::string& key) const {
  for (auto& kv : items)
    if (kv.first == key) return &kv.second;
  return nullptr;
}

namespace {

std::string lower(std::string s) {
  for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}
bool contains_any(const std::string& text, std::initializer_list<const char*> words) {
  std::string l = lower(text);
  for (auto w : words)
    if (l.find(w) != std::string::npos) return true;
  return false;
}
std::string strip(const std::string& s) {
  size_t a = 0, b = s.size();
  while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
  while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
  return s.substr(a, b - a);
}
std::vector<std::string> splitlines(const std::string& text) {
  std::vector<std::string> out;
  std::string cur;
  for (size_t i = 0; i < text.size(); ++i) {
    char c = text[i];
    if (c == '\n' || c == '\r') {
      if (c == '\r' && i + 1 < text.size() && text[i + 1] == '\n') ++i;
      out.push_back(cur);
      cur.clear();
    } else cur += c;
  }
  if (!cur.empty()) out.push_back(cur);
  return out;
}
bool starts_with(const std::string& s, const std::string& p) { return s.compare(0, p.size(), p) == 0; }

const char* vendor_name(const std::string& id) {
  static const std::map<std::string, const char*> m = {
      {"0x8086", "Intel"}, {"0x10de", "NVIDIA"}, {"0x1002", "AMD"}, {"0x1022", "AMD"}, {"0x15ad", "VMware"}, {"0x1af4", "Virtio"}};
  auto it = m.find(id);
  return it == m.end() ? nullptr : it->second;
}

// ---- JSON writer (json.dumps(indent=2, ensure_ascii=True) compatible) ----
std::string jstr(const std::string& s) {
  std::string out = "\"";
  char buf[16];
  size_t i = 0;
  while (i < s.size()) {
    unsigned char c = s[i];
    unsigned cp = 0xFFFD;
    size_t n = 1;
    if (c < 0x80) cp = c;
    else if (c >= 0xC2 && c <= 0xDF && i + 1 < s.size() && (s[i + 1] & 0xC0) == 0x80) { cp = ((c & 0x1F) << 6) | (s[i + 1] & 0x3F); n = 2; }
    else if (c >= 0xE0 && c <= 0xEF && i + 2 < s.size() && (s[i + 1] & 0xC0) == 0x80 && (s[i + 2] & 0xC0) == 0x80) {
      unsigned v = ((c & 0x0F) << 12) | ((s[i + 1] & 0x3F) << 6) | (s[i + 2] & 0x3F);
      if (v >= 0x800 && (v < 0xD800 || v > 0xDFFF)) { cp = v; n = 3; }
    } else if (c >= 0xF0 && c <= 0xF4 && i + 3 < s.size() && (s[i + 1] & 0xC0) == 0x80 && (s[i + 2] & 0xC0) == 0x80 && (s[i + 3] & 0xC0) == 0x80) {
      unsigned v = ((c & 0x07) << 18) | ((s[i + 1] & 0x3F) << 12) | ((s[i + 2] & 0x3F) << 6) | (s[i + 3] & 0x3F);
      if (v >= 0x10000 && v <= 0x10FFFF) { cp = v; n = 4; }
    }
    i += n;
    switch (cp) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      case '\b': out += "\\b"; break;
      case '\f': out += "\\f"; break;
      default:
        if (cp >= 0x20 && cp < 0x7F + 1 && cp < 0x80) out += static_cast<char>(cp);
        else if (cp >= 0x10000) {
          cp -= 0x10000;
          std::snprintf(buf, sizeof buf, "\\u%04x\\u%04x", 0xD800 + (cp >> 10), 0xDC00 + (cp & 0x3FF));
          out += buf;
        } else {
          std::snprintf(buf, sizeof buf, "\\u%04x", cp);
          out += buf;
        }
    }
  }
  return out + "\"";
}
std::string jopt(bool present, const std::string& s) { return present ? jstr(s) : "null"; }

std::string pad(const std::string& s, size_t width) {
  size_t cps = 0;
  for (unsigned char c : s) if ((c & 0xC0) != 0x80) ++cps;
  return cps >= width ? s : s + std::string(width - cps, ' ');
}

}  // namespace

std::string classify(const std::string& renderer, bool present) {
  if (!present || renderer.empty()) return "unknown";
  if (contains_any(renderer, {"llvmpipe", "softpipe", "lavapipe", "swrast", "software rasterizer", "software renderer"})) return "software";
  if (contains_any(renderer, {"virgl", "svga3d", "vmware", "virtio", "parallels", "virtualbox", "vboxvga"})) return "virtual";
  return "hardware";
}

bool vendor_of(const std::string& text, std::string* out) {
  std::string l = lower(text);
  static const std::pair<const char*, const char*> names[] = {
      {"NVIDIA", "NVIDIA"}, {"Intel", "Intel"}, {"AMD", "AMD"}, {"ATI", "AMD"}, {"Radeon", "AMD"}, {"Apple", "Apple"}, {"Mesa", "Mesa"}};
  for (auto& n : names)
    if (l.find(lower(n.first)) != std::string::npos) { *out = n.second; return true; }
  return false;
}

std::vector<Gpu> parse_pciconf(const std::string& text) {
  std::vector<Gpu> gpus;
  std::vector<std::string> blocks;
  std::string cur;
  for (const auto& line : splitlines(text)) {
    static const std::regex start(R"(^\S+@pci)");
    if (std::regex_search(line, start) && !cur.empty()) { blocks.push_back(cur); cur.clear(); }
    cur += line + "\n";
  }
  if (!cur.empty()) blocks.push_back(cur);
  static const std::regex head(R"(^(\S+@pci\S*):\s+class=(0x[0-9a-f]+).*?vendor=(0x[0-9a-f]+) device=(0x[0-9a-f]+))");
  static const std::regex dev(R"(device\s+= '([^']*)')");
  static const std::regex ven(R"(vendor\s+= '([^']*)')");
  for (const auto& block : blocks) {
    std::smatch m;
    if (!std::regex_search(block, m, head) || m.position(0) != 0 || !starts_with(m[2].str(), "0x03")) continue;
    Gpu g;
    g.device = m[1]; g.vendor_id = m[3]; g.device_id = m[4];
    std::smatch d, v;
    bool hasv = std::regex_search(block, v, ven);
    const char* known = vendor_name(g.vendor_id);
    g.vendor = known ? known : (hasv ? v[1].str() : g.vendor_id);
    g.name = std::regex_search(block, d, dev) ? d[1].str() : "";
    gpus.push_back(g);
  }
  return gpus;
}

std::vector<std::string> parse_kldstat(const std::string& text) {
  static const std::regex mod(R"(\b(i915kms|amdgpu|radeonkms|nvidia-drm|nvidia-modeset|nvidia|drm|virtio_gpu|vmwgfx)\.ko\b)");
  std::set<std::string> found;
  for (auto it = std::sregex_iterator(text.begin(), text.end(), mod); it != std::sregex_iterator(); ++it) found.insert((*it)[1].str());
  return {found.begin(), found.end()};
}

std::vector<Fields> parse_egl(const std::string& text) {
  static const std::regex header(R"(^(?:(Device #\d+)|([A-Za-z0-9 ]+?) platform):$)");
  std::vector<Fields> blocks;
  Fields* current = nullptr;
  for (const auto& raw : splitlines(text)) {
    std::string line = strip(raw);
    std::smatch m;
    if (std::regex_match(line, m, header) && !starts_with(line, "Platform Device")) {
      blocks.emplace_back();
      blocks.back().set("platform", m[1].matched ? m[1].str() : m[2].str());
      current = &blocks.back();
      continue;
    }
    size_t colon = line.find(':');
    if (!current || colon == std::string::npos) continue;
    std::string key = line.substr(0, colon), value = strip(line.substr(colon + 1));
    if (key == "EGL vendor string") current->set("egl_vendor", value);
    else if (key == "EGL API version") current->set("egl_version", value);
    else if (key == "OpenGL core profile renderer") current->set("renderer", value);
    else if (key == "OpenGL core profile vendor") current->set("gl_vendor", value);
    else if (key == "OpenGL core profile version") current->set("gl_version", value);
    else if (key == "OpenGL ES profile version") current->set("gles_version", value);
  }
  // blocks may have been reallocated while `current` was in use only before the loop ends; set fields now.
  for (auto& b : blocks) {
    b.set("class", classify(b.value("renderer"), b.has("renderer")));
    std::string v;
    std::string basis = b.has("gl_vendor") && !b.value("gl_vendor").empty() ? b.value("gl_vendor")
                        : b.has("renderer") && !b.value("renderer").empty() ? b.value("renderer")
                                                                            : b.value("egl_vendor");
    if (vendor_of(basis, &v)) b.set("vendor", v); else b.set("vendor", "\x01");  // "\x01" marks None
  }
  return blocks;
}

Fields parse_glx(const std::string& text) {
  static const std::pair<const char*, const char*> keys[] = {
      {"direct rendering", "direct"}, {"Accelerated", "accelerated"}, {"OpenGL renderer string", "renderer"},
      {"OpenGL vendor string", "gl_vendor"}, {"OpenGL core profile version string", "gl_version"}};
  Fields info;
  for (const auto& raw : splitlines(text)) {
    std::string line = strip(raw);
    for (auto& k : keys)
      if (starts_with(line, std::string(k.first) + ":")) info.set(k.second, strip(line.substr(line.find(':') + 1)));
  }
  if (info.has("renderer") && !info.value("renderer").empty()) {
    info.set("class", classify(info.value("renderer")));
    if (lower(info.value("accelerated")) == "no") info.set("class", "software");
    std::string basis = info.value("gl_vendor").empty() ? info.value("renderer") : info.value("gl_vendor");
    std::string v;
    info.set("vendor", vendor_of(basis, &v) ? v : "\x01");
  }
  return info;
}

std::vector<SmiRow> parse_nvidia_smi(const std::string& text) {
  std::vector<SmiRow> rows;
  auto lines = splitlines(text);
  for (size_t i = 1; i < lines.size(); ++i) {
    std::vector<std::string> cells;
    std::stringstream ss(lines[i]);
    std::string cell;
    std::string rest = lines[i];
    size_t pos = 0;
    while (true) {
      size_t c = rest.find(',', pos);
      cells.push_back(strip(rest.substr(pos, c == std::string::npos ? std::string::npos : c - pos)));
      if (c == std::string::npos) break;
      pos = c + 1;
    }
    if (cells.size() >= 4 && !cells[0].empty() && std::all_of(cells[0].begin(), cells[0].end(), [](unsigned char c) { return std::isdigit(c); }))
      rows.push_back({std::strtol(cells[0].c_str(), nullptr, 10), cells[1], cells[2], cells[3]});
  }
  return rows;
}

Report build_report(const Inputs& inputs) {
  auto get = [&](const char* k) { auto it = inputs.find(k); return it == inputs.end() ? std::string() : it->second; };
  Report r;
  r.gpus = parse_pciconf(get("pciconf"));
  auto egl = parse_egl(get("eglinfo-default"));
  std::vector<Fields> wayland;
  for (auto& b : parse_egl(get("eglinfo-wayland")))
    if (b.value("platform") == "Wayland") wayland.push_back(b);
  Fields glx = parse_glx(get("glxinfo"));
  r.nvidia_smi = parse_nvidia_smi(get("nvidia-smi"));

  // The session's own Wayland/X11 view first, then the first GBM device.
  std::string via, renderer, klass, gl_version;
  bool have = false, has_vendor = false, has_api = false;
  std::string vendor;
  auto take = [&](const Fields& b, const std::string& v) {
    have = true; via = v; renderer = b.value("renderer"); klass = b.value("class");
    has_vendor = b.has("vendor") && b.value("vendor") != "\x01"; vendor = has_vendor ? b.value("vendor") : "";
    has_api = b.has("gl_version"); gl_version = b.value("gl_version");
  };
  for (auto& b : wayland)
    if (b.has("renderer") && !b.value("renderer").empty()) { take(b, "wayland"); break; }
  if (!have && glx.has("renderer") && !glx.value("renderer").empty()) take(glx, "x11");
  if (!have)
    for (auto& b : egl)
      if (b.value("platform") == "GBM" && b.has("renderer") && !b.value("renderer").empty()) { take(b, "gbm (no session; first GBM device)"); break; }

  r.hybrid = r.gpus.size() > 1;
  r.drivers = parse_kldstat(get("kldstat"));
  for (auto& b : egl) {
    if (starts_with(b.value("platform"), "Device #") && b.has("renderer") && !b.value("renderer").empty()) {
      Fields f;
      for (auto& kv : b.items)
        if (kv.first == "platform" || kv.first == "renderer" || kv.first == "vendor" || kv.first == "class" || kv.first == "gl_version" ||
            kv.first == "gles_version" || kv.first == "egl_version")
          f.set(kv.first, kv.second);
      r.egl_devices.push_back(f);
    }
  }
  if (have) {
    r.has_session = true;
    Session& s = r.session;
    s.via = via; s.renderer = renderer; s.has_vendor = has_vendor; s.vendor = vendor; s.has_api = has_api; s.api_version = gl_version;
    s.classification = klass;
    const Gpu* sel = nullptr;
    for (auto& g : r.gpus)
      if (has_vendor && g.vendor == vendor) { sel = &g; break; }
    if (sel) { s.has_gpu = true; s.gpu = sel->name; s.pci = sel->device; }
    r.verdict = klass == "software" ? "software-fallback" : (klass == "hardware" || klass == "virtual") ? "accelerated" : "unknown";
  }
  for (auto& d : r.egl_devices)
    if (d.value("class") == "software") r.software_devices_present = true;
  return r;
}

std::string render(const Report& r) {
  std::string out = "GPU report";
  for (auto& g : r.gpus) out += "\n  PCI " + pad(g.device, 10) + " " + pad(g.vendor, 7) + " " + g.name;
  if (!r.drivers.empty()) {
    out += "\n  Kernel modules: ";
    for (size_t i = 0; i < r.drivers.size(); ++i) out += (i ? ", " : "") + r.drivers[i];
  }
  for (auto& row : r.nvidia_smi) out += "\n  nvidia-smi: " + row.name + " driver " + row.driver + " bus " + row.bus;
  for (auto& d : r.egl_devices) out += "\n  EGL " + pad(d.value("platform"), 10) + " " + pad(d.value("class"), 8) + " " + d.value("renderer");
  if (r.has_session) {
    const Session& s = r.session;
    std::string on = s.has_gpu && !s.gpu.empty() ? " on " + s.gpu + " (" + s.pci + ")" : "";
    out += "\n  Session renders with: " + s.renderer + "  [" + s.classification + ", via " + s.via + "]" + on;
    if (s.has_api && !s.api_version.empty()) out += "\n  API: " + s.api_version;
  } else out += "\n  Session renderer: not determined (no Wayland/X11 session or no eglinfo/glxinfo)";
  if (r.hybrid) out += "\n  Hybrid graphics: more than one GPU is present; only the one named above is used by the desktop.";
  out += "\n  Verdict: " + r.verdict + (r.verdict == "software-fallback" ? "  (software rendering never counts as acceleration)" : "");
  return out;
}

std::string to_json(const Report& r) {
  std::string o = "{\n  \"gpus\": ";
  if (r.gpus.empty()) o += "[]";
  else {
    o += "[\n";
    for (size_t i = 0; i < r.gpus.size(); ++i) {
      auto& g = r.gpus[i];
      o += "    {\n      \"device\": " + jstr(g.device) + ",\n      \"vendor_id\": " + jstr(g.vendor_id) + ",\n      \"device_id\": " + jstr(g.device_id) +
           ",\n      \"vendor\": " + jstr(g.vendor) + ",\n      \"name\": " + jstr(g.name) + "\n    }" + (i + 1 < r.gpus.size() ? ",\n" : "\n");
    }
    o += "  ]";
  }
  o += ",\n  \"drivers\": ";
  if (r.drivers.empty()) o += "[]";
  else {
    o += "[\n";
    for (size_t i = 0; i < r.drivers.size(); ++i) o += "    " + jstr(r.drivers[i]) + (i + 1 < r.drivers.size() ? ",\n" : "\n");
    o += "  ]";
  }
  o += std::string(",\n  \"hybrid\": ") + (r.hybrid ? "true" : "false") + ",\n  \"egl_devices\": ";
  if (r.egl_devices.empty()) o += "[]";
  else {
    o += "[\n";
    for (size_t i = 0; i < r.egl_devices.size(); ++i) {
      o += "    {\n";
      auto& items = r.egl_devices[i].items;
      for (size_t k = 0; k < items.size(); ++k) {
        bool none = items[k].second == "\x01";
        o += "      " + jstr(items[k].first) + ": " + (none ? "null" : jstr(items[k].second)) + (k + 1 < items.size() ? ",\n" : "\n");
      }
      o += std::string("    }") + (i + 1 < r.egl_devices.size() ? ",\n" : "\n");
    }
    o += "  ]";
  }
  o += ",\n  \"nvidia_smi\": ";
  if (r.nvidia_smi.empty()) o += "[]";
  else {
    o += "[\n";
    for (size_t i = 0; i < r.nvidia_smi.size(); ++i) {
      auto& n = r.nvidia_smi[i];
      o += "    {\n      \"index\": " + std::to_string(n.index) + ",\n      \"name\": " + jstr(n.name) + ",\n      \"driver\": " + jstr(n.driver) +
           ",\n      \"bus\": " + jstr(n.bus) + "\n    }" + (i + 1 < r.nvidia_smi.size() ? ",\n" : "\n");
    }
    o += "  ]";
  }
  o += ",\n  \"session\": ";
  if (!r.has_session) o += "null";
  else {
    const Session& s = r.session;
    o += "{\n    \"via\": " + jstr(s.via) + ",\n    \"renderer\": " + jstr(s.renderer) + ",\n    \"vendor\": " + jopt(s.has_vendor, s.vendor) +
         ",\n    \"api_version\": " + jopt(s.has_api, s.api_version) + ",\n    \"classification\": " + jstr(s.classification) +
         ",\n    \"gpu\": " + jopt(s.has_gpu, s.gpu) + ",\n    \"pci\": " + jopt(s.has_gpu, s.pci) + "\n  }";
  }
  o += ",\n  \"verdict\": " + jstr(r.verdict) + ",\n  \"software_devices_present\": " + (r.software_devices_present ? "true" : "false") + "\n}";
  return o;
}

// Run argv, capture stdout (and stderr for eglinfo/glxinfo, appended after stdout); "" on any failure or after 30 seconds.
std::string run_command(const std::vector<std::string>& argv, int timeout_s) {
  int po[2], pe[2];
  if (pipe(po) != 0) return "";
  if (pipe(pe) != 0) { close(po[0]); close(po[1]); return ""; }
  pid_t pid = fork();
  if (pid < 0) { close(po[0]); close(po[1]); close(pe[0]); close(pe[1]); return ""; }
  if (pid == 0) {
    int dn = open("/dev/null", O_RDONLY);
    if (dn >= 0) { dup2(dn, 0); close(dn); }
    dup2(po[1], 1); dup2(pe[1], 2);
    close(po[0]); close(po[1]); close(pe[0]); close(pe[1]);
    std::vector<char*> args;
    for (auto& a : argv) args.push_back(const_cast<char*>(a.c_str()));
    args.push_back(nullptr);
    execvp(args[0], args.data());
    _exit(127);
  }
  close(po[1]); close(pe[1]);
  std::string out, err;
  struct pollfd fds[2] = {{po[0], POLLIN, 0}, {pe[0], POLLIN, 0}};
  auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(timeout_s);
  bool timed_out = false;
  while (fds[0].fd >= 0 || fds[1].fd >= 0) {
    auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()).count();
    if (left <= 0) { timed_out = true; break; }
    int n = poll(fds, 2, static_cast<int>(left));
    if (n < 0) { if (errno == EINTR) continue; break; }
    for (int i = 0; i < 2; ++i) {
      if (fds[i].fd < 0 || !(fds[i].revents & (POLLIN | POLLHUP | POLLERR))) continue;
      char buf[8192];
      ssize_t got = read(fds[i].fd, buf, sizeof buf);
      if (got > 0) (i == 0 ? out : err).append(buf, static_cast<size_t>(got));
      else { close(fds[i].fd); fds[i].fd = -1; }
    }
  }
  for (auto& f : fds) if (f.fd >= 0) close(f.fd);
  if (timed_out) kill(pid, SIGKILL);
  int status = 0;
  waitpid(pid, &status, 0);
  if (timed_out) return "";
  return argv[0] == "eglinfo" || argv[0] == "glxinfo" ? out + err : out;
}
namespace {
std::string env(const char* name) { const char* v = std::getenv(name); return v ? v : ""; }
}  // namespace

Inputs collect_live() {
  Inputs in;
  in["pciconf"] = run_command({"pciconf", "-lv"});
  in["kldstat"] = run_command({"kldstat"});
  in["eglinfo-default"] = run_command({"eglinfo", "-B"});
  in["nvidia-smi"] = run_command({"nvidia-smi", "--query-gpu=index,name,driver_version,pci.bus_id", "--format=csv"});
  if (!env("WAYLAND_DISPLAY").empty() && !env("XDG_RUNTIME_DIR").empty()) in["eglinfo-wayland"] = run_command({"eglinfo", "-B", "-p", "wayland"});
  if (!env("DISPLAY").empty()) in["glxinfo"] = run_command({"glxinfo", "-B"});
  return in;
}

Inputs collect_saved(const std::string& dir) {
  Inputs in;
  for (const char* key : {"pciconf", "kldstat", "eglinfo-default", "eglinfo-wayland", "glxinfo", "nvidia-smi"})
    for (const char* ext : {".txt", ".csv"}) {
      std::ifstream f(dir + "/" + key + ext, std::ios::binary);
      if (!f) continue;
      std::stringstream ss;
      ss << f.rdbuf();
      in[key] = ss.str();
    }
  return in;
}

int exit_status(const Report& r) { return r.verdict == "accelerated" ? 0 : r.verdict == "software-fallback" ? 2 : 3; }

int run_main(int argc, char** argv, std::string* out, std::string* err) {
  bool json = false, have_source = false;
  std::string source;
  std::vector<std::string> args(argv + 1, argv + argc);
  for (size_t i = 0; i < args.size(); ++i)
    if (args[i] == "--json") json = true;
  auto it = std::find(args.begin(), args.end(), "--from");
  if (it != args.end()) {
    if (it + 1 == args.end()) { *err = USAGE; return 3; }
    source = *(it + 1);
    have_source = true;
  }
  for (auto& a : args)
    if (a != "--json" && a != "--from" && !(have_source && a == source)) { *err = USAGE; return 3; }
  // On a Raspberry Pi the plain command collects the board's own log (docs/aarch64.md, "VideoCore on the Pi 5").
  if (args.empty() && run_command({"kenv", "-q", "smbios.system.product"}).find("Raspberry Pi") != std::string::npos) return run_pi();
  Report r = build_report(have_source ? collect_saved(source) : collect_live());
  *out = (json ? to_json(r) : render(r)) + "\n";
  return exit_status(r);
}

}  // namespace gpureport
