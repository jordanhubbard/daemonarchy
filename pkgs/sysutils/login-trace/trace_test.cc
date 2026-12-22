// Parsing, milestones, deltas and rotation. Carried over from tests/login-trace.py.
#include <cstdio>
#include <cstdlib>
#include <fstream>

#include "trace.h"

using namespace logintrace;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static const int SDDM = 219, USER = 1001;

static Proc row(const std::string &comm, int uid, std::string args = "") {
  Proc p;
  p.pid = 100;
  p.ppid = 1;
  p.uid = uid;
  p.comm = comm;
  p.args = args.empty() ? comm : args;
  return p;
}

static bool has(const std::string &s, const std::string &n) { return s.find(n) != std::string::npos; }

int main() {
  auto rows = parse_ps("  PID  PPID  UID COMMAND         COMMAND\n"
                       "  6425     1   219 Hyprland        /usr/local/bin/Hyprland --watchdog-fd 4\n"
                       "  7065  7061  1001 Hyprland        Hyprland --watchdog-fd 4\n"
                       "garbage line\n"
                       "     1     0     0 init            /sbin/init\n");
  CHECK(rows.size() == 3 && rows[0].uid == 219 && rows[2].comm == "init");
  CHECK(rows[1].args == "Hyprland --watchdog-fd 4");

  {  // greeter and user sessions are told apart
    Recorder rec(SDDM);
    rec.observe({row("sddm", 0), row("Hyprland", SDDM),
                 row("sddm-helper", 0, "sddm-helper --socket /x --id 0 --start start-hyprland --user sddm --greeter")}, 1000000);
    CHECK(rec.has("sddm") && rec.has("greeter_compositor") && rec.has("greeter_ready") && !rec.has("user_compositor"));
    rec.observe({row("sddm-helper", 0, "sddm-helper --socket /x --id 1 --start uwsm start --user jkh")}, 2000000);
    CHECK(rec.at("login") == 2000000);
  }
  {  // a full login gives deltas from the login in milliseconds
    Recorder rec(SDDM);
    rec.mark("boot", 0);
    rec.observe({row("sddm-helper", 0, "sddm-helper --id 1 --start uwsm start --user jkh")}, 10000000);
    rec.observe({row("ck-launch-sessi", USER, "ck-launch-session -- /usr/local/libexec/omarchy/compat/uwsm start")}, 10100000);
    rec.observe({row("dbus-run-sessio", USER, "dbus-run-session -- uwsm start")}, 13000000);
    rec.observe({row("Hyprland", USER)}, 13050000);
    rec.observe({row("Hyprland", USER), row("quickshell", USER)}, 14000000, true);
    CHECK(!rec.done());
    rec.observe({row("Hyprland", USER), row("Xwayland", USER)}, 15000000);
    rec.observe({}, 20000000, false, true);
    CHECK(rec.done());
    std::string out = rec.record(0, true);
    CHECK(has(out, "\"schema\":\"daemonarchy/login-trace@1\""));
    CHECK(has(out, "\"complete\":true"));
    CHECK(has(out, "\"ck_launch_session\":100"));
    CHECK(has(out, "\"dbus_run_session\":3000"));
    CHECK(has(out, "\"user_compositor\":3050"));
    CHECK(has(out, "\"monitor_ready\":10000"));
    std::string since = out.substr(out.find("since_login_ms"));
    CHECK(!has(since, "\"login\"") && !has(since, "\"boot\""));
    CHECK(since.find("ck_launch_session") < since.find("dbus_run_session"));
    CHECK(since.find("dbus_run_session") < since.find("monitor_ready"));
  }
  {  // first sighting wins
    Recorder rec(SDDM);
    rec.observe({row("Hyprland", USER)}, 5);
    rec.observe({row("Hyprland", USER)}, 9);
    CHECK(rec.at("user_compositor") == 5);
  }
  {  // the sddm user is never a user session
    Recorder rec(SDDM);
    rec.observe({row("quickshell", SDDM), row("Xwayland", SDDM)}, 1);
    CHECK(!rec.has("quickshell") && !rec.has("xwayland"));
  }
  {  // no command line reaches the record
    Recorder rec(SDDM);
    rec.observe({row("sddm-helper", 0, "sddm-helper --start uwsm --user jkh secret-token-12345")}, 1);
    CHECK(!has(rec.record(0, false), "secret-token"));
  }
  {  // records append and the file is bounded
    std::string path = std::string(std::getenv("TEST_TMPDIR") ? std::getenv("TEST_TMPDIR") : "/tmp") + "/login_trace_test.jsonl";
    std::remove(path.c_str());
    for (int i = 0; i < kKeepLines + 25; i++) write_record("{\"n\":" + std::to_string(i) + "}", path);
    std::ifstream in(path);
    int n = 0;
    std::string l, last;
    while (std::getline(in, l)) { n++; last = l; }
    CHECK(n == kKeepLines);
    CHECK(last == "{\"n\":" + std::to_string(kKeepLines + 24) + "}");
    std::remove(path.c_str());
  }
  return failures ? 1 : 0;
}
