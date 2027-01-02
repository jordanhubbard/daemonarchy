// SPDX-License-Identifier: BSD-2-Clause
// The Raspberry Pi 5 part of daemonarchy-gpu-report: one log of each step between the firmware and an accelerated desktop.
#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace gpureport {

extern const char* const PI_LOG_NAME;        // GPULOG.TXT, at the top of the stick's EFI partition
extern const char* const PI_V3D_BEGIN;       // logged and synced before the registers are read
extern const char* const PI_V3D_END;         // logged after the read returned

// What the steps need from the machine, so that the order of the steps can be tested without one.
struct PiHost {
  std::function<std::string(const std::vector<std::string>&)> run;  // stdout of a command, "" on failure
  std::function<std::vector<std::string>(const std::string&)> list;  // names in a directory
  std::function<void(const std::string&)> log;                      // append one line and make it durable
};

bool is_pi5(const std::string& smbios_product);
// True when the log of an earlier run began a register read and never finished it: the machine stopped there.
bool v3d_read_stopped_before(const std::string& log);
// True when the firmware's answer (the hw.v3dprobe.firmware string) says the V3D clock is on.
bool v3d_clock_on(const std::string& firmware);
// True when core_ident0 carries the "V3D" signature; version receives the architecture version.
bool v3d_identified(const std::string& registers, unsigned* version);

void collect_pi(const PiHost& host, const std::string& earlier_log);
// The live run: collects, prints to stdout, and appends to /var/log and to the EFI partition. Returns the exit status.
int run_pi();

}  // namespace gpureport
