// SPDX-License-Identifier: BSD-2-Clause
#include "bundle.hpp"

#include <archive.h>
#include <archive_entry.h>
#include <dirent.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>

#include "davisual.hpp"
#include "plugin.hpp"
#include "system/farmd-cpp/sha256.hpp"

namespace daeext {

using farmd::sha256_file_hex;
using farmd::sha256_hex;

const char* const INDEX_SCHEMA = "daemonarchy/extension-index@1";
const char* const INDEX_NAME = "extensions-index.json.xz";

static const std::regex ID_RE("^[a-z][a-z0-9-]{1,31}$"), VERSION_RE("^[0-9]{1,4}\\.[0-9]{1,4}\\.[0-9]{1,4}$"), HEX_RE("^[0-9a-f]{64}$"),
    FEED_RE("^extensions-[a-z0-9]+-[a-z0-9]+-[0-9]{1,4}\\.[0-9]{1,4}\\.[0-9]{1,4}$");
static const std::vector<std::string> TYPES = {"game", "tool", "animation", "visualizer"};
static const std::vector<std::string> CAPABILITIES = {"draw", "input", "audio", "window"};

bool feed_name_ok(const std::string& n) { return std::regex_match(n, FEED_RE); }
std::string category_of(const std::string& type) {
  if (type == "game") return "Games";
  if (type == "tool") return "Tools";
  if (type == "animation" || type == "visualizer") return "Visuals";
  return "";
}
std::string bundle_name(const std::string& id, const std::string& version) { return "ext-" + id + "-" + version + ".tar.xz"; }

// ---- file helpers
std::string slurp(const std::string& path, bool* ok, long limit) {
  std::ifstream f(path, std::ios::binary);
  if (!f) { if (ok) *ok = false; return ""; }
  std::string out;
  char buf[65536];
  while (f.read(buf, sizeof buf) || f.gcount() > 0) {
    out.append(buf, static_cast<size_t>(f.gcount()));
    if (limit >= 0 && static_cast<long>(out.size()) > limit) break;
  }
  if (ok) *ok = true;
  return out;
}
bool spit_file(const std::string& path, const std::string& data) {
  std::ofstream f(path, std::ios::binary);
  f.write(data.data(), static_cast<std::streamsize>(data.size()));
  return static_cast<bool>(f);
}
void remove_tree(const std::string& path) {
  struct stat st;
  if (lstat(path.c_str(), &st) != 0) return;
  if (S_ISDIR(st.st_mode)) {
    if (DIR* d = opendir(path.c_str())) {
      std::vector<std::string> names;
      while (dirent* e = readdir(d)) { std::string n = e->d_name; if (n != "." && n != "..") names.push_back(n); }
      closedir(d);
      for (auto& n : names) remove_tree(path + "/" + n);
    }
    rmdir(path.c_str());
  } else unlink(path.c_str());
}
static std::string base_name(const std::string& p) {
  std::string s = p;
  while (s.size() > 1 && s.back() == '/') s.pop_back();
  size_t k = s.rfind('/');
  return k == std::string::npos ? s : s.substr(k + 1);
}
static std::string real_dir(const std::string& p) {
  char buf[4096];
  return realpath(p.c_str(), buf) ? std::string(buf) : p;
}
static bool is_int_in(const Json& v, long lo, long hi) { return v.is_int() && v.as_int() >= lo && v.as_int() <= hi; }

// ---- manifests
std::vector<std::string> check_manifest_fields(const Json& m) {
  std::vector<std::string> problems;
  if (!m.is_object()) return {"manifest is not an object"};
  if (!m.get("id").is_string() || !std::regex_match(m.get("id").as_string(), ID_RE)) problems.push_back("bad id");
  if (!m.get("version").is_string() || !std::regex_match(m.get("version").as_string(), VERSION_RE)) problems.push_back("version must be X.Y.Z");
  if (!m.get("name").is_string() || m.get("name").as_string().empty() || davisual::utf32(m.get("name").as_string()).size() > 64) problems.push_back("bad name");
  if (!m.get("type").is_string() || std::find(TYPES.begin(), TYPES.end(), m.get("type").as_string()) == TYPES.end()) problems.push_back("type must be one of game, tool, animation, visualizer");
  bool caps_ok = m.get("capabilities").is_array() && !m.get("capabilities").arr().empty(), has_draw = false;
  if (caps_ok)
    for (auto& c : m.get("capabilities").arr()) {
      if (!c.is_string() || std::find(CAPABILITIES.begin(), CAPABILITIES.end(), c.as_string()) == CAPABILITIES.end()) caps_ok = false;
      else if (c.as_string() == "draw") has_draw = true;
    }
  if (!caps_ok || !has_draw) problems.push_back("capabilities must be a non-empty subset of draw, input, audio, window including draw");
  if (!m.get("api").is_string() || !davisual::compatible(m.get("api").as_string())) problems.push_back("unsupported SDK api");
  if (!m.get("entry_sha256").is_string() || !std::regex_match(m.get("entry_sha256").as_string(), HEX_RE)) problems.push_back("entry_sha256 is not sealed");
  return problems;
}

// ---- making a bundle
std::string pack(const std::string& ext_dir_in) {
  std::string ext_dir = real_dir(ext_dir_in), id = base_name(ext_dir);
  std::vector<std::string> names;
  if (DIR* d = opendir(ext_dir.c_str())) {
    while (dirent* e = readdir(d)) { std::string n = e->d_name; if (n != "." && n != "..") names.push_back(n); }
    closedir(d);
  }
  std::sort(names.begin(), names.end());
  struct archive* a = archive_write_new();
  archive_write_set_format_ustar(a);
  archive_write_set_bytes_in_last_block(a, 1);
  std::string out;
  archive_write_open(a, &out, nullptr,
                     [](struct archive*, void* ud, const void* buf, size_t n) -> la_ssize_t { static_cast<std::string*>(ud)->append(static_cast<const char*>(buf), n); return static_cast<la_ssize_t>(n); },
                     nullptr);
  auto add = [&](const std::string& name, bool dir, const std::string& data) {
    struct archive_entry* e = archive_entry_new();
    archive_entry_set_pathname(e, name.c_str());
    archive_entry_set_filetype(e, dir ? AE_IFDIR : AE_IFREG);
    archive_entry_set_perm(e, dir ? 0755 : 0644);
    archive_entry_set_uid(e, 0); archive_entry_set_gid(e, 0);
    archive_entry_set_uname(e, ""); archive_entry_set_gname(e, "");
    archive_entry_set_mtime(e, 0, 0);
    if (!dir) archive_entry_set_size(e, static_cast<la_int64_t>(data.size()));
    archive_write_header(a, e);
    if (!dir && !data.empty()) archive_write_data(a, data.data(), data.size());
    archive_entry_free(e);
  };
  add(id + "/", true, "");
  for (auto& n : names) {
    if (n == "__pycache__") continue;  // bytecode beside the source is never part of an extension
    std::string path = ext_dir + "/" + n;
    struct stat st;
    if (lstat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode) || n[0] == '.') { archive_write_free(a); throw BundleError(id + "/" + n + ": only plain visible files can be bundled"); }
    add(id + "/" + n, false, slurp(path));
  }
  archive_write_close(a);
  archive_write_free(a);
  return out;
}

