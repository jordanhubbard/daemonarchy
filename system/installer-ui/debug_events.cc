// debug-events: passive devd broadcast capture; no daemon replacement or event consumption.
// usage: debug-events STATE GENERATION DIRECTORY PARENT_PID [SOCKET]
// C++ port of debug-events.py: same log format (JSON lines with time, session, kind), the same 4 MiB rotation, and
// the same exit rules (the parent goes away, or the state's active flag or generation changes).
#include <fcntl.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>

static std::string g_state, g_generation, g_dir;
static pid_t g_parent;

static std::string read_trim(const std::string &path) {
  std::ifstream f(path, std::ios::binary);
  std::string s((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
  return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

static bool is_file(const std::string &p) { struct stat st; return stat(p.c_str(), &st) == 0 && S_ISREG(st.st_mode); }

static bool active() {
  if (getppid() != g_parent || !is_file(g_state + "/active")) return false;
  return read_trim(g_state + "/generation") == g_generation;
}

// JSON string as Python's json.dumps writes it (ensure_ascii), decoding UTF-8 with replacement characters.
static std::string jstr(const std::string &s) {
  std::string o = "\"";
  char b[16];
  auto u = [&](unsigned cp) {
    if (cp >= 0x10000) {
      cp -= 0x10000;
      snprintf(b, sizeof b, "\\u%04x\\u%04x", 0xD800 + (cp >> 10), 0xDC00 + (cp & 0x3FF));
    } else snprintf(b, sizeof b, "\\u%04x", cp);
    o += b;
  };
  for (size_t i = 0; i < s.size();) {
    unsigned char c = s[i];
    if (c < 0x80) {
      if (c == '"') o += "\\\"";
      else if (c == '\\') o += "\\\\";
      else if (c == '\n') o += "\\n";
      else if (c == '\r') o += "\\r";
      else if (c == '\t') o += "\\t";
      else if (c == '\b') o += "\\b";
      else if (c == '\f') o += "\\f";
      else if (c < 0x20 || c == 0x7f) { if (c == 0x7f) o += (char)c; else u(c); }
      else o += (char)c;
      i++;
      continue;
    }
    int len = c >= 0xF0 && c < 0xF8 ? 4 : c >= 0xE0 ? 3 : c >= 0xC2 && c < 0xE0 ? 2 : 0;
    unsigned cp = len == 4 ? c & 7 : len == 3 ? c & 15 : c & 31;
    bool ok = len > 0 && i + (size_t)len <= s.size();
    for (int k = 1; ok && k < len; k++) {
      unsigned char d = s[i + (size_t)k];
      if ((d & 0xC0) != 0x80) ok = false; else cp = (cp << 6) | (d & 0x3F);
    }
    if (ok && ((len == 3 && (cp < 0x800 || (cp >= 0xD800 && cp < 0xE000))) || (len == 4 && (cp < 0x10000 || cp > 0x10FFFF)))) ok = false;
    if (ok) { u(cp); i += (size_t)len; } else { u(0xFFFD); i++; }
  }
  return o + "\"";
}

static std::string now_iso() {
  timeval tv;
  gettimeofday(&tv, nullptr);
  struct tm t;
  gmtime_r(&tv.tv_sec, &t);
  char b[64];
  strftime(b, sizeof b, "%Y-%m-%dT%H:%M:%S", &t);
  char frac[16];
  snprintf(frac, sizeof frac, ".%06ld", (long)tv.tv_usec);
  return std::string(b) + (tv.tv_usec ? frac : "") + "+00:00";
}

static void record(const std::string &kind, const std::string &extra_key = "", const std::string &extra_value = "") {
  std::string row = "{\"time\": " + jstr(now_iso()) + ", \"session\": " + jstr(g_generation) + ", \"kind\": " + jstr(kind);
  if (!extra_key.empty()) row += ", " + jstr(extra_key) + ": " + jstr(extra_value);
  row += "}\n";
  std::string path = g_dir + "/events.log", previous = g_dir + "/events.previous.log";
  struct stat st;
  if (stat(path.c_str(), &st) == 0 && st.st_size + (off_t)row.size() > 4 * 1024 * 1024) rename(path.c_str(), previous.c_str());
  int fd = open(path.c_str(), O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC, 0600);
  if (fd >= 0) { ssize_t w = write(fd, row.data(), row.size()); (void)w; close(fd); }
}

static std::string errtext(int e) { return "[Errno " + std::to_string(e) + "] " + strerror(e); }

int main(int argc, char **argv) {
  if (argc < 5) { fprintf(stderr, "usage: debug-events STATE GENERATION DIRECTORY PARENT [SOCKET]\n"); return 2; }
  g_state = argv[1]; g_generation = argv[2]; g_dir = argv[3]; g_parent = (pid_t)atoi(argv[4]);
  std::string socket_path = argc > 5 ? argv[5] : "/var/run/devd.seqpacket.pipe";
  umask(077);
  for (const char *n : {"/events.log", "/events.previous.log", "/events.lock"}) {
    struct stat st;
    if (lstat((g_dir + n).c_str(), &st) == 0 && S_ISLNK(st.st_mode)) { fprintf(stderr, "Refusing symlinked event log\n"); return 1; }
  }
  int lock = open((g_dir + "/events.lock").c_str(), O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC, 0600);
  if (lock < 0) return 1;
  // A previous collector's child notices parent exit within one second.
  struct timeval t0;
  gettimeofday(&t0, nullptr);
  for (;;) {
    if (flock(lock, LOCK_EX | LOCK_NB) == 0) break;
    timeval t1;
    gettimeofday(&t1, nullptr);
    if (t1.tv_sec - t0.tv_sec >= 4) { fprintf(stderr, "Another event reader is still active\n"); return 1; }
    usleep(100000);
  }
  while (active()) {
    int c = socket(AF_UNIX, SOCK_SEQPACKET, 0);
    if (c >= 0) {
      timeval tv{1, 0};
      setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
      sockaddr_un a{};
      a.sun_family = AF_UNIX;
      strncpy(a.sun_path, socket_path.c_str(), sizeof a.sun_path - 1);
      if (connect(c, (sockaddr *)&a, sizeof a) != 0) record("devd-unavailable", "reason", errtext(errno));
      else {
        record("devd-connected");
        std::string buf(65536, '\0');
        while (active()) {
          ssize_t n = recv(c, buf.data(), buf.size(), 0);
          if (n < 0) { if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) continue; record("devd-unavailable", "reason", errtext(errno)); break; }
          if (n == 0) { record("devd-disconnected"); break; }
          record("devd-event", "message", std::string(buf.data(), (size_t)n));
        }
      }
      close(c);
    } else record("devd-unavailable", "reason", errtext(errno));
    // A restarted devd can be reattached without restarting pairing.
    for (int i = 0; i < 5; i++) {
      if (!active()) return 0;
      sleep(1);
    }
  }
  return 0;
}
