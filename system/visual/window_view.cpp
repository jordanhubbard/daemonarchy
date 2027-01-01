// SPDX-License-Identifier: BSD-2-Clause
// daemonarchy-window-view SOCKET WINDOW_ID : what runs inside an extension's extra tmux window. Started only by
// windows.TmuxBackend. It connects to the host's private unix socket, draws the frames the host sends (already validated by
// the host) and reports back the window's size and the actions the user presses. It holds nothing of the extension's and
// cannot change anything but its own display. It exits when the host closes the socket or the window is closed.
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <iostream>
#include <string>

#include "davisual.hpp"
#include "system/farmd-cpp/json.hpp"

using namespace davisual;
using farmd::Json;

static void draw(Screen& screen, const Json& rows, int width, int height) {
  Canvas canvas = screen.canvas(width, height);
  int y = 0;
  for (auto& row : rows.arr()) {
    if (y >= canvas.height) break;
    int n = 0;
    for (auto& run : row.arr()) {
      if (n++ >= 200 || !run.is_array() || run.arr().size() != 3 || !run.arr()[1].is_string()) continue;
      Style st;
      const Json& s = run.arr()[2];
      if (s.is_array() && s.arr().size() == 3) {
        for (int k = 0; k < 2; ++k) {
          const Json& c = s.arr()[k];
          if (c.is_array() && c.arr().size() == 3) (k == 0 ? st.fg : st.bg) = Color{static_cast<int>(c.arr()[0].as_int()), static_cast<int>(c.arr()[1].as_int()), static_cast<int>(c.arr()[2].as_int())};
        }
        st.bold = s.arr()[2].as_bool();
      }
      canvas.put(static_cast<int>(run.arr()[0].as_int()), y, run.arr()[1].as_string(), st);
    }
    ++y;
  }
  screen.present(canvas);
}

static bool send_all(int fd, const std::string& s) {
  size_t off = 0;
  while (off < s.size()) {
    ssize_t n = send(fd, s.data() + off, s.size() - off, 0);
    if (n < 0) { if (errno == EINTR) continue; return false; }
    off += static_cast<size_t>(n);
  }
  return true;
}

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  int conn = socket(AF_UNIX, SOCK_STREAM, 0);
  struct sockaddr_un addr;
  std::memset(&addr, 0, sizeof addr);
  addr.sun_family = AF_UNIX;
  if (std::strlen(argv[1]) >= sizeof addr.sun_path) return 2;
  std::strcpy(addr.sun_path, argv[1]);
  if (connect(conn, reinterpret_cast<sockaddr*>(&addr), sizeof addr) != 0) return 1;
  Capabilities caps = detect(1);
  Screen screen(std::cout, Colors(caps.depth));
  FdSource source(0);
  std::string inbox;
  Json rows = Json::array();
  std::pair<int, int> size{-1, -1};
  Raw raw(0);
  screen.enter();
  int rc = 0;
  for (;;) {
    auto now_size = terminal_size(1);
    if (now_size != size) {
      size = now_size;
      Json e = Json::object();
      e["e"] = "size"; e["c"] = size.first; e["r"] = size.second;
      if (!send_all(conn, e.dump() + "\n")) break;
      draw(screen, rows, size.first, size.second);
    }
    struct pollfd pf = {conn, POLLIN, 0};
    int r = poll(&pf, 1, 100);
    if (r > 0) {
      char buf[65536];
      ssize_t n = recv(conn, buf, sizeof buf, 0);
      if (n <= 0) break;
      inbox.append(buf, static_cast<size_t>(n));
      size_t nl;
      while ((nl = inbox.find('\n')) != std::string::npos) {
        std::string line = inbox.substr(0, nl);
        inbox.erase(0, nl + 1);
        Json msg;
        std::string err;
        if (!Json::parse(line, &msg, &err) || !msg.get("rows").is_array()) continue;
        rows = msg.get("rows");
        draw(screen, rows, size.first, size.second);
      }
      if (inbox.size() > (4u << 20)) inbox.clear();
    }
    auto actions = source.poll(0.0);
    if (!actions.empty()) {
      Json e = Json::object(), a = Json::array();
      for (auto& x : actions) a.push(x);
      e["e"] = "actions"; e["a"] = a;
      if (!send_all(conn, e.dump() + "\n")) break;
    }
    if (source.eof) break;
  }
  screen.leave();
  return rc;
}