std::string compress(const std::string& data) {
  struct archive* a = archive_write_new();
  archive_write_set_format_raw(a);
  archive_write_set_bytes_in_last_block(a, 1);
  archive_write_add_filter_xz(a);
  archive_write_set_filter_option(a, "xz", "compression-level", "9e");
  archive_write_set_filter_option(a, "xz", "threads", "1");
  std::string out;
  archive_write_open(a, &out, nullptr,
                     [](struct archive*, void* ud, const void* buf, size_t n) -> la_ssize_t { static_cast<std::string*>(ud)->append(static_cast<const char*>(buf), n); return static_cast<la_ssize_t>(n); },
                     nullptr);
  struct archive_entry* e = archive_entry_new();
  archive_entry_set_filetype(e, AE_IFREG);
  archive_write_header(a, e);
  archive_write_data(a, data.data(), data.size());
  archive_entry_free(e);
  archive_write_close(a);
  archive_write_free(a);
  return out;
}

static Json parse_json(const std::string& text, std::string* err) {
  Json j;
  if (!Json::parse(text, &j, err)) return Json();
  return j;
}

Json build_bundle(const std::string& ext_dir, const std::string& out_dir) {
  bool ok = false;
  std::string text = slurp(ext_dir + "/manifest.json", &ok);
  std::string err;
  Json manifest = ok ? parse_json(text, &err) : Json();
  auto problems = check_manifest_fields(manifest);
  if (!ok) problems = {"unreadable manifest"};
  if (!problems.empty()) {
    std::string all;
    for (auto& p : problems) all += (all.empty() ? "" : "; ") + p;
    throw BundleError(base_name(ext_dir) + ": " + all);
  }
  if (manifest.get("id").as_string() != base_name(real_dir(ext_dir))) throw BundleError("the manifest id must match its directory name");
  std::string raw = pack(ext_dir), packed = compress(raw);
  std::string name = bundle_name(manifest.get("id").as_string(), manifest.get("version").as_string());
  mkdir(out_dir.c_str(), 0755);
  spit_file(out_dir + "/" + name, packed);
  Json entry = Json::object(), bundle = Json::object(), caps = Json::array(), ms = Json::array();
  for (auto& c : manifest.get("capabilities").arr()) caps.push(c);
  if (manifest.get("min_size").is_array()) ms = manifest.get("min_size"); else { ms.push(0); ms.push(0); }
  entry["id"] = manifest.get("id"); entry["name"] = manifest.get("name"); entry["version"] = manifest.get("version");
  entry["type"] = manifest.get("type"); entry["category"] = category_of(manifest.get("type").as_string());
  entry["description"] = manifest.has("description") ? manifest.get("description") : Json("");
  entry["capabilities"] = caps; entry["min_size"] = ms; entry["api"] = manifest.get("api");
  bundle["file"] = name; bundle["bytes"] = static_cast<long long>(packed.size()); bundle["sha256"] = sha256_hex(packed);
  bundle["raw_bytes"] = static_cast<long long>(raw.size()); bundle["raw_sha256"] = sha256_hex(raw);
  entry["bundle"] = bundle;
  return entry;
}

