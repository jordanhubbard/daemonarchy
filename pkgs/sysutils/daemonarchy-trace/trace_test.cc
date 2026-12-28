// trace_test: the trace writer's lines, the sampler's parsers and the diagnostics files.
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "trace.h"

namespace fs = std::filesystem;
using namespace dtrace;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { failures++; fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); } } while (0)

static std::string slurp(const std::string &p) { std::ifstream f(p, std::ios::binary); std::stringstream b; b << f.rdbuf(); return b.str(); }
static bool has(const std::string &h, const std::string &n) { return h.find(n) != std::string::npos; }
static std::vector<std::string> lines(const std::string &t) { std::vector<std::string> o; std::istringstream in(t); std::string l; while (std::getline(in, l)) o.push_back(l); return o; }

int main() {
  char tmpl[] = "/tmp/dtrace_test.XXXXXX";
  std::string dir = mkdtemp(tmpl);

  // strings and keys
  CHECK(json_string("a\"b\\c\n\x01\xc3\xa9") == "\"a\\\"b\\\\c  ??\"");
  CHECK(json_string(std::string(500, 'x')).size() == 302);
  CHECK(valid_key("dur_us") && !valid_key("Dur") && !valid_key("a-b") && !valid_key(""));
  CHECK(valid_label("ada0p3") && !valid_label("0ad") && !valid_label("a b") && !valid_label("../x"));
  CHECK(format_event(1500, 1000, "x", "disk", "", {Field::i("n", 7), Field::s("name", "a\"b"), Field::i("Bad", 1)}) ==
        "{\"t_us\":1500,\"since_start_us\":500,\"event\":\"x\",\"phase\":\"disk\",\"n\":7,\"name\":\"a\\\"b\"}");
  CHECK(has(format_event(1, 0, "x", "none", "src", {}), "\"source\":\"src\""));

  // a run: start, phases with durations, an operation, the exit
  Trace disabled;
  disabled.phase("x"); disabled.finish(0);   // nothing happens, nothing crashes
  Trace t;
  std::string path = dir + "/t.jsonl";
  CHECK(t.open(path));
  t.phase("disk");
  t.begin("gpart-create");
  t.end("gpart-create", 0);
  t.end("never-begun", 0);
  t.phase("install");
  t.finish(1);
  auto l = lines(slurp(path));
  CHECK(l.size() == 8);
  CHECK(has(l[0], "\"event\":\"trace_start\"") && has(l[0], SCHEMA));
  CHECK(has(l[1], "\"event\":\"phase_begin\"") && has(l[1], "\"name\":\"disk\""));
  CHECK(has(l[3], "\"event\":\"op_end\"") && has(l[3], "\"op\":\"gpart-create\"") && has(l[3], "\"dur_us\":"));
  CHECK(has(l[4], "\"event\":\"phase_end\"") && has(l[4], "\"name\":\"disk\""));
  CHECK(has(l[7], "\"event\":\"exit\"") && has(l[7], "\"status\":1"));
  struct stat st;
  CHECK(stat(path.c_str(), &st) == 0 && (st.st_mode & 0777) == 0600);
  // a second writer on the same file (the sampler) appends, whole lines
  Trace s2;
  CHECK(s2.attach(path, t.start_us()));
  s2.event("net_sample", {Field::s("name", "em0")}, "install-trace-sampler");
  CHECK(lines(slurp(path)).size() == 9 && has(lines(slurp(path))[8], "install-trace-sampler"));
  // from_env
  setenv("DAEMONARCHY_TRACE_FILE", path.c_str(), 1);
  setenv("DAEMONARCHY_TRACE_START_US", "42", 1);
  Trace e = Trace::from_env();
  CHECK(e.enabled() && e.start_us() == 42);
  unsetenv("DAEMONARCHY_TRACE_FILE");
  CHECK(!Trace::from_env().enabled());
  CHECK(!Trace().attach("/nonexistent/x", 0));
  // a path that cannot be written disables the trace
  Trace bad;
  CHECK(!bad.open("/nonexistent/dir/t.jsonl") && !bad.enabled());

  // diagnostics: nothing is created before the target is mounted
  std::string target = dir + "/target";
  fs::create_directories(target);
  Diagnostics d;
  CHECK(!d.begin(target) && !fs::exists(target + "/var"));
  fs::create_directories(target + "/var");
  CHECK(d.begin(target));
  std::string dd = target + "/var/db/daemonarchy/install";
  CHECK(slurp(dd + "/status") == "in-progress\n" && slurp(dd + "/phase") == "base\n" && fs::exists(dd + "/started-utc"));
  d.phase("install", false);
  d.phase("../evil", false);
  CHECK(slurp(dd + "/phase") == "install\n");
  d.result("failed", 1);
  CHECK(slurp(dd + "/status") == "failed\n" && slurp(dd + "/exit-code") == "1\n" && fs::exists(dd + "/updated-utc"));
  CHECK(d.begin(target) && !fs::exists(dd + "/exit-code"));   // a retry starts the record again

  // the sampler's parsers
  auto nets = parse_netstat(
      "Name    Mtu Network       Address              Ipkts Ierrs Idrop     Ibytes    Opkts Oerrs     Obytes  Coll\n"
      "em0    1500 <Link#1>      52:54:00:12:34:56     1000     2     0    1500000      800     1     900000     0\n"
      "em0    1500 192.168.1.0/24 192.168.1.5           1000     -     -    1500000      800     -     900000     -\n"
      "lo0   16384 <Link#2>                              10     0     0        800       10     0        800     0\n"
      "wlan0*  1500 <Link#3>      aa:bb:cc:dd:ee:ff       5     0     0        500        6     0        600     0\n");
  CHECK(nets.size() == 2 && nets[0].name == "em0" && nets[0].ibytes == 1500000 && nets[0].obytes == 900000 && nets[0].ierrs == 2 && nets[0].oerrs == 1);
  CHECK(nets[1].name == "wlan0" && nets[1].ipkts == 5 && nets[1].opkts == 6);
  auto disks = parse_iostat(
      "                        extended device statistics\n"
      "device     r/i   w/i    kr/i    kw/i  qlen  tsvc_t/i   sb/i\n"
      "ada0      100    50    2000    1000     1     0.123   0.456\n"
      "pass0       0     0       0       0     0     0.000   0.000\n"
      "cd0         1     0       2       0     0     1.000   0.001\n");
  CHECK(disks.size() == 2 && disks[0].name == "ada0" && disks[0].reads == 100 && disks[0].write_kib == 1000 && disks[0].svc_s == 0.123 && disks[1].name == "cd0");
  Fields f;
  CHECK(parse_devd("+ue0 at uhub0", f) && f.size() == 2 && f[0].str == "attach" && f[1].str == "ue0");
  CHECK(parse_devd("-da0 at umass-sim0", f) && f[0].str == "detach");
  CHECK(parse_devd("!system=IFNET subsystem=em0 type=LINK_UP evil=x cdev=ada0\n", f) && f.size() == 5 && f[0].str == "notify" && f[1].key == "system");
  CHECK(!parse_devd("?nomatch at x", f) && !parse_devd("", f) && !parse_devd("!nothing useful", f));
  auto pc = cpu_percent({100, 0, 50, 5, 845}, {200, 0, 100, 10, 890});
  CHECK(pc.size() == 5 && pc[0].first == "user" && pc[0].second == 50.0 && pc[2].second == 25.0 && pc[4].first == "idle" && pc[4].second == 22.5);
  CHECK(cpu_percent({1, 2}, {1, 2}).empty());
  CHECK(start_sampler_child(dir + "/t.jsonl", 1) == 0 || getenv("DAEMONARCHY_TRACE_BIN") == nullptr);   // the binary is not installed here

  fs::remove_all(dir);
  if (failures) { fprintf(stderr, "%d checks failed\n", failures); return 1; }
  puts("trace_test: ok");
  return 0;
}
