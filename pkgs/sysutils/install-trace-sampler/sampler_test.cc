// Parsers on real FreeBSD output, deltas only for what moved. Carried over from tests/install-trace.py SamplerTests.
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

#include "sampler.h"

using namespace sampler;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static const char *NETSTAT =
    "Name       Mtu Network         Address               Ipkts Ierrs Idrop       Ibytes     Opkts Oerrs       Obytes  Coll\n"
    "re0       1500 <Link#1>        7c:57:58:5e:fb:fe   3341004     0     0   3691348460  11158235     0  15070644355     0\n"
    "re0          - 10.11.100.0/23  10.11.101.233       1762763     -     -   1756916750  10524949     -  14880774384     -\n"
    "lo0      65535 <Link#2>        lo0                    1751     0     0       786529      1719     0       779329     0\n"
    "wlan0*    1500 <Link#3>        aa:bb:cc:dd:ee:ff      10     1     0         2048        20     2          4096     0\n";
static const char *IOSTAT =
    "                        extended device statistics\n"
    "device           r/i         w/i         kr/i         kw/i qlen   tsvc_t/i      sb/i\n"
    "nda0           368.0         0.0       7985.5          0.0    0        0.0       0.0\n"
    "ada0       3483396.0    628931.0   95857793.5  104457180.5    0    29001.1   10990.8\n"
    "pass0            0.0         0.0          0.0          0.0    0        0.0       0.0\n";

int main() {
  Table nets = parse_netstat(NETSTAT);
  CHECK(nets.size() == 2 && nets.count("re0") && nets.count("wlan0"));
  CHECK(nets["re0"].get("ibytes") == 3691348460LL);
  CHECK(nets["re0"].get("obytes") == 15070644355LL);
  CHECK(nets["wlan0"].get("oerrs") == 2);

  Table disks = parse_iostat(IOSTAT);
  CHECK(disks.size() == 2 && disks.count("ada0") && disks.count("nda0"));
  CHECK(disks["ada0"].get("writes") == 628931);
  CHECK(disks["nda0"].get("read_kib") == 7985);

  auto a = parse_devd("+nda0 at pnpinfo vendor=0x1e0f handle=\\_SB_");
  CHECK(a && a->kind == "attach" && a->device == "nda0");
  auto d = parse_devd("-ugen0.3 at port=2");
  CHECK(d && d->kind == "detach" && d->device == "ugen0.3");
  auto n = parse_devd("!system=IFNET subsystem=re0 type=LINK_UP ssid=Secret");
  CHECK(n && n->kind == "notify" && n->keys.size() == 3 && n->keys[2].second == "LINK_UP");
  CHECK(!parse_devd("?something odd"));

  auto cpu = cpu_percent({0, 0, 0, 0, 0}, {10, 0, 10, 0, 80});
  CHECK(cpu.size() == 5 && cpu[4].first == "idle" && cpu[4].second == 80.0);

  std::string path = std::string(std::getenv("TEST_TMPDIR") ? std::getenv("TEST_TMPDIR") : "/tmp") + "/sampler_test.trace";
  std::remove(path.c_str());
  int64_t tick = 0;
  Trace trace(path, 0, [&] { return tick += 1000; });
  Table before, after;
  Row b1, b2, a1, a2;
  b1.ints = {{"ibytes", 1}, {"obytes", 1}};
  b2.ints = {{"ibytes", 5}, {"obytes", 5}};
  a1.ints = {{"ibytes", 101}, {"obytes", 1}};
  a2 = b2;
  before = {{"a", b1}, {"b", b2}};
  after = {{"a", a1}, {"b", a2}};
  diff_rows(trace, "net_sample", after, before, 500, {"ibytes", "obytes"});
  std::ifstream in(path);
  std::stringstream ss;
  ss << in.rdbuf();
  std::string text = ss.str();
  CHECK(text.find("\"name\":\"a\"") != std::string::npos);
  CHECK(text.find("\"name\":\"b\"") == std::string::npos);
  CHECK(text.find("\"d_ibytes\":100") != std::string::npos);
  CHECK(text.find("\"source\":\"install-trace-sampler\"") != std::string::npos);
  CHECK(text.find("7c:57") == std::string::npos);
  std::remove(path.c_str());
  return failures ? 1 : 0;
}