std::string build_index(const std::vector<Json>& entries, const std::string& feed, const std::string& arch, const std::string& generated) {
  if (!feed_name_ok(feed)) throw BundleError("feed name '" + feed + "' is not extensions-<os>-<arch>-X.Y.Z");
  std::set<std::string> ids;
  for (auto& e : entries) if (!ids.insert(e.get("id").as_string()).second) throw BundleError("duplicate extension ids");
  std::vector<Json> sorted = entries;
  std::sort(sorted.begin(), sorted.end(), [](const Json& a, const Json& b) { return a.get("id").as_string() < b.get("id").as_string(); });
  Json index = Json::object(), list = Json::array();
  for (auto& e : sorted) list.push(e);
  std::string when = generated;
  if (when.empty()) { char buf[32]; std::time_t t = std::time(nullptr); std::strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M:%SZ", std::gmtime(&t)); when = buf; }
  index["schema"] = INDEX_SCHEMA; index["feed"] = feed; index["arch"] = arch; index["generated"] = when; index["extensions"] = list;
  return davisual::plugin::pretty_json(index) + "\n";
}

// ---- signatures
std::pair<int, std::string> run_capture(const std::vector<std::string>& argv, int timeout_s) {
  int p[2];
  if (pipe(p) != 0) return {1, ""};
  pid_t pid = fork();
  if (pid < 0) { close(p[0]); close(p[1]); return {1, ""}; }
  if (pid == 0) {
    int dn = open("/dev/null", O_RDONLY);
    if (dn >= 0) dup2(dn, 0);
    dup2(p[1], 1); dup2(p[1], 2);
    close(p[0]); close(p[1]);
    alarm(static_cast<unsigned>(timeout_s));
    std::vector<char*> a;
    for (auto& s : argv) a.push_back(const_cast<char*>(s.c_str()));
    a.push_back(nullptr);
    execvp(a[0], a.data());
    _exit(127);
  }
  close(p[1]);
  std::string out;
  char buf[4096];
  ssize_t n;
  while ((n = read(p[0], buf, sizeof buf)) > 0) out.append(buf, static_cast<size_t>(n));
  close(p[0]);
  int st = 0;
  waitpid(pid, &st, 0);
  while (!out.empty() && std::isspace(static_cast<unsigned char>(out.back()))) out.pop_back();
  return {WIFEXITED(st) ? WEXITSTATUS(st) : 128, out};
}

void sign_file(const std::string& path, const std::string& key) {
  auto r = run_capture({"openssl", "dgst", "-sha256", "-sign", key, "-out", path + ".sig", path});
  if (r.first == 127) throw BundleError("openssl is not usable");
  if (r.first != 0) throw BundleError("signing " + base_name(path) + " failed: " + r.second.substr(0, 200));
}
bool verify_file(const std::string& path, const std::string& pubkey) {
  struct stat st;
  if (stat((path + ".sig").c_str(), &st) != 0 || !S_ISREG(st.st_mode)) return false;
  auto r = run_capture({"openssl", "dgst", "-sha256", "-verify", pubkey, "-signature", path + ".sig", path});
  if (r.first == 127) throw BundleError("openssl is not usable");
  return r.first == 0 && r.second.find("Verified OK") != std::string::npos;
}

// ---- reading and checking
std::string decompress_bounded(const std::string& data, long limit) {
  struct archive* a = archive_read_new();
  archive_read_support_filter_xz(a);
  archive_read_support_format_raw(a);
  // The xz filter must be present: raw alone would pass any bytes through.
  if (data.size() < 6 || std::memcmp(data.data(), "\xFD" "7zXZ\0", 6) != 0) { archive_read_free(a); throw BundleError("not a valid xz stream: bad magic"); }
  if (archive_read_open_memory(a, data.data(), data.size()) != ARCHIVE_OK) { std::string e = archive_error_string(a); archive_read_free(a); throw BundleError("not a valid xz stream: " + e); }
  struct archive_entry* e;
  std::string out;
  if (archive_read_next_header(a, &e) != ARCHIVE_OK) { std::string m = archive_error_string(a) ? archive_error_string(a) : "empty"; archive_read_free(a); throw BundleError("not a valid xz stream: " + m); }
  char buf[65536];
  for (;;) {
    la_ssize_t n = archive_read_data(a, buf, sizeof buf);
    if (n < 0) { std::string m = archive_error_string(a); archive_read_free(a); throw BundleError("not a valid xz stream: " + m); }
    if (n == 0) break;
    out.append(buf, static_cast<size_t>(n));
    if (static_cast<long>(out.size()) > limit) { archive_read_free(a); throw BundleError("expands beyond its declared size"); }
  }
  archive_read_free(a);
  return out;
}

void check_entry(const Json& entry) {
  if (!entry.is_object()) throw BundleError("index entry is not an object");
  Json probe = entry;
  probe["entry_sha256"] = std::string(64, '0');
  auto problems = check_manifest_fields(probe);
  const Json& b = entry.get("bundle");
  if (!b.is_object()) problems.push_back("no bundle");
  else {
    if (!entry.get("id").is_string() || !entry.get("version").is_string() || b.get("file").str() != bundle_name(entry.get("id").as_string(), entry.get("version").as_string())) problems.push_back("bundle file name does not match id and version");
    for (const char* k : {"sha256", "raw_sha256"})
      if (!b.get(k).is_string() || !std::regex_match(b.get(k).as_string(), HEX_RE)) problems.push_back(std::string("bad ") + k);
    if (!is_int_in(b.get("bytes"), 1, MAX_BUNDLE_BYTES)) problems.push_back("bad bytes");
    if (!is_int_in(b.get("raw_bytes"), 1, MAX_RAW_BYTES)) problems.push_back("bad raw_bytes");
  }
  const Json& size = entry.has("min_size") ? entry.get("min_size") : Json();
  if (entry.has("min_size")) {
    if (!(size.is_array() && size.arr().size() == 2 && is_int_in(size.arr()[0], 0, 400) && is_int_in(size.arr()[1], 0, 400))) problems.push_back("bad min_size");
  }
  if (!problems.empty()) {
    std::string all;
    for (auto& p : problems) all += (all.empty() ? "" : "; ") + p;
    throw BundleError("index entry '" + entry.get("id").str() + "': " + all);
  }
}

Json parse_index(const std::string& compressed, const std::string& expected_feed) {
  if (static_cast<long>(compressed.size()) > MAX_INDEX_BYTES) throw BundleError("index is too large");
  std::string text = decompress_bounded(compressed, MAX_INDEX_RAW), err;
  Json index;
  if (!Json::parse(text, &index, &err)) throw BundleError("index is not JSON: " + err);
  if (!index.is_object() || index.get("schema").str() != INDEX_SCHEMA) throw BundleError("index has the wrong schema");
  if (!index.get("feed").is_string() || !feed_name_ok(index.get("feed").as_string())) throw BundleError("index names no valid feed");
  if (!expected_feed.empty() && index.get("feed").as_string() != expected_feed) throw BundleError("index is for feed '" + index.get("feed").as_string() + "', not '" + expected_feed + "'");
  if (!index.get("extensions").is_array()) throw BundleError("index lists no extensions");
  std::set<std::string> seen;
  for (auto& e : index.get("extensions").arr()) {
    check_entry(e);
    if (!seen.insert(e.get("id").as_string()).second) throw BundleError("duplicate extension id in the index");
  }
  return index;
}

Json verified_index(const std::string& index_path, const std::string& pubkey, const std::string& expected_feed) {
  if (!verify_file(index_path, pubkey)) throw BundleError("the extension index signature is not valid for the pinned key");
  bool ok = false;
  std::string data = slurp(index_path, &ok, MAX_INDEX_BYTES + 1);
  if (!ok) throw BundleError("the extension index cannot be read");
  return parse_index(data, expected_feed);
}

std::string verify_bundle(const std::string& path, const Json& entry, const std::string& pubkey) {
  const Json& info = entry.get("bundle");
  const std::string id = entry.get("id").str();
  struct stat st;
  if (stat(path.c_str(), &st) != 0) throw BundleError(id + ": the bundle is missing");
  if (st.st_size != info.get("bytes").as_int()) throw BundleError(id + ": size " + std::to_string(st.st_size) + " is not the " + std::to_string(info.get("bytes").as_int()) + " the index lists");
  bool ok = false;
  std::string sha = sha256_file_hex(path, &ok);
  if (!ok || sha != info.get("sha256").str()) throw BundleError(id + ": SHA-256 does not match the index");
  if (!verify_file(path, pubkey)) throw BundleError(id + ": signature is not valid for the pinned key");
  std::string raw = decompress_bounded(slurp(path), static_cast<long>(info.get("raw_bytes").as_int()));
  if (static_cast<long long>(raw.size()) != info.get("raw_bytes").as_int() || sha256_hex(raw) != info.get("raw_sha256").str()) throw BundleError(id + ": uncompressed content does not match the index");
  return raw;
}

void check_extracted(const std::string& directory, const Json& entry) {
  const std::string id = entry.get("id").str();
  bool ok = false;
  std::string text = slurp(directory + "/manifest.json", &ok), err;
  Json manifest = ok ? parse_json(text, &err) : Json();
  if (!ok || !manifest.is_object()) throw BundleError(id + ": unreadable manifest: " + (ok ? err : "cannot read"));
  for (const char* k : {"id", "name", "version", "type", "capabilities", "api"})
    if (manifest.get(k).dump() != entry.get(k).dump()) throw BundleError(id + ": manifest " + k + " differs from the signed index");
  Json zero = Json::array(); zero.push(0); zero.push(0);
  if ((manifest.has("min_size") ? manifest.get("min_size") : zero).dump() != (entry.has("min_size") ? entry.get("min_size") : zero).dump()) throw BundleError(id + ": manifest min_size differs from the signed index");
  std::string entry_file = directory + "/" + manifest.get("entry").str();
  struct stat st;
  bool good = manifest.get("entry").is_string() && stat(entry_file.c_str(), &st) == 0 && S_ISREG(st.st_mode);
  if (good) { bool k = false; std::string s = sha256_file_hex(entry_file, &k); good = k && s == manifest.get("entry_sha256").str(); }
  if (!good) throw BundleError(id + ": entry file does not match its manifest");
}

std::string extract(const std::string& raw, const Json& entry, const std::string& dest_root) {
  const std::string id = entry.get("id").as_string();
  mkdir(dest_root.c_str(), 0755);
  std::string tmpl = dest_root + "/.extract-XXXXXX";
  std::vector<char> tb(tmpl.begin(), tmpl.end()); tb.push_back(0);
  if (!mkdtemp(tb.data())) throw BundleError("cannot create a staging directory");
  std::string stage = tb.data();
  struct Cleanup { std::string d; ~Cleanup() { remove_tree(d); } } cleanup{stage};
  struct archive* a = archive_read_new();
  archive_read_support_format_tar(a);
  if (archive_read_open_memory(a, raw.data(), raw.size()) != ARCHIVE_OK) { archive_read_free(a); throw BundleError("not a valid tar"); }
  std::vector<std::pair<std::string, std::string>> files;
  std::set<std::string> names;
  int count = 0;
  struct archive_entry* e;
  try {
    for (;;) {
      int rc = archive_read_next_header(a, &e);
      if (rc == ARCHIVE_EOF) break;
      if (rc < ARCHIVE_WARN) throw BundleError(std::string("not a valid tar: ") + archive_error_string(a));
      if (++count > MAX_FILES + 1) throw BundleError("too many files");
      std::string member = archive_entry_pathname(e) ? archive_entry_pathname(e) : "";
      std::string name = member;
      while (!name.empty() && name.back() == '/') name.pop_back();
      std::vector<std::string> parts;
      { std::stringstream ss(name); std::string p; while (std::getline(ss, p, '/')) parts.push_back(p); if (!name.empty() && name.back() == '/') parts.push_back(""); }
      bool bad = member.empty() || member[0] == '/' || member.find('\\') != std::string::npos || parts.empty() || parts[0] != id || parts.size() > 2;
      for (auto& p : parts) if (p.empty() || p == "..") bad = true;
      if (bad) throw BundleError("unsafe path in bundle: '" + member + "'");
      if (archive_entry_hardlink(e) || archive_entry_symlink(e)) throw BundleError("unacceptable member: '" + member + "'");
      auto type = archive_entry_filetype(e);
      if (type == AE_IFDIR) {
        if (parts.size() != 1) throw BundleError("nested directories are not allowed");
        continue;
      }
      if (type != AE_IFREG || archive_entry_size(e) > MAX_FILE_BYTES || !names.insert(name).second) throw BundleError("unacceptable member: '" + member + "'");
      std::string data(static_cast<size_t>(archive_entry_size(e)), '\0');
      la_ssize_t got = data.empty() ? 0 : archive_read_data(a, &data[0], data.size());
      if (got < 0 || static_cast<size_t>(got) != data.size()) throw BundleError("truncated member: '" + member + "'");
      files.push_back({parts[1], data});
    }
  } catch (...) { archive_read_free(a); throw; }
  archive_read_free(a);
  std::string target = stage + "/" + id;
  mkdir(target.c_str(), 0755);
  for (auto& f : files) {
    std::string path = target + "/" + f.first;
    spit_file(path, f.second);
    chmod(path.c_str(), 0644);
  }
  check_extracted(target, entry);
  std::string final_dir = dest_root + "/" + id;
  remove_tree(final_dir);
  if (rename(target.c_str(), final_dir.c_str()) != 0) throw BundleError("cannot install the extracted extension");
  return final_dir;
}

Json verify_feed(const std::string& directory, const std::string& pubkey, const std::string& expected_feed, std::vector<FeedRow>* rows) {
  Json index = verified_index(directory + "/" + INDEX_NAME, pubkey, expected_feed);
  struct stat st;
  bool ok = false;
  if (rows) {
    stat((directory + "/" + INDEX_NAME).c_str(), &st);
    rows->push_back({INDEX_NAME, static_cast<long>(st.st_size), 0, sha256_file_hex(directory + "/" + INDEX_NAME, &ok)});
  }
  for (auto& entry : index.get("extensions").arr()) {
    std::string path = directory + "/" + entry.get("bundle").get("file").as_string();
    std::string raw = verify_bundle(path, entry, pubkey);
    std::string scratch = directory + "/.verify-XXXXXX";
    std::vector<char> sb(scratch.begin(), scratch.end()); sb.push_back(0);
    if (!mkdtemp(sb.data())) throw BundleError("cannot create a scratch directory");
    struct Cleanup { std::string d; ~Cleanup() { remove_tree(d); } } cleanup{sb.data()};
    extract(raw, entry, sb.data());
    if (rows) rows->push_back({entry.get("bundle").get("file").as_string(), static_cast<long>(entry.get("bundle").get("bytes").as_int()), static_cast<long>(entry.get("bundle").get("raw_bytes").as_int()), entry.get("bundle").get("sha256").as_string()});
  }
  return index;
}

// ---- fetching
static long long now_us() { return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::system_clock::now().time_since_epoch()).count(); }

