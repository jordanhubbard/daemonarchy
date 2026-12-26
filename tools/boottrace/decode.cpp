// SPDX-License-Identifier: BSD-2-Clause
#include "decode.hpp"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <sys/stat.h>

namespace bt {
namespace {

uint16_t u16(const std::string& d, size_t o) { return uint16_t((uint8_t)d[o] | (uint8_t)d[o + 1] << 8); }
uint32_t u32(const std::string& d, size_t o) {
  return (uint32_t)(uint8_t)d[o] | (uint32_t)(uint8_t)d[o + 1] << 8 | (uint32_t)(uint8_t)d[o + 2] << 16 |
         (uint32_t)(uint8_t)d[o + 3] << 24;
}

std::string cstr(const std::string& d, size_t o, size_t n) {
  std::string s = d.substr(o, n);
  auto z = s.find('\0');
  if (z != std::string::npos) s.resize(z);
  return utf8_replace(s);
}

std::string fmt(const char* f, ...) __attribute__((format(printf, 1, 2)));
std::string fmt(const char* f, ...) {
  char buf[1024];
  va_list ap;
  va_start(ap, f);
  vsnprintf(buf, sizeof buf, f, ap);
  va_end(ap);
  return buf;
}

const char* kind_name(unsigned k) {
  static const char* names[] = {"?", "sysinit", "probe", "attach", "hook", "event", "panic", "complete"};
  return k >= 1 && k <= 7 ? names[k] : "?";
}

const char* status_text(uint32_t s) {
  switch (s) {
    case 1: return "INCOMPLETE: the kernel never reached init (hang or reset)";
    case 2: return "complete: the kernel reached init";
    case 3: return "PANIC: the kernel panicked";
  }
  return "unknown";
}

const std::pair<uint32_t, const char*> FLAGS[] = {
    {0x1, "loader-seen"}, {0x2, "budget-exhausted"}, {0x4, "write-error"}, {0x8, "fine-window"},
    {0x10, "test-armed"}, {0x20, "saved-to-usb"},   {0x40, "thinned"},     {0x80, "strided"},
    {0x100, "runtime-reclaim"}};
const std::pair<uint32_t, const char*> LOADER_FLAGS[] = {{0x1, "running"},        {0x2, "NOT-PERSISTING"},
                                                          {0x4, "repeat-stop"},    {0x8, "block-map"},
                                                          {0x10, "block-map-rejected"}, {0x20, "test-drop"}};
const char* LOADER_STEPS[] = {"none",           "found stick",      "read STATE.TXT", "filed trace",
                              "chose experiment", "wrote STATE.TXT", "verified STATE.TXT", "booting",
                              "stopped"};

const unsigned char AUTH_VAR_GUID[16] = {0x78, 0x2c, 0xf3, 0xaa, 0x7b, 0x94, 0x9a, 0x43,
                                          0xa1, 0x80, 0x2e, 0x14, 0x4e, 0xc3, 0x77, 0x92};
const unsigned char VAR_GUID[16] = {0x16, 0x36, 0xcf, 0xdd, 0x75, 0x32, 0x64, 0x41,
                                     0x98, 0xb6, 0xfe, 0x85, 0x70, 0x7f, 0xfe, 0x7d};
const unsigned char TRACE_GUID[16] = {0x38, 0xdf, 0x62, 0x92, 0x48, 0xe4, 0x99, 0x4c,
                                       0xbd, 0xd0, 0xe7, 0x0e, 0xad, 0xa0, 0xfa, 0xa1};

Step make_step(const std::string& d, size_t o, bool is_step) {
  Step s;
  if (is_step) {
    s.seq = u32(d, o);
    s.index = u32(d, o + 4);
    s.subsystem = u32(d, o + 8);
    s.order = u32(d, o + 12);
    s.ms = u32(d, o + 16);
    s.kind = kind_name(u16(d, o + 20));
    s.cpu = u16(d, o + 22);
    s.text = cstr(d, o + 24, 40);
  } else {
    s.index = u32(d, o);
    s.ms = u32(d, o + 4);
    s.kind = kind_name(u16(d, o + 8));
    s.cpu = u16(d, o + 10);
    s.subsystem = u32(d, o + 12);
    s.order = u32(d, o + 16);
    s.text = cstr(d, o + 20, 76);
  }
  return s;
}

std::string step_line(const Step& s) { return fmt("b%u ", s.seq) + crumb_line(s); }

// ---- JSON as json.dump(obj, indent=1) writes it, with ensure_ascii.
struct Json {
  std::string s;
  int depth = 0;
  std::vector<bool> first;
  void nl() { s += "\n" + std::string(depth, ' '); }
  void sep() {
    if (!first.empty()) {
      if (!first.back()) s += ",";
      first.back() = false;
      nl();
    }
  }
  void open(char c) {
    s += c;
    depth++;
    first.push_back(true);
  }
  void close(char c) {
    bool empty = first.back();
    first.pop_back();
    depth--;
    if (!empty) nl();
    s += c;
  }
  void str(const std::string& v) {
    s += '"';
    size_t i = 0;
    while (i < v.size()) {
      unsigned char c = v[i];
      uint32_t cp;
      int n = 1;
      if (c < 0x80) cp = c;
      else if (c < 0xE0) { cp = c & 0x1F; n = 2; }
      else if (c < 0xF0) { cp = c & 0x0F; n = 3; }
      else { cp = c & 0x07; n = 4; }
      for (int k = 1; k < n && i + k < v.size(); k++) cp = cp << 6 | ((unsigned char)v[i + k] & 0x3F);
      i += n;
      switch (cp) {
        case '"': s += "\\\""; continue;
        case '\\': s += "\\\\"; continue;
        case '\n': s += "\\n"; continue;
        case '\r': s += "\\r"; continue;
        case '\t': s += "\\t"; continue;
        case '\b': s += "\\b"; continue;
        case '\f': s += "\\f"; continue;
      }
      if (cp >= 0x20 && cp < 0x7F) s += (char)cp;
      else if (cp < 0x10000) s += fmt("\\u%04x", cp);
      else {
        cp -= 0x10000;
        s += fmt("\\u%04x\\u%04x", 0xD800 | (cp >> 10), 0xDC00 | (cp & 0x3FF));
      }
    }
    s += '"';
  }
  void key(const char* k) {
    sep();
    str(k);
    s += ": ";
  }
  void num(uint64_t v) { s += std::to_string(v); }
  void kv(const char* k, uint64_t v) { key(k); num(v); }
  void kv(const char* k, const std::string& v) { key(k); str(v); }
  void step(const Step& st, bool with_seq) {
    open('{');
    if (with_seq) kv("seq", st.seq);
    kv("index", st.index);
    kv("ms", st.ms);
    kv("kind", st.kind);
    kv("cpu", st.cpu);
    kv("subsystem", st.subsystem);
    kv("order", st.order);
    kv("text", st.text);
    close('}');
  }
};

}  // namespace

std::string utf8_replace(const std::string& v) {  // the WHATWG decoder, which is what Python does
  std::string out;
  size_t i = 0;
  auto bad = [&] { out += "\xEF\xBF\xBD"; };
  while (i < v.size()) {
    unsigned char c = v[i];
    if (c < 0x80) { out += (char)c; i++; continue; }
    int need;
    unsigned char lo = 0x80, hi = 0xBF;
    if (c >= 0xC2 && c <= 0xDF) need = 1;
    else if (c >= 0xE0 && c <= 0xEF) { need = 2; if (c == 0xE0) lo = 0xA0; if (c == 0xED) hi = 0x9F; }
    else if (c >= 0xF0 && c <= 0xF4) { need = 3; if (c == 0xF0) lo = 0x90; if (c == 0xF4) hi = 0x8F; }
    else { bad(); i++; continue; }
    size_t j = i + 1;
    int got = 0;
    while (got < need) {
      if (j >= v.size() || (unsigned char)v[j] < lo || (unsigned char)v[j] > hi) break;
      lo = 0x80; hi = 0xBF;
      j++; got++;
    }
    if (got == need) out.append(v, i, j - i);
    else bad();
    i = j;
  }
  return out;
}

Record decode(const std::string& d) {
  if (d.size() < HEADER_SIZE) throw std::invalid_argument("record shorter than its header");
  uint16_t version = u16(d, 8), header_size = u16(d, 10), crumb_size = u16(d, 12), crumb_count = u16(d, 14);
  if (d.compare(0, 8, "DBTRACE1") != 0 || version != 1) throw std::invalid_argument("not a version 1 boot trace record");
  Record r;
  r.record_size = u32(d, 16);
  r.seq = u32(d, 20);
  r.status = u32(d, 24);
  r.flags = u32(d, 28);
  r.steps = u32(d, 32);
  r.resume_from = u32(d, 36);
  uint32_t msg_len = u32(d, 40);
  r.uptime_ms = u32(d, 44);
  r.nv_left_kb = u32(d, 48);
  r.budget_writes = u32(d, 52);
  r.nv_used_kb = u32(d, 56);
  r.step_writes = u32(d, 60);
  r.kernel = cstr(d, 64, 64);
  uint64_t need = (uint64_t)header_size + (uint64_t)crumb_count * crumb_size + msg_len;
  if (header_size < HEADER_SIZE || crumb_size < CRUMB_SIZE || need > d.size())
    throw std::invalid_argument("record sizes are inconsistent");
  r.status_text = status_text(r.status);
  for (auto& f : FLAGS)
    if (r.flags & f.first) r.flag_names.push_back(f.second);
  for (unsigned i = 0; i < crumb_count; i++) r.crumbs.push_back(make_step(d, header_size + (size_t)i * crumb_size, false));
  size_t off = header_size + (size_t)crumb_count * crumb_size;
  r.messages = utf8_replace(d.substr(off, msg_len));
  return r;
}

std::optional<Step> decode_step(const Blob& d) {
  if (!d || d->size() < STEP_SIZE) return std::nullopt;
  return make_step(*d, 0, true);
}

std::vector<Step> decode_ring(const std::vector<Blob>& blobs) {
  std::vector<Step> out;
  for (auto& b : blobs) {
    auto s = decode_step(b);
    if (s && s->seq) out.push_back(*s);
  }
  std::stable_sort(out.begin(), out.end(), [](const Step& a, const Step& b) { return a.seq < b.seq; });
  return out;
}

std::optional<Loader> decode_loader(const Blob& d) {
  if (!d || d->size() < LOADER_SIZE || d->compare(0, 8, "DBTLDR01") != 0) return std::nullopt;
  uint32_t f[14];
  for (int i = 0; i < 14; i++) f[i] = u32(*d, 8 + 4 * i);
  return Loader{f[0], f[1], f[2], f[3], f[4], f[5], f[6], f[7], f[8], f[9], f[10], f[11], f[12], f[13],
                cstr(*d, 64, 64)};
}

std::string loader_report(const Loader& l) {
  const char* step = l.step < 9 ? LOADER_STEPS[l.step] : "?";
  const char* methods[] = {"-", "raw blocks (SLOTS.MAP)", "firmware FAT driver"};
  const char* verify[] = {"-", "ok", "MISMATCH", "read error", "skipped (test drop)"};
  std::string flags;
  for (auto& f : LOADER_FLAGS)
    if (l.flags & f.first) flags += (flags.empty() ? "" : ",") + std::string(f.second);
  if (flags.empty()) flags = "none";
  std::string out = fmt("Loader self-report (EFI variable %s): cycle %u (epoch %u) reached '%s'; stick via %s; flags %s",
                        LOADER_VARNAME, l.cycle, l.epoch, step, l.method < 3 ? methods[l.method] : "?", flags.c_str());
  out += "\n";
  if (l.step >= 5)
    out += fmt("  wrote next=%u traces=%u pending=%04u, status %u, read-back %s\n", l.next, l.traces, l.pending,
               l.write_status, l.verify < 5 ? verify[l.verify] : "?");
  out += fmt("  had read next=%u traces=%u pending=%04u; repeat %u; ", l.stick_next, l.stick_traces, l.stick_pending,
             l.repeat) + l.text + "\n";
  return out;
}

std::string crumb_line(const Step& c) {
  std::string line = fmt("#%u %u.%03us cpu%u %s: ", c.index, c.ms / 1000, c.ms % 1000, c.cpu, c.kind.c_str()) + c.text;
  if (c.kind == "sysinit") line += fmt(" [sub 0x%x order 0x%x]", c.subsystem, c.order);
  return line;
}

std::string report(const Record& rec, const std::vector<Step>& ring) {
  std::vector<std::string> out;
  out.push_back(fmt("Daemonarchy boot trace (EFI variable %s, write #%u)", VARNAME, rec.seq));
  out.push_back("Status: " + rec.status_text);
  uint32_t newest = rec.crumbs.empty() ? 0 : rec.crumbs.back().index;
  if (!ring.empty() && ring.back().index > newest && rec.status == 1) {
    out.push_back("Last step: " + crumb_line(ring.back()));
    out.push_back(fmt("      (breadcrumb #%u; the full record below is from step #%u)", ring.back().seq, rec.steps));
  } else if (!rec.crumbs.empty()) {
    out.push_back("Last step: " + crumb_line(rec.crumbs.back()));
  }
  out.push_back("Kernel: " + rec.kernel);
  std::string flags;
  for (auto& n : rec.flag_names) flags += (flags.empty() ? "" : ",") + n;
  if (flags.empty()) flags = "none";
  out.push_back(fmt("Steps seen: %u, last full write at %.3fs, NVRAM free at start %u KiB, %u KiB written, %u "
                    "breadcrumbs (budget ~%u), flags %s",
                    rec.steps, rec.uptime_ms / 1000.0, rec.nv_left_kb, rec.nv_used_kb, rec.step_writes,
                    rec.budget_writes, flags.c_str()));
  if (rec.resume_from == 0xFFFFFFFFu)
    out.push_back("Persisted: coarse before debug.boottrace.from_sub, every step after it");
  else
    out.push_back(fmt("Persisted: every step from #%u", rec.resume_from));
  if (rec.flags & 0x80) {
    unsigned sh = (rec.flags >> 16) & 0xFF;
    out.push_back("NOTE: the NVRAM budget ran low; near the end only every " +
                  (sh < 64 ? std::to_string(1ULL << sh) : std::string("0")) + "th step was persisted.");
  }
  out.push_back("Recent steps (oldest first):");
  for (auto& c : rec.crumbs) out.push_back("  " + crumb_line(c));
  if (!ring.empty()) {
    out.push_back(fmt("NVRAM breadcrumb ring, %zu newest (oldest first):", ring.size()));
    for (auto& s : ring) out.push_back("  " + step_line(s));
  }
  out.push_back("Last kernel messages:");
  std::string m = rec.messages;
  while (!m.empty() && m.back() == '\n') m.pop_back();
  size_t at = 0;
  for (;;) {
    size_t nl = m.find('\n', at);
    out.push_back("  " + m.substr(at, nl == std::string::npos ? nl : nl - at));
    if (nl == std::string::npos) break;
    at = nl + 1;
  }
  std::string text;
  for (auto& l : out) text += l + "\n";
  return text;
}

std::pair<int, Blob> scan_vars(const std::string& blob, const std::string& varname) {
  std::string name;
  for (char c : varname + std::string(1, '\0')) { name += c; name += '\0'; }
  std::string guid((const char*)TRACE_GUID, 16);
  struct Store { const unsigned char* g; size_t hdr; };
  for (Store st : {Store{AUTH_VAR_GUID, 60}, Store{VAR_GUID, 32}}) {
    size_t at = blob.find(std::string((const char*)st.g, 16));
    if (at == std::string::npos) continue;
    if (at + 20 > blob.size()) throw std::invalid_argument("truncated variable store");
    size_t size = u32(blob, at + 16);
    size_t pos = at + 28, end = std::min(blob.size(), at + size);
    int copies = 0;
    Blob live;
    while (pos + st.hdr <= end) {
      if (u16(blob, pos) != 0x55AA) break;
      uint8_t state = blob[pos + 2];
      size_t name_size = u32(blob, pos + st.hdr - 24), data_size = u32(blob, pos + st.hdr - 20);
      size_t nstart = pos + st.hdr;
      if (nstart <= blob.size() && blob.compare(pos + st.hdr - 16, 16, guid) == 0 && blob.compare(nstart, name_size, name) == 0 &&
          nstart + name_size <= blob.size()) {
        copies++;
        if (state == 0x3F || state == 0x3E) live = blob.substr(nstart + name_size, data_size);
      }
      pos = (nstart + name_size + data_size + 3) & ~(size_t)3;
    }
    return {copies, live};
  }
  throw std::invalid_argument("no EDK2 variable store found");
}

std::string to_json(const Record& r, std::optional<int> copies, const std::vector<Step>& ring,
                    const std::optional<Loader>& loader) {
  Json j;
  j.open('{');
  j.kv("seq", r.seq);
  j.kv("status", r.status);
  j.kv("status_text", r.status_text);
  j.kv("flags", r.flags);
  j.key("flag_names");
  j.open('[');
  for (auto& n : r.flag_names) { j.sep(); j.str(n); }
  j.close(']');
  j.kv("steps", r.steps);
  j.kv("resume_from", r.resume_from);
  j.kv("uptime_ms", r.uptime_ms);
  j.kv("nv_left_kb", r.nv_left_kb);
  j.kv("budget_writes", r.budget_writes);
  j.kv("nv_used_kb", r.nv_used_kb);
  j.kv("step_writes", r.step_writes);
  j.kv("kernel", r.kernel);
  j.kv("record_size", r.record_size);
  j.key("crumbs");
  j.open('[');
  for (auto& c : r.crumbs) { j.sep(); j.step(c, false); }
  j.close(']');
  j.kv("messages", r.messages);
  j.key("stored_copies");
  if (copies) j.num(*copies); else j.s += "null";
  j.key("breadcrumb");
  if (!ring.empty()) j.step(ring.back(), true); else j.s += "null";
  j.key("ring");
  j.open('[');
  for (auto& s : ring) { j.sep(); j.step(s, true); }
  j.close(']');
  j.key("loader");
  if (loader) {
    j.open('{');
    j.kv("epoch", loader->epoch); j.kv("cycle", loader->cycle); j.kv("step", loader->step);
    j.kv("flags", loader->flags); j.kv("method", loader->method); j.kv("write_status", loader->write_status);
    j.kv("verify", loader->verify); j.kv("next", loader->next); j.kv("traces", loader->traces);
    j.kv("pending", loader->pending); j.kv("repeat", loader->repeat); j.kv("stick_next", loader->stick_next);
    j.kv("stick_traces", loader->stick_traces); j.kv("stick_pending", loader->stick_pending);
    j.kv("text", loader->text);
    j.close('}');
  } else {
    j.s += "null";
  }
  j.close('}');
  return j.s + "\n";
}

namespace {
std::optional<std::string> slurp(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return std::nullopt;
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}
}  // namespace

int decode_main(const std::vector<std::string>& args, std::ostream& out) {
  std::string path;
  bool vars = false, efivarfs = false, json = false;
  std::vector<std::string> step_files;
  for (size_t i = 0; i < args.size(); i++) {
    const std::string& a = args[i];
    if (a == "--vars") vars = true;
    else if (a == "--efivarfs") efivarfs = true;
    else if (a == "--json") json = true;
    else if (a == "--step" && i + 1 < args.size()) step_files.push_back(args[++i]);
    else if (!a.empty() && a[0] == '-' && a.size() > 1) {
      std::cerr << "decode-boottrace: unknown option " << a << "\n";
      return 2;
    } else if (path.empty()) path = a;
    else { std::cerr << "decode-boottrace: unexpected argument " << a << "\n"; return 2; }
  }
  if (path.empty()) {
    std::cerr << "usage: decode-boottrace PATH [--vars] [--efivarfs] [--step FILE]... [--json]\n";
    return 2;
  }
  try {
    auto file = slurp(path);
    if (!file) { std::cerr << "decode-boottrace: cannot read " << path << "\n"; return 1; }
    Blob blob = *file;
    std::optional<int> copies;
    std::optional<Loader> loader;
    std::vector<Blob> raws;
    for (auto& p : step_files) {
      auto raw = slurp(p);
      if (!raw) { std::cerr << "decode-boottrace: cannot read " << p << "\n"; return 1; }
      raws.push_back(efivarfs ? (raw->size() >= 4 ? raw->substr(4) : std::string()) : *raw);
    }
    if (vars) {
      std::vector<std::string> names{STEP_VARNAME};
      for (int i = 0; i < RING_MAX; i++) names.push_back(fmt("%s%02d", STEP_VARNAME, i));
      for (auto& n : names) raws.push_back(scan_vars(*blob, n).second);
      loader = decode_loader(scan_vars(*blob, LOADER_VARNAME).second);
      auto sv = scan_vars(*blob);
      copies = sv.first;
      blob = sv.second;
    } else if (efivarfs) {
      blob = blob->size() >= 4 ? blob->substr(4) : std::string();
      if (step_files.empty()) {
        std::string dir = path.find('/') == std::string::npos ? "." : path.substr(0, path.rfind('/'));
        if (dir.empty()) dir = "/";
        std::vector<std::string> names{STEP_VARNAME};
        for (int i = 0; i < RING_MAX; i++) names.push_back(fmt("%s%02d", STEP_VARNAME, i));
        names.push_back(LOADER_VARNAME);
        for (auto& n : names) {
          auto data = slurp(dir + "/" + n + "-" + GUID_TEXT);
          if (!data) continue;
          std::string body = data->size() >= 4 ? data->substr(4) : std::string();
          if (n == LOADER_VARNAME) loader = decode_loader(body);
          else raws.push_back(body);
        }
      }
    }
    auto ring = decode_ring(raws);
    if (!blob) {
      out << "no live " << VARNAME << " variable (" << copies.value_or(0) << " stored copies)\n";
      if (loader) out << loader_report(*loader);
      return 3;
    }
    Record rec = decode(*blob);
    if (json) {
      out << to_json(rec, copies, ring, loader);
    } else {
      out << report(rec, ring);
      if (loader) out << loader_report(*loader);
      if (copies) out << "(variable store holds " << *copies << " copies of the trace)\n";
    }
    return 0;
  } catch (const std::exception& e) {
    std::cerr << "decode-boottrace: " << e.what() << "\n";
    return 1;
  }
}

}  // namespace bt
