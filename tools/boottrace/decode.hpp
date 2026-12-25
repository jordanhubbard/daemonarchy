// SPDX-License-Identifier: BSD-2-Clause
// Decoder for the reset-surviving boot trace (record layout: sys/sys/daemonarchy_boottrace.h in daemonarchy-src).
#pragma once
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace bt {

constexpr const char* VARNAME = "DaemonarchyBootTrace";
constexpr const char* STEP_VARNAME = "DBTStep";
constexpr const char* LOADER_VARNAME = "DBTLoader";
constexpr const char* GUID_TEXT = "9262df38-e448-4c99-bdd0-e70eada0faa1";
constexpr int RING_MAX = 64;
constexpr size_t HEADER_SIZE = 128, CRUMB_SIZE = 96, STEP_SIZE = 64, LOADER_SIZE = 128;

struct Step {  // a crumb of the record (seq 0) or one breadcrumb variable
  uint32_t seq = 0, index = 0, ms = 0, subsystem = 0, order = 0;
  std::string kind, text;
  unsigned cpu = 0;
};

struct Loader {
  uint32_t epoch, cycle, step, flags, method, write_status, verify, next, traces, pending, repeat, stick_next,
      stick_traces, stick_pending;
  std::string text;
};

struct Record {
  uint32_t seq = 0, status = 0, flags = 0, steps = 0, resume_from = 0, uptime_ms = 0, nv_left_kb = 0,
           budget_writes = 0, nv_used_kb = 0, step_writes = 0, record_size = 0;
  std::string status_text, kernel, messages;
  std::vector<std::string> flag_names;
  std::vector<Step> crumbs;
};

using Blob = std::optional<std::string>;

std::string utf8_replace(const std::string& raw);  // Python's decode("utf-8", "replace")
Record decode(const std::string& data);            // throws std::invalid_argument
std::optional<Step> decode_step(const Blob& data);
std::vector<Step> decode_ring(const std::vector<Blob>& blobs);
std::optional<Loader> decode_loader(const Blob& data);
std::string loader_report(const Loader& l);
std::string crumb_line(const Step& c);
std::string report(const Record& rec, const std::vector<Step>& ring);
std::pair<int, Blob> scan_vars(const std::string& blob, const std::string& varname = VARNAME);
std::string to_json(const Record& rec, std::optional<int> copies, const std::vector<Step>& ring,
                    const std::optional<Loader>& loader);
int decode_main(const std::vector<std::string>& args, std::ostream& out);

}  // namespace bt