Trace::Trace(const std::string& p) {
  const char* env = std::getenv("DAEMONARCHY_TRACE_FILE");
  const std::string dflt = "/tmp/daemonarchy-install-trace.jsonl";
  struct stat st;
  path = !p.empty() ? p : env && *env ? env : stat(dflt.c_str(), &st) == 0 ? dflt : "";
  const char* s = std::getenv("DAEMONARCHY_TRACE_START_US");
  if (s && *s && std::all_of(s, s + std::strlen(s), [](unsigned char c) { return std::isdigit(c); })) start_us = std::atoll(s);
  else if (!path.empty()) {
    std::ifstream f(path);
    std::string line, err;
    if (std::getline(f, line)) { Json j; if (Json::parse(line, &j, &err) && j.is_object()) start_us = j.get("t_us").as_int(0); }
  }
}
void Trace::event(const std::string& name, Json fields) {
  if (path.empty()) return;
  long long now = now_us();
  Json row = Json::object();
  row["t_us"] = now; row["since_start_us"] = std::max(0LL, now - start_us); row["event"] = name; row["source"] = "extensions";
  for (auto& kv : fields.obj()) row[kv.first] = kv.second;
  std::ofstream f(path, std::ios::app);
  if (f) f << row.dump() << "\n";
}

bool allowed_url(const std::string& url) {
  std::smatch m;
  if (std::regex_match(url, m, std::regex("^https://[^/?#\\s]+.*$"))) return true;
  if (std::regex_match(url, m, std::regex("^http://(127\\.0\\.0\\.1|localhost|\\[::1\\])(:[0-9]+)?(/.*)?$"))) return true;
  return false;
}

