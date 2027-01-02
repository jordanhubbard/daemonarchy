// SPDX-License-Identifier: BSD-2-Clause
// The Pi 5 steps against a scripted machine: what is read, in which order, and when the register read is refused.
#include <iostream>
#include <map>
#include <string>
#include <vector>

#include "pi_report.hpp"

using namespace gpureport;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { ++failures; std::cerr << "FAIL " << __LINE__ << ": " #c "\n"; } } while (0)

struct Machine {
  std::map<std::string, std::string> answers;  // command line -> stdout
  std::vector<std::string> events;             // commands run and lines logged, in order
  std::string collect(const std::string& earlier = "") {
    PiHost h;
    h.run = [this](const std::vector<std::string>& argv) {
      std::string line = argv[0];
      for (size_t i = 1; i < argv.size(); ++i) line += " " + argv[i];
      events.push_back("run " + line);
      return answers[line];
    };
    h.list = [](const std::string&) { return std::vector<std::string>{}; };
    std::string log;
    h.log = [this, &log](const std::string& line) { events.push_back("log " + line); log += line + "\n"; };
    collect_pi(h, earlier);
    return log;
  }
  size_t at(const std::string& event) const {
    for (size_t i = 0; i < events.size(); ++i)
      if (events[i] == event) return i;
    return events.size();
  }
  bool did(const std::string& event) const { return at(event) < events.size(); }
};

static Machine pi5(const std::string& clock_state) {
  Machine m;
  m.answers["kenv -q smbios.system.product"] = "Raspberry Pi 5 Model B\n";
  m.answers["kldstat"] = " 1 1 0x0 1 v3dprobe.ko\n";
  m.answers["sysctl -n hw.v3dprobe.firmware"] = "revision=0x1 v3d_clock_state=" + clock_state + " v3d_clock_hz=5\n";
  m.answers["sysctl -n hw.v3dprobe.v3d"] = "hub_ident0=0x0 core_ident0=0x07443356 core_ident1=0x0\n";
  return m;
}

int main() {
  const std::string read = "run sysctl hw.v3dprobe.read_v3d=1";

  unsigned version = 0;
  CHECK(v3d_identified("core_ident0=0x07443356", &version) && version == 7);
  CHECK(!v3d_identified("core_ident0=0xffffffff", &version));
  CHECK(!v3d_identified("", &version));
  CHECK(!v3d_read_stopped_before(""));
  CHECK(v3d_read_stopped_before(std::string(PI_V3D_BEGIN) + "\n"));
  CHECK(!v3d_read_stopped_before(std::string(PI_V3D_BEGIN) + "\n" + PI_V3D_END + "\n"));

  Machine on = pi5("1");
  std::string log = on.collect();
  // the log line is written before the read and closed after it
  CHECK(on.at("log " + std::string(PI_V3D_BEGIN)) < on.at(read));
  CHECK(on.at(read) < on.at("log " + std::string(PI_V3D_END)));
  CHECK(log.find("V3D 7 answers") != std::string::npos);
  CHECK(!v3d_read_stopped_before(log));

  Machine off = pi5("0");
  CHECK(off.collect().find("not read, the firmware does not report") != std::string::npos);
  CHECK(!off.did(read));

  Machine again = pi5("1");
  CHECK(again.collect(std::string(PI_V3D_BEGIN) + "\n").find("an earlier run stopped") != std::string::npos);
  CHECK(!again.did(read));

  Machine pi4;
  pi4.answers["kenv -q smbios.system.product"] = "Raspberry Pi 4 Model B\n";
  pi4.collect();
  CHECK(!pi4.did("run kldload -n v3dprobe"));

  if (failures) std::cerr << failures << " failures\n";
  return failures ? 1 : 0;
}
