#include "dashboard.h"

#include <algorithm>
#include <cstdio>

namespace dainstall {
namespace {
std::string fixed(double v, int digits) {
  char b[64];
  snprintf(b, sizeof b, "%.*f", digits, v);
  return b;
}
std::string size_gib(int64_t v) { return fixed((double)v / (double)(1LL << 30), 2); }
size_t length_of(const std::vector<Span> &f) {
  size_t n = 0;
  for (auto &s : f) n += s.first.size();
  return n;
}
}  // namespace

std::string thousands(int64_t value) {
  std::string d = std::to_string(value < 0 ? -value : value), out;
  for (size_t i = 0; i < d.size(); i++) {
    if (i && (d.size() - i) % 3 == 0) out += ',';
    out += d[i];
  }
  return value < 0 ? "-" + out : out;
}

std::string fetch_text(const Fetch &f, const std::string &estimate) {
  std::string text = "Received " + format_bytes(f.bytes);
  if (!estimate.empty()) text += " of about " + estimate + " (pkg's rounded estimate)";
  text += "; " + thousands(f.archives) + " archives finished";
  if (!f.file.empty() && f.file_total)
    text += "; now " + f.file + " " + format_bytes(f.file_bytes) + " of " + format_bytes(f.file_total);
  if (f.attempt > 1) text += "; attempt " + std::to_string(f.attempt);
  return text;
}

std::vector<Field> header_fields(const Stats &stats, double elapsed, std::optional<int> result, bool unicode) {
  std::string tilde = unicode ? "\xE2\x89\x88" : "~";
  bool done = result.has_value();
  std::vector<Field> fields;
  std::string hms = format_hms(elapsed);
  fields.push_back({{{"elapsed ", "label"}, {hms, "value"}}, {{hms, "value"}}, {{hms, "value"}}});
  if (stats.stage_count) {
    std::string nm = std::to_string(stats.stage_index) + " of " + std::to_string(stats.stage_count);
    std::string nm2 = std::to_string(stats.stage_index) + "/" + std::to_string(stats.stage_count);
    Field f{{{"stage ", "label"}, {nm, "value"}}, {{nm2, "value"}}, {{nm2, "value"}}};
    if (!stats.stage_label.empty()) {
      f.long_form.push_back({": ", "label"});
      f.long_form.push_back({stats.stage_label, "value"});
      f.short_form.push_back({" " + stats.stage_label, "value"});
    }
    fields.push_back(f);
  }
  std::string shown = stats.percent ? fixed(*stats.percent, 0) + "%" : "--";
  if (done)
    fields.push_back({{{stats.percent ? shown : "stopped", "value"}}, {{shown, "value"}}, {{shown, "value"}}});
  else
    fields.push_back({{{tilde, "est"}, {shown, "value"}, {" done (estimate)", "est"}},
                      {{tilde, "est"}, {shown, "value"}, {" est.", "est"}}, {{tilde, "est"}, {shown, "value"}}});
  if (!done) {
    if (!stats.eta)
      fields.push_back({{{"time left: estimating", "est"}}, {{"left: est. pending", "est"}}, {{"left ?", "est"}}});
    else {
      std::string left = format_hms(*stats.eta);
      std::string basis = stats.eta_basis.empty() ? "baseline" : stats.eta_basis;
      fields.push_back({{{"about ", "est"}, {left, "value"}, {" left", "label"}, {" (estimate from " + basis + ")", "est"}},
                        {{tilde, "est"}, {left, "value"}, {" left (est.)", "est"}}, {{tilde, "est"}, {left, "value"}}});
    }
  }
  const auto &p = stats.packages;
  std::string total = p.total ? thousands(p.total) : "?", pd = thousands(p.done);
  fields.push_back({{{"packages ", "label"}, {pd, "value"}, {" of ", "label"}, {total, "value"}, {" installed", "label"}},
                    {{"pkgs ", "label"}, {pd + "/" + total, "value"}}, {{pd + "/" + total, "value"}}});
  const auto &d = stats.bytes;
  std::string approx = d.exact || !d.total ? "" : tilde;
  std::string total_text = d.total ? approx + size_gib(d.total) : "?";
  Field f{{{"downloaded ", "label"}, {size_gib(d.done), "value"}, {" of ", "label"}, {total_text, "value"}, {" GiB", "label"}},
          {{size_gib(d.done), "value"}, {"/", "label"}, {total_text, "value"}, {" GiB", "label"}},
          {{size_gib(d.done), "value"}, {"/", "label"}, {total_text, "value"}, {"G", "label"}}};
  if (d.rate && *d.rate) {
    std::string r = fixed(*d.rate / (1 << 20), 1) + " MiB/s";
    f.long_form.push_back({" at ", "label"});
    f.long_form.push_back({r, "value"});
    f.short_form.push_back({" " + r, "value"});
  }
  fields.push_back(f);
  return fields;
}

std::vector<std::vector<std::vector<Span>>> header_rows(const std::vector<Field> &fields, int width, int max_rows) {
  const int gap = 3;
  using Form = std::vector<Span> Field::*;
  for (int fi = 0; fi < 3; fi++) {
    Form form = fi == 0 ? &Field::long_form : fi == 1 ? &Field::short_form : &Field::tiny_form;
    std::vector<const Field *> used;
    for (auto &f : fields) used.push_back(&f);
    while (!used.empty()) {
      std::vector<std::vector<std::vector<Span>>> rows;
      std::vector<std::vector<Span>> row;
      int size = 0;
      for (auto *field : used) {
        int len = (int)length_of(field->*form);
        if (!row.empty() && size + gap + len > width - (rows.empty() ? 0 : kHeaderIndent)) {
          rows.push_back(row);
          row.clear();
          size = 0;
        }
        row.push_back(field->*form);
        size += len + (size ? gap : 0);
      }
      rows.push_back(row);
      bool fits = (int)rows.size() <= max_rows;
      for (size_t i = 0; fits && i < rows.size(); i++) {
        int w = gap * ((int)rows[i].size() - 1) + (i ? kHeaderIndent : 0);
        for (auto &f : rows[i]) w += (int)length_of(f);
        if (w > width) fits = false;
      }
      if (fits) return rows;
      if (fi != 2) break;
      used.pop_back();
    }
  }
  if (fields.empty()) return {};
  return {{fields[0].tiny_form}};
}

std::vector<std::string> header_text(const Stats &stats, double elapsed, std::optional<int> result, int width,
                                     bool unicode) {
  std::vector<std::string> out;
  for (auto &row : header_rows(header_fields(stats, elapsed, result, unicode), width, 2)) {
    std::string line;
    for (size_t i = 0; i < row.size(); i++) {
      if (i) line += "   ";
      for (auto &s : row[i]) line += s.first;
    }
    out.push_back(line);
  }
  return out;
}

std::vector<std::string> lines(const Progress &state, const std::string &style, int width, bool idle,
                               std::optional<int> result) {
  width = std::max(1, std::min(width, 240));
  std::string upper = style;
  for (auto &c : upper) c = (char)toupper((unsigned char)c);
  std::vector<std::string> out = {"DAEMONARCHY / " + upper, title(state, result)};
  if (state.meter) {
    const Meter &m = *state.meter;
    out.push_back(m.label + ": " + thousands(m.current) + " / " + thousands(m.total) + " " + m.unit);
    int64_t length = std::max(1, std::min(48, width - 2));
    int64_t filled = m.current * length / m.total;
    int64_t peak = 1;
    for (auto h : state.history) peak = std::max(peak, h);
    if (style == "spectrum") {
      std::string row;
      for (auto h : state.history) row += " .:-=+*#%"[std::min<int64_t>(8, h * 8 / peak)];
      out.push_back("Measured changes:");
      out.push_back(row);
    } else if (style == "scope") {
      std::string row;
      for (auto h : state.history) row += h * 2 < peak ? '_' : '^';
      out.push_back("Measured changes:");
      out.push_back(row);
    } else {
      out.push_back("[" + std::string((size_t)filled, '#') + std::string((size_t)(length - filled), '.') + "]");
    }
  } else out.push_back("No measured total for this stage");
  if (!state.item.empty()) out.push_back(state.item);
  if (state.fetch && state.phase == "fetch") out.push_back(fetch_text(*state.fetch, state.fetch_estimate));
  if (!state.warning.empty()) out.push_back("Progress unavailable: " + state.warning);
  else if (idle && !result) out.push_back("Waiting for the next progress report");
  if (!result) out.push_back("Meters describe observed work; installation is still running.");
  else if (*result != 0) for (auto &r : state.recent) out.push_back(r);
  for (auto &l : out) l = clean(l, (size_t)width);
  return out;
}

std::vector<std::string> final_summary(Monitor &monitor, const std::string &style, int width, const std::string &log) {
  const Progress &state = monitor.state;
  auto rows = lines(state, style, width, false, monitor.result);
  std::string stages;
  for (auto &r : state.timeline.rows())
    if (r.state == "done" || r.state == "failed" || r.state == "active")
      stages += (stages.empty() ? "" : ", ") + r.label + " " + format_elapsed(r.elapsed);
  if (!stages.empty()) rows.insert(rows.begin() + 2, clean("Stages: " + stages, (size_t)width));
  rows.insert(rows.begin() + 1, clean("Total time: " + format_hms(state.timeline.total()), (size_t)width));
  if (monitor.result && *monitor.result != 0) rows.push_back(clean("Full install log: " + log, (size_t)width));
  return rows;
}

}  // namespace dainstall