long fetch(const std::string& url, const std::string& dest, long max_bytes, Trace* trace_in, const std::string& name, int timeout) {
  Trace local;
  Trace* trace = trace_in ? trace_in : &local;
  if (!allowed_url(url)) throw BundleError("extension downloads need https");
  auto started = std::chrono::steady_clock::now();
  long got = 0;
  std::string status = "ok";
  auto finish = [&] {
    Json f = Json::object();
    f["name"] = name.empty() ? base_name(url) : name; f["bytes"] = static_cast<long long>(got);
    f["dur_us"] = static_cast<long long>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - started).count());
    f["status"] = status;
    trace->event("ext_fetch", f);
  };
  struct stat st;
  bool have_fetch = stat("/usr/bin/fetch", &st) == 0;
  std::vector<std::string> argv = have_fetch ? std::vector<std::string>{"/usr/bin/fetch", "-q", "-T", std::to_string(timeout), "-o", dest, url}
                                             : std::vector<std::string>{"curl", "-fsS", "--max-time", std::to_string(timeout), "--max-filesize", std::to_string(max_bytes), "-o", dest, url};
  unlink(dest.c_str());
  pid_t pid = fork();
  if (pid < 0) { status = "fork"; finish(); throw Unreachable("could not download " + (name.empty() ? url : name)); }
  if (pid == 0) {
    struct rlimit rl = {static_cast<rlim_t>(max_bytes + 1), static_cast<rlim_t>(max_bytes + 1)};
    setrlimit(RLIMIT_FSIZE, &rl);
    int dn = open("/dev/null", O_RDWR);
    if (dn >= 0) { dup2(dn, 0); dup2(dn, 1); dup2(dn, 2); }
    std::vector<char*> a;
    for (auto& s : argv) a.push_back(const_cast<char*>(s.c_str()));
    a.push_back(nullptr);
    execvp(a[0], a.data());
    _exit(127);
  }
  int wst = 0;
  waitpid(pid, &wst, 0);
  bool too_big = WIFSIGNALED(wst) && WTERMSIG(wst) == SIGXFSZ;
  if (WIFEXITED(wst) && WEXITSTATUS(wst) == 63) too_big = true;  // curl: maximum file size exceeded
  if (stat(dest.c_str(), &st) == 0) got = static_cast<long>(st.st_size);
  if (too_big || got > max_bytes) { unlink(dest.c_str()); status = "refused"; finish(); throw BundleError("download is larger than the index allows"); }
  if (!(WIFEXITED(wst) && WEXITSTATUS(wst) == 0)) { unlink(dest.c_str()); status = "OSError"; finish(); throw Unreachable("could not download " + (name.empty() ? url : name) + ": OSError"); }
  finish();
  return got;
}

}  // namespace daeext
