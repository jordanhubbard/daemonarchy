// daemonarchy-trace: the installation trace's sampler and helper.
//
//   daemonarchy-trace run [SECONDS]      append net_sample, disk_sample, cpu_sample and device_event lines to $DAEMONARCHY_TRACE_FILE until SIGTERM
//   daemonarchy-trace probe HOST...      append a net_probe line per host: DNS and TCP connect time to port 443
//   daemonarchy-trace event NAME [K=V]   append one event (a number value is written as a number); for rc(8) scripts and tests
//
// Only counters, device and interface names, host names and times are written: no addresses, network names, user data, credentials or command lines.
// Without DAEMONARCHY_TRACE_FILE nothing is written.
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "trace.h"

int main(int argc, char **argv) {
  std::vector<std::string> a(argv + 1, argv + argc);
  const char *f = getenv("DAEMONARCHY_TRACE_FILE"), *s = getenv("DAEMONARCHY_TRACE_START_US");
  std::string path = f ? f : "";
  int64_t start = s && *s ? atoll(s) : 0;
  if (a.empty()) { fputs("usage: daemonarchy-trace run [SECONDS] | probe HOST... | event NAME [KEY=VALUE]...\n", stderr); return 64; }
  if (path.empty()) return a[0] == "run" || a[0] == "probe" || a[0] == "event" ? 0 : 64;
  if (a[0] == "run") {
    double interval = 1.0;
    if (a.size() > 1) interval = atof(a[1].c_str());
    else if (const char *e = getenv("DAEMONARCHY_TRACE_INTERVAL")) interval = atof(e);
    return dtrace::run_sampler(path, start, interval > 0 ? interval : 1.0);
  }
  if (a[0] == "probe") return dtrace::run_probe(path, start, std::vector<std::string>(a.begin() + 1, a.end()));
  if (a[0] == "event" && a.size() >= 2) {
    dtrace::Trace t;
    if (!t.attach(path, start)) return 1;
    dtrace::Fields fields;
    for (size_t i = 2; i < a.size(); i++) {
      size_t eq = a[i].find('=');
      if (eq == std::string::npos) continue;
      std::string k = a[i].substr(0, eq), v = a[i].substr(eq + 1);
      char *end = nullptr;
      long long n = strtoll(v.c_str(), &end, 10);
      if (!v.empty() && end && !*end) fields.push_back(dtrace::Field::i(k, n));
      else fields.push_back(dtrace::Field::s(k, v));
    }
    t.event(a[1], fields, "daemonarchy-trace");
    return 0;
  }
  fputs("daemonarchy-trace: unknown command\n", stderr);
  return 64;
}
