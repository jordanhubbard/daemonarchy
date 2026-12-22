#include "applefw.h"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <set>
#include <sstream>

#include "pkgs/sysutils/daemonarchy-pkg/dnix/hash.h"
#include "pkgs/sysutils/daemonarchy-pkg/dnix/json.h"

namespace fs = std::filesystem;

namespace applefw {

const Profile &production() {
  static const Profile p = {
      "MacBookPro16,1",
      789568598,
      "591f07a9a4a58d855a2e53b86a5f5da854a250000a66a9382adaf106c20f839b",
      "macOS Base System/usr/share/firmware/wifi/C-4364__s-B3",
      "usr/share/firmware/wifi/C-4364__s-B3",
      int64_t(2) * 1024 * 1024 * 1024,
      {
          {"brcmfmac4364b3-pcie.bin", "borneo.trx", 820013,
           "5bea76866f6c08c16e64f5c3d833a776e6f419b7758638d818b64ce64820aa2c"},
          {"brcmfmac4364b3-pcie.txt", "P-bali_M-HRPN_V-u__m-7.7.txt", 12905,
           "3379a394ab8e1b883514b677876cd158d654e7377bc35f43ab99f6d2ae37ea25"},
          {"brcmfmac4364b3-pcie.clm_blob", "bali.clmb", 31998,
           "61f9ffe33d4137eac1dfd93c4be03e6c721f282cfc85a89d7d345ffd12f9f9ac"},
          {"brcmfmac4364b3-pcie.txcap_blob", "bali.txcb", 723,
           "8b794d5ce9311d2794a6eff4f35ffd1d362f341cb648a3b98f7d7420a251866c"},
      }};
  return p;
}

namespace {

const char *kRecoveryHost = "osrecovery.apple.com";
const char *kBoardId = "Mac-827FAC58A8FDFA22";
const char *kProduct = "696-08090";
const int64_t kListingLineLimit = 20000000;
const char *kSourceKinds[] = {"apple-download", "recovery-image", "internal-apfs", "verified-files"};

std::string sha_hex(const std::string &data) { return dnix::hex(dnix::sha256(data.data(), data.size())); }

void check_model(const std::string &model, const Profile &p) {
  if (model != p.model) throw Refused("this firmware profile is only for " + p.model);
}

bool is_link(const fs::path &p) {
  struct stat st;
  return lstat(p.c_str(), &st) == 0 && S_ISLNK(st.st_mode);
}

// ---------------------------------------------------------------- subprocesses

struct Child {
  pid_t pid = -1;
  int out = -1;
};

// Runs argv (PATH lookup) with stdin from /dev/null, stdout piped, stderr to /dev/null.
Child spawn(const std::vector<std::string> &argv) {
  int fds[2];
  if (pipe(fds) != 0) throw Refused("cannot create a pipe");
  pid_t pid = fork();
  if (pid < 0) throw Refused("cannot fork");
  if (pid == 0) {
    int devnull = open("/dev/null", O_RDWR);
    dup2(devnull, 0);
    dup2(devnull, 2);
    dup2(fds[1], 1);
    close(fds[0]);
    close(fds[1]);
    std::vector<char *> a;
    for (const auto &s : argv) a.push_back(const_cast<char *>(s.c_str()));
    a.push_back(nullptr);
    execvp(a[0], a.data());
    _exit(127);
  }
  close(fds[1]);
  return {pid, fds[0]};
}

int finish(Child &c, bool kill_first) {
  if (c.out >= 0) close(c.out);
  c.out = -1;
  if (kill_first) kill(c.pid, SIGKILL);
  int status = 0;
  waitpid(c.pid, &status, 0);
  return WIFEXITED(status) ? WEXITSTATUS(status) : 255;
}

// 7-Zip is spawned with a PATH lookup: sevenzip() names the binary.
std::string sevenzip() { return "7z"; }

// ---------------------------------------------------------------- bounded copies

// Copies SRC (a regular file, no symlinks) to TARGET (exclusive create) while checking size and SHA-256.
void snapshot_image(const fs::path &source, const fs::path &target, const Profile &p) {
  if (is_link(source) || !fs::is_regular_file(source))
    throw Refused("recovery image must be a regular file, not a symlink");
  int in = open(source.c_str(), O_RDONLY | O_NOFOLLOW);
  if (in < 0) throw Refused("cannot open " + source.string());
  struct stat st;
  if (fstat(in, &st) != 0 || !S_ISREG(st.st_mode)) {
    close(in);
    throw Refused("recovery image must be a regular file");
  }
  int out = open(target.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
  if (out < 0) {
    close(in);
    throw Refused("cannot create " + target.string());
  }
  dnix::Sha256 h;
  int64_t size = 0;
  std::vector<char> buf(1 << 20);
  bool tooBig = false;
  for (ssize_t n; (n = read(in, buf.data(), buf.size())) > 0;) {
    size += n;
    if (size > p.image_bytes) { tooBig = true; break; }
    h.update(buf.data(), size_t(n));
    if (write(out, buf.data(), size_t(n)) != n) { tooBig = true; break; }
  }
  close(in);
  close(out);
  if (tooBig) {
    unlink(target.c_str());
    throw Refused("recovery image exceeds the pinned size");
  }
  if (size != p.image_bytes || dnix::hex(h.finish()) != p.image_sha256) {
    unlink(target.c_str());
    throw Refused("recovery image does not match the pinned Apple image");
  }
}

using Payloads = std::vector<std::pair<std::string, std::string>>;  // dest -> bytes, in profile order

Payloads extract(const fs::path &image, const std::string &root, const Profile &p) {
  Payloads out;
  for (const auto &f : p.files) {
    Child c = spawn({sevenzip(), "x", "-so", image.string(), root + "/" + f.source});
    std::string data;
    char buf[65536];
    for (ssize_t n; (n = read(c.out, buf, sizeof buf)) > 0;) data.append(buf, size_t(n));
    int rc = finish(c, false);
    if (rc || int64_t(data.size()) != f.size || sha_hex(data) != f.sha256)
      throw Refused("recovery firmware differs from the selected board: " + f.dest);
    out.push_back({f.dest, data});
  }
  return out;
}

std::vector<std::string> archive_listing(const fs::path &archive) {
  Child c = spawn({sevenzip(), "l", "-slt", "-ba", archive.string()});
  std::vector<std::string> paths;
  std::string pending;
  int64_t count = 0;
  char buf[65536];
  bool over = false;
  auto line = [&](const std::string &l) {
    if (++count > kListingLineLimit) { over = true; return; }
    if (l.rfind("Path = ", 0) == 0) paths.push_back(l.substr(7));
  };
  for (ssize_t n; !over && (n = read(c.out, buf, sizeof buf)) > 0;) {
    pending.append(buf, size_t(n));
    size_t nl;
    while (!over && (nl = pending.find('\n')) != std::string::npos) {
      line(pending.substr(0, nl));
      pending.erase(0, nl + 1);
    }
  }
  finish(c, over);
  if (over) throw Refused("internal disk listing exceeds its bound");
  return paths;
}

bool ends_with(const std::string &s, const std::string &suffix) {
  return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

std::string random_hex(int bytes) {
  std::string out;
  FILE *f = std::fopen("/dev/urandom", "rb");
  for (int i = 0; i < bytes; i++) {
    unsigned char c = 0;
    if (!f || std::fread(&c, 1, 1, f) != 1) c = (unsigned char)std::rand();
    char b[3];
    std::snprintf(b, sizeof b, "%02x", c);
    out += b;
  }
  if (f) std::fclose(f);
  return out;
}

std::string upper(std::string s) {
  for (auto &c : s) c = char(std::toupper((unsigned char)c));
  return s;
}

// Copies one 7-Zip member to TARGET, bounded; returns size and SHA-256.
std::pair<int64_t, std::string> copy_member(const fs::path &archive, const std::string &member, const fs::path &target,
                                            int64_t limit) {
  int out = open(target.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
  if (out < 0) throw Refused("cannot create " + target.string());
  Child c = spawn({sevenzip(), "x", "-so", archive.string(), member});
  dnix::Sha256 h;
  int64_t size = 0;
  bool over = false;
  std::vector<char> buf(1 << 20);
  for (ssize_t n; (n = read(c.out, buf.data(), buf.size())) > 0;) {
    size += n;
    if (size > limit) { over = true; break; }
    h.update(buf.data(), size_t(n));
    if (write(out, buf.data(), size_t(n)) != n) { over = true; break; }
  }
  close(out);
  int rc = finish(c, over);
  if (over) throw Refused("internal recovery image exceeds its size bound");
  if (rc) throw Refused("7-Zip could not read the internal recovery image");
  return {size, dnix::hex(h.finish())};
}

struct Imported {
  Payloads payloads;
  std::string source, kind;
  bool has_observed = false;
  std::string observed;
  bool has_pinned = false, pinned = false;
};

Imported import_internal(const fs::path &device, const fs::path &temporary, const Profile &p) {
  read_only_device(device);
  std::set<std::string> images, roots;
  const std::string binfile = p.files.front().source;
  for (const auto &path : archive_listing(device)) {
    if (ends_with(path, "/BaseSystem.dmg") || path == "BaseSystem.dmg") {
      images.insert(path);
    } else if (ends_with(path, p.firmware_suffix + "/" + binfile)) {
      roots.insert(path.substr(0, path.rfind('/')));
    }
  }
  std::vector<std::string> failures;
  for (const auto &member : images) {
    fs::path image = temporary / ("internal-" + random_hex(8) + ".dmg");
    try {
      auto [size, observed] = copy_member(device, member, image, p.internal_image_limit);
      Imported r;
      try {
        r.payloads = extract(image, p.firmware_root, p);
      } catch (...) {
        unlink(image.c_str());
        throw;
      }
      unlink(image.c_str());
      r.source = "internal APFS recovery image " + member;
      r.kind = "internal-apfs";
      r.has_observed = true;
      r.observed = observed;
      r.has_pinned = true;
      r.pinned = size == p.image_bytes && observed == p.image_sha256;
      return r;
    } catch (const Refused &e) {
      unlink(image.c_str());
      failures.push_back(member + ": " + e.what());
    }
  }
  for (const auto &root : roots) {
    try {
      Imported r;
      r.payloads = extract(device, root, p);
      r.source = "internal APFS volume " + root;
      r.kind = "internal-apfs";
      r.has_pinned = true;
      r.pinned = false;
      return r;
    } catch (const Refused &e) {
      failures.push_back(root + ": " + e.what());
    }
  }
  if (images.empty() && roots.empty())
    throw Refused("no macOS recovery image or BCM4364 firmware found on " + device.string());
  std::string joined;
  for (size_t i = 0; i < failures.size(); i++) joined += (i ? "; " : "") + failures[i];
  throw Refused("no internal source matched the selected board: " + joined);
}

// ---------------------------------------------------------------- Apple download over plain HTTP

struct Url {
  std::string host, port = "80", path;
  bool http = false;
};

Url parse_url(const std::string &u) {
  Url r;
  if (u.rfind("http://", 0) != 0) return r;
  r.http = true;
  std::string rest = u.substr(7);
  size_t slash = rest.find('/');
  std::string auth = slash == std::string::npos ? rest : rest.substr(0, slash);
  r.path = slash == std::string::npos ? "/" : rest.substr(slash);
  size_t colon = auth.find(':');
  if (colon != std::string::npos) {
    r.port = auth.substr(colon + 1);
    auth = auth.substr(0, colon);
  }
  r.host = auth;
  return r;
}

struct Response {
  int status = 0;
  std::vector<std::pair<std::string, std::string>> headers;
};

// One HTTP request; the body goes to SINK(chunk) and stops (Refused) when SINK throws. Connection: close, no redirects.
Response http(const Url &u, const std::string &method, const std::vector<std::string> &headers, const std::string &body,
              const std::function<void(const char *, size_t)> &sink) {
  addrinfo hints{}, *res = nullptr;
  hints.ai_socktype = SOCK_STREAM;
  if (getaddrinfo(u.host.c_str(), u.port.c_str(), &hints, &res) != 0 || !res)
    throw Refused("cannot resolve " + u.host);
  int fd = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
  timeval tv{30, 0};
  if (fd >= 0) {
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
  }
  if (fd < 0 || connect(fd, res->ai_addr, res->ai_addrlen) != 0) {
    freeaddrinfo(res);
    if (fd >= 0) close(fd);
    throw Refused("cannot connect to " + u.host);
  }
  freeaddrinfo(res);
  std::string req = method + " " + u.path + " HTTP/1.1\r\nHost: " + u.host + "\r\n";
  for (const auto &h : headers) req += h + "\r\n";
  if (!body.empty() || method == "POST") req += "Content-Length: " + std::to_string(body.size()) + "\r\n";
  req += "Connection: close\r\n\r\n" + body;
  for (size_t off = 0; off < req.size();) {
    ssize_t n = send(fd, req.data() + off, req.size() - off, 0);
    if (n <= 0) { close(fd); throw Refused("request to " + u.host + " failed"); }
    off += size_t(n);
  }
  std::string buf;
  char chunk[65536];
  size_t hdr_end;
  while ((hdr_end = buf.find("\r\n\r\n")) == std::string::npos) {
    ssize_t n = recv(fd, chunk, sizeof chunk, 0);
    if (n <= 0 || buf.size() > 65536) { close(fd); throw Refused("bad response from " + u.host); }
    buf.append(chunk, size_t(n));
  }
  Response r;
  std::istringstream hs(buf.substr(0, hdr_end));
  std::string line;
  std::getline(hs, line);
  if (line.size() >= 12) r.status = std::atoi(line.c_str() + 9);
  bool chunked = false;
  int64_t content_length = -1;
  while (std::getline(hs, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    size_t c = line.find(':');
    if (c == std::string::npos) continue;
    std::string k = line.substr(0, c), v = line.substr(c + 1);
    v.erase(0, v.find_first_not_of(" \t"));
    std::string lk = k;
    for (auto &ch : lk) ch = char(std::tolower((unsigned char)ch));
    if (lk == "transfer-encoding" && v.find("chunked") != std::string::npos) chunked = true;
    if (lk == "content-length") content_length = std::atoll(v.c_str());
    r.headers.push_back({lk, v});
  }
  std::string pending = buf.substr(hdr_end + 4);
  auto more = [&]() -> bool {
    ssize_t n = recv(fd, chunk, sizeof chunk, 0);
    if (n <= 0) return false;
    pending.append(chunk, size_t(n));
    return true;
  };
  try {
    if (chunked) {
      for (;;) {
        size_t nl;
        while ((nl = pending.find("\r\n")) == std::string::npos)
          if (!more()) throw Refused("truncated response from " + u.host);
        size_t len = std::strtoull(pending.substr(0, nl).c_str(), nullptr, 16);
        pending.erase(0, nl + 2);
        if (len == 0) break;
        while (pending.size() < len + 2)
          if (!more()) throw Refused("truncated response from " + u.host);
        sink(pending.data(), len);
        pending.erase(0, len + 2);
      }
    } else {
      int64_t got = 0;
      for (;;) {
        if (!pending.empty()) {
          got += int64_t(pending.size());
          sink(pending.data(), pending.size());
          pending.clear();
        }
        if (content_length >= 0 && got >= content_length) break;
        if (!more()) break;
      }
      if (content_length >= 0 && got != content_length) throw Refused("truncated response from " + u.host);
    }
  } catch (...) {
    close(fd);
    throw;
  }
  close(fd);
  return r;
}

std::pair<std::string, std::string> apple_image_request() {
  Url root;
  root.http = true;
  root.host = kRecoveryHost;
  root.path = "/";
  std::vector<std::string> base = {"User-Agent: InternetRecovery/1.0"};
  Response first = http(root, "GET", base, "", [](const char *, size_t) {});
  std::vector<std::string> sessions;
  for (const auto &h : first.headers) {
    if (h.first != "set-cookie") continue;
    std::string v = h.second;
    for (size_t pos = 0; pos < v.size();) {
      size_t e = v.find("; ", pos);
      std::string part = v.substr(pos, e == std::string::npos ? std::string::npos : e - pos);
      if (part.rfind("session=", 0) == 0) sessions.push_back(part);
      if (e == std::string::npos) break;
      pos = e + 2;
    }
  }
  if (sessions.size() != 1) throw Refused("Apple recovery service did not issue one session");
  std::string body = "cid=" + upper(random_hex(8)) + "\nsn=00000000000000000\nbid=" + kBoardId + "\nk=" +
                     upper(random_hex(32)) + "\nfg=" + upper(random_hex(32)) + "\nos=default";
  Url post = root;
  post.path = "/InstallationPayload/RecoveryImage";
  std::string reply;
  http(post, "POST", {base[0], "Cookie: " + sessions[0], "Content-Type: text/plain"}, body,
       [&](const char *d, size_t n) {
         reply.append(d, n);
         if (reply.size() > 16 * 1024) throw Refused("Apple recovery response exceeds the size budget");
       });
  std::map<std::string, std::string> info;
  std::istringstream in(reply);
  for (std::string line; std::getline(in, line);) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    size_t c = line.find(": ");
    if (c == std::string::npos) continue;
    std::string k = line.substr(0, c);
    if (info.count(k)) throw Refused("duplicate Apple recovery response field");
    info[k] = line.substr(c + 2);
  }
  std::string url = info["AU"], token = info["AT"];
  Url u = parse_url(url);
  bool space = false;
  for (unsigned char c : token) space = space || std::isspace(c);
  std::string path = u.path.substr(0, u.path.find('?'));
  if (info["AP"] != kProduct || !u.http || u.host != "oscdn.apple.com" || !ends_with(path, "/RecoveryImage/BaseSystem.dmg") ||
      token.empty() || space)
    throw Refused("Apple recovery response does not identify the selected image");
  return {url, token};
}

std::string download_image(const fs::path &target, const Profile &p, std::ostream &err) {
  auto [url, token] = apple_image_request();
  int out = open(target.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
  if (out < 0) throw Refused("cannot create " + target.string());
  dnix::Sha256 h;
  int64_t size = 0, next_report = 64 * 1024 * 1024;
  try {
    http(parse_url(url), "GET", {"User-Agent: InternetRecovery/1.0", "Cookie: AssetToken=" + token}, "",
         [&](const char *d, size_t n) {
           size += int64_t(n);
           if (size > p.image_bytes) throw Refused("download exceeds the pinned image size");
           h.update(d, n);
           if (write(out, d, n) != ssize_t(n)) throw Refused("cannot write the recovery image");
           if (size >= next_report) {
             err << "Apple recovery image: " << size / (1024 * 1024) << " of "
                 << (p.image_bytes + 1024 * 1024 - 1) / (1024 * 1024) << " MiB downloaded" << std::endl;
             next_report += 64 * 1024 * 1024;
           }
         });
  } catch (...) {
    close(out);
    throw;
  }
  close(out);
  if (size != p.image_bytes || dnix::hex(h.finish()) != p.image_sha256)
    throw Refused("Apple download does not match the pinned recovery image");
  return url;
}

// ---------------------------------------------------------------- stage output

void json_escape(std::ostream &o, const std::string &s) {
  o << '"';
  for (size_t i = 0; i < s.size();) {
    unsigned char c = s[i];
    uint32_t cp = c;
    size_t len = 1;
    if (c >= 0xf0 && i + 3 < s.size()) { cp = ((c & 7) << 18) | ((s[i + 1] & 0x3f) << 12) | ((s[i + 2] & 0x3f) << 6) | (s[i + 3] & 0x3f); len = 4; }
    else if (c >= 0xe0 && i + 2 < s.size()) { cp = ((c & 15) << 12) | ((s[i + 1] & 0x3f) << 6) | (s[i + 2] & 0x3f); len = 3; }
    else if (c >= 0xc0 && i + 1 < s.size()) { cp = ((c & 31) << 6) | (s[i + 1] & 0x3f); len = 2; }
    i += len;
    char b[16];
    if (cp == '"') o << "\\\"";
    else if (cp == '\\') o << "\\\\";
    else if (cp == '\n') o << "\\n";
    else if (cp == '\r') o << "\\r";
    else if (cp == '\t') o << "\\t";
    else if (cp < 0x20 || cp >= 0x7f) {
      if (cp >= 0x10000) {
        cp -= 0x10000;
        std::snprintf(b, sizeof b, "\\u%04x\\u%04x", 0xd800 + (cp >> 10), 0xdc00 + (cp & 0x3ff));
      } else {
        std::snprintf(b, sizeof b, "\\u%04x", cp);
      }
      o << b;
    } else o << char(cp);
  }
  o << '"';
}

struct TempDir {
  fs::path path;
  explicit TempDir(const char *prefix) {
    const char *t = std::getenv("TMPDIR");
    std::string tmpl = std::string(t && *t ? t : "/tmp") + "/" + prefix + "XXXXXX";
    std::vector<char> b(tmpl.begin(), tmpl.end());
    b.push_back(0);
    if (!mkdtemp(b.data())) throw Refused("cannot create a temporary directory");
    path = b.data();
  }
  ~TempDir() { std::error_code ec; fs::remove_all(path, ec); }
};

Payloads read_verified_files(const fs::path &dir, const Profile &p, std::ostream &out) {
  verify_files(dir, p.model, p, out);
  Payloads r;
  for (const auto &f : p.files) {
    int fd = open((dir / f.dest).c_str(), O_RDONLY | O_NOFOLLOW);
    if (fd < 0) throw Refused("invalid firmware file: " + f.dest);
    struct stat st;
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) { close(fd); throw Refused("invalid firmware file: " + f.dest); }
    std::string data(size_t(f.size) + 1, '\0');
    ssize_t n = read(fd, data.data(), data.size());
    close(fd);
    data.resize(n < 0 ? 0 : size_t(n));
    if (int64_t(data.size()) != f.size || sha_hex(data) != f.sha256) throw Refused("firmware hash changed: " + f.dest);
    r.push_back({f.dest, data});
  }
  return r;
}

void import_firmware(const Args &a, const Profile &p, std::ostream &out, std::ostream &err) {
  check_model(a.model, p);
  if (fs::exists(fs::symlink_status(a.destination))) throw Refused("use a fresh destination directory");
  umask(077);
  Imported im;
  if (a.source == Args::Files) {
    im.payloads = read_verified_files(a.path, p, out);
    im.source = "operator-supplied pre-extracted files matching the pinned board hashes";
    im.kind = "verified-files";
  } else {
    int64_t need = (a.source == Args::InternalDisk ? p.internal_image_limit : p.image_bytes) + 64 * 1024 * 1024;
    const char *t = std::getenv("TMPDIR");
    struct statvfs sv;
    if (statvfs(t && *t ? t : "/tmp", &sv) == 0 && int64_t(sv.f_bavail) * int64_t(sv.f_frsize) < need)
      throw Refused("the live temporary filesystem needs at least " + std::to_string((need + 1024 * 1024 - 1) / (1024 * 1024)) +
                    " MiB free");
    TempDir tmp("daemonarchy-apple-recovery-");
    fs::path image = tmp.path / "BaseSystem.dmg";
    if (a.source == Args::Download) {
      im.source = download_image(image, p, err);
      im.kind = "apple-download";
      im.payloads = extract(image, p.firmware_root, p);
    } else if (a.source == Args::InternalDisk) {
      im = import_internal(a.path, tmp.path, p);
    } else {
      snapshot_image(a.path, image, p);
      im.source = "operator-supplied verified recovery image";
      im.kind = "recovery-image";
      im.payloads = extract(image, p.firmware_root, p);
    }
  }
  if (mkdir(a.destination.c_str(), 0700) != 0) throw Refused("cannot create " + a.destination.string());
  try {
    for (const auto &[name, data] : im.payloads) {
      fs::path path = a.destination / name;
      std::ofstream(path, std::ios::binary) << data;
      chmod(path.c_str(), 0444);
    }
    std::ostringstream j;
    j << "{\n  \"apple_subsystem\": \"106b:07bf\",\n  \"files\": {\n";
    std::vector<std::pair<std::string, std::string>> sorted;
    for (const auto &[name, data] : im.payloads) sorted.push_back({name, sha_hex(data)});
    std::sort(sorted.begin(), sorted.end());
    for (size_t i = 0; i < sorted.size(); i++)
      j << "    \"" << sorted[i].first << "\": \"" << sorted[i].second << "\"" << (i + 1 < sorted.size() ? "," : "") << "\n";
    j << "  },\n  \"model\": \"" << a.model << "\",\n  \"pci_device\": \"14e4:4464\",\n  \"recovery_image_sha256\": \""
      << p.image_sha256 << "\",\n  \"schema\": \"daemonarchy/apple-recovery-firmware@1\",\n  \"source\": ";
    json_escape(j, im.source);
    j << ",\n";
    if (im.has_pinned) j << "  \"source_image_pinned\": " << (im.pinned ? "true" : "false") << ",\n";
    if (im.has_observed) j << "  \"source_image_sha256\": \"" << im.observed << "\",\n";
    j << "  \"source_kind\": \"" << im.kind << "\"\n}\n";
    std::ofstream(a.destination / "provenance.json") << j.str();
  } catch (...) {
    std::error_code ec;
    fs::remove_all(a.destination, ec);
    throw;
  }
  out << "Imported four verified BCM4364 B3 firmware files into " << a.destination.string() << "\n";
}

}  // namespace

void read_only_device(const fs::path &device) {
  const std::string s = device.string();
  if (!device.is_absolute() || s.rfind("/dev/", 0) != 0 || s.size() == 5)
    throw Refused("internal disk must be a device node under /dev");
  struct stat st;
  if (is_link(device) || stat(device.c_str(), &st) != 0 || !S_ISCHR(st.st_mode))
    throw Refused("internal disk must be a character device, not a file or symlink");
  int fd = open(device.c_str(), O_RDONLY);
  if (fd < 0) throw Refused("cannot open " + s + " read-only");
  close(fd);
}

void verify_files(const fs::path &dir, const std::string &model, const Profile &p, std::ostream &out) {
  check_model(model, p);
  if (is_link(dir) || !fs::is_directory(dir)) throw Refused("firmware directory must be a real directory");
  for (const auto &f : p.files) {
    fs::path path = dir / f.dest;
    struct stat st;
    if (is_link(path) || stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode) || int64_t(st.st_size) != f.size)
      throw Refused("invalid firmware file: " + f.dest);
    std::ifstream in(path, std::ios::binary);
    std::string data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (sha_hex(data) != f.sha256) throw Refused("firmware hash changed: " + f.dest);
  }
  out << "Verified four BCM4364 B3 firmware files in " << dir.string() << "\n";
}

void verify_stage(const fs::path &dir, const std::string &model, const Profile &p, std::ostream &out) {
  struct stat st;
  if (is_link(dir) || stat(dir.c_str(), &st) != 0 || !S_ISDIR(st.st_mode) || st.st_uid != geteuid() ||
      (st.st_mode & 07777) != 0700)
    throw Refused("firmware stage must be an owned private directory");
  verify_files(dir, model, p, out);
  std::set<std::string> expected = {"provenance.json"}, seen;
  for (const auto &f : p.files) expected.insert(f.dest);
  for (const auto &e : fs::directory_iterator(dir)) seen.insert(e.path().filename().string());
  if (seen != expected) throw Refused("firmware stage has missing or unexpected files");
  fs::path manifest = dir / "provenance.json";
  struct stat ms;
  if (is_link(manifest) || stat(manifest.c_str(), &ms) != 0 || !S_ISREG(ms.st_mode) || ms.st_size > 16384)
    throw Refused("invalid firmware provenance record");
  std::ifstream in(manifest);
  std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  const std::string bad = "firmware provenance does not match the selected board";
  dnix::Json rec;
  try {
    rec = dnix::Json::parse(text);
  } catch (const dnix::Error &e) {
    throw Refused(std::string("invalid firmware provenance record: ") + e.what());
  }
  auto str = [&](const char *k, const std::string &want) {
    const dnix::Json *v = rec.find(k);
    return v && v->is(dnix::Json::String) && v->s == want;
  };
  if (!rec.is(dnix::Json::Object) || !str("schema", "daemonarchy/apple-recovery-firmware@1") || !str("model", model) ||
      !str("pci_device", "14e4:4464") || !str("apple_subsystem", "106b:07bf") ||
      !str("recovery_image_sha256", p.image_sha256))
    throw Refused(bad);
  const dnix::Json *files = rec.find("files");
  if (!files || !files->is(dnix::Json::Object) || files->o.size() != p.files.size()) throw Refused(bad);
  for (const auto &f : p.files) {
    const dnix::Json *h = files->find(f.dest);
    if (!h || !h->is(dnix::Json::String) || h->s != f.sha256) throw Refused(bad);
  }
  const dnix::Json *src = rec.find("source");
  if (!src || !src->is(dnix::Json::String) || src->s.empty() || src->s.size() > 4096) throw Refused(bad);
  if (const dnix::Json *k = rec.find("source_kind")) {
    bool ok = k->is(dnix::Json::String) &&
              std::find_if(std::begin(kSourceKinds), std::end(kSourceKinds), [&](const char *s) { return k->s == s; }) !=
                  std::end(kSourceKinds);
    if (!ok) throw Refused(bad);
  }
  if (const dnix::Json *h = rec.find("source_image_sha256")) {
    if (!h->is(dnix::Json::String) || h->s.size() != 64 || h->s.find_first_not_of("0123456789abcdef") != std::string::npos)
      throw Refused(bad);
  }
  if (const dnix::Json *b = rec.find("source_image_pinned"))
    if (!b->is(dnix::Json::Bool)) throw Refused(bad);
}

bool parse_args(int argc, char **argv, Args *a, std::ostream &err) {
  bool model = false, dest = false;
  auto usage = [&](const std::string &why) {
    err << "usage: import-apple-bcm4364-firmware (--image PATH | --download | --internal-disk PATH | --files DIR |\n"
           "       --verify-stage | --verify-files) --model MODEL --destination DIR\n"
        << "error: " << why << "\n";
    return false;
  };
  auto set = [&](Args::Source s, const char *flag) {
    if (a->source != Args::None) return false;
    (void)flag;
    a->source = s;
    return true;
  };
  for (int i = 1; i < argc; i++) {
    std::string f = argv[i];
    auto value = [&](std::string *out) {
      if (i + 1 >= argc) return false;
      *out = argv[++i];
      return true;
    };
    std::string v;
    bool ok = true;
    if (f == "--image") ok = value(&v) && set(Args::Image, "--image"), a->path = v;
    else if (f == "--internal-disk") ok = value(&v) && set(Args::InternalDisk, f.c_str()), a->path = v;
    else if (f == "--files") ok = value(&v) && set(Args::Files, f.c_str()), a->path = v;
    else if (f == "--download") ok = set(Args::Download, f.c_str());
    else if (f == "--verify-stage") ok = set(Args::VerifyStage, f.c_str());
    else if (f == "--verify-files") ok = set(Args::VerifyFiles, f.c_str());
    else if (f == "--model") { ok = value(&a->model); model = true; }
    else if (f == "--destination") { ok = value(&v); a->destination = v; dest = true; }
    else return usage("unrecognized argument " + f);
    if (!ok) return usage("bad or conflicting argument " + f + " (the sources are mutually exclusive)");
  }
  if (a->source == Args::None) return usage("one source is required");
  if (!model || !dest) return usage("--model and --destination are required");
  return true;
}

int run(const Args &a, const Profile &p, std::ostream &out, std::ostream &err) {
  try {
    if (a.source == Args::VerifyStage) verify_stage(a.destination, a.model, p, out);
    else if (a.source == Args::VerifyFiles) verify_files(a.destination, a.model, p, out);
    else import_firmware(a, p, out, err);
  } catch (const std::exception &e) {
    err << "Apple firmware import refused: " << e.what() << "\n";
    return 1;
  }
  return 0;
}

}  // namespace applefw
