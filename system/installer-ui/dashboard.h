// The text side of the install dashboard: the statistics header, the plain status rows and the final summary.
// C++ port of the corresponding parts of progress-dashboard.py. The full-screen view is drawn with //system/visual.
#pragma once
#include <string>
#include <utility>
#include <vector>

#include "progress_model.h"

namespace dainstall {

using Span = std::pair<std::string, std::string>;  // text, role (label, value, est)
struct Field { std::vector<Span> long_form, short_form, tiny_form; };

std::string thousands(int64_t value);  // 1,217
std::string fetch_text(const Fetch &fetch, const std::string &estimate);

std::vector<Field> header_fields(const Stats &stats, double elapsed, std::optional<int> result, bool unicode = true);
constexpr int kHeaderIndent = 2;
std::vector<std::vector<std::vector<Span>>> header_rows(const std::vector<Field> &fields, int width, int max_rows);
std::vector<std::string> header_text(const Stats &stats, double elapsed, std::optional<int> result, int width = 120,
                                     bool unicode = true);

// Plain status rows: the plain/serial view and the final summary. style is bars, spectrum or scope.
std::vector<std::string> lines(const Progress &state, const std::string &style, int width, bool idle = false,
                               std::optional<int> result = std::nullopt);
std::vector<std::string> final_summary(Monitor &monitor, const std::string &style, int width, const std::string &log);

}  // namespace dainstall
