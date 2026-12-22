// SPDX-License-Identifier: BSD-2-Clause
#include <iostream>

#include "views.hpp"

using namespace daeext;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { ++failures; std::cerr << "FAIL line " << __LINE__ << ": " #c "\n"; } } while (0)

int main() {
  // control sequences are removed and unprintable characters blanked
  CHECK(clean_text("\x1b[31mred\x1b[0m \x1b]0;title\x07ok") == "red ok");
  CHECK(clean_text("a\x01" "b\tc") == "a b\tc");
  CHECK(clean_text(std::string(500, 'x')).size() == 300);
  CHECK(clean_text(std::string(500, 'x'), 30).size() == 30);
  // redaction hides MAC, IPv4 and IPv6 addresses but not clock times
  CHECK(clean_text("link 00:1a:2B:3c:4d:5e up", 300, true) == "link xxxxxxxxxxxxxxxxx up");
  CHECK(clean_text("inet 192.168.1.20/24", 300, true) == "inet xxxxxxxxxxxx/24");
  CHECK(clean_text("inet6 fe80::1%em0 end", 300, true) == "inet6 xxxxxxxxxxx end");
  CHECK(clean_text("at 00:01:02 now", 300, true) == "at 00:01:02 now");
  CHECK(clean_text("192.168.1.20", 300, false) == "192.168.1.20");
  // the diagnostics list is the documented one and the snapshot is read-only text
  CHECK(diagnostics_list().size() == 7 && diagnostics_list()[0].limit == 13 && diagnostics_list().back().limit == -15);
  auto rows = snapshot("Diagnostics test");
  CHECK(rows.size() > 14 && rows[0] == "Diagnostics test" && rows[2].rfind("== Processes using the most CPU: ps", 0) == 0);
  // the window menu cannot close windows: only select-window entries
  auto args = window_menu_args("0\tprogress\t1\n1\tlog\t0\n12\tshell\t0\nx\tbad\t0\n");
  CHECK(args.size() == 3 + 9);
  CHECK(args[3] == "0:progress*" && args[4] == "0" && args[5] == "select-window -t :=0");
  CHECK(args[6] == "1:log" && args[7] == "1");
  CHECK(args[9] == "12:shell" && args[10] == "" && args[11] == "select-window -t :=12");
  for (size_t i = 5; i < args.size(); i += 3) CHECK(args[i].rfind("select-window", 0) == 0);
  std::cout << (failures ? "FAILED\n" : "views_test: all passed\n");
  return failures ? 1 : 0;
}
