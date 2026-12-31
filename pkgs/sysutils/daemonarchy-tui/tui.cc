#include "tui.h"

#include <poll.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <fstream>

namespace dtui {
namespace {

enum Key { K_ENTER = 1000, K_UP, K_DOWN, K_LEFT, K_RIGHT, K_ESC, K_BS, K_KILL, K_TAB, K_PGUP, K_PGDN };

const char *const RESET = "\x1b[0m", *const BOLD = "\x1b[1m", *const REV = "\x1b[7m", *const ACCENT = "\x1b[95m", *const DIM = "\x1b[90m";

// The compact wordmark (the loader's brand, secureboot/brand-daemonarchy.lua) for a screen too small for the block letters.
const char *const WORDMARK[] = {
    " ___                                      _",
    "|   \\ __ _ ___ _ __  ___ _ _  __ _ _ _ __| |_ _  _",
    "| |) / _` / -_) '  \\/ _ \\ ' \\/ _` | '_/ _| ' \\ || |",
    "|___/\\__,_\\___|_|_|_\\___/_||_\\__,_|_| \\__|_||_\\_, |",
    "                                              |__/",
};

// Display width of UTF-8 text: one column per code point (the logo and the interface use no wide characters).
int width_of(const std::string &s) {
  int n = 0;
  for (unsigned char c : s) if ((c & 0xc0) != 0x80) n++;
  return n;
}

// The first `w` columns of s.
std::string clip(const std::string &s, int w) {
  int n = 0;
  size_t i = 0;
  for (; i < s.size(); i++) {
    if (((unsigned char)s[i] & 0xc0) != 0x80) {
      if (n == w) break;
      n++;
    }
  }
  return s.substr(0, i);
}

std::string pad(const std::string &s, int w) {
  int n = width_of(s);
  return n >= w ? s : s + std::string((size_t)(w - n), ' ');
}

std::vector<std::string> read_logo(const std::string &path) {
  std::vector<std::string> rows;
  std::ifstream in(path);
  std::string l;
  while (std::getline(in, l)) rows.push_back(l);
  while (!rows.empty() && rows.back().find_first_not_of(' ') == std::string::npos) rows.pop_back();
  return rows;
}

std::string cup(int row, int col = 1) { return "\x1b[" + std::to_string(row) + ";" + std::to_string(col) + "H"; }

}  // namespace

Options Options::from_environment() {
  Options o;
  const char *t = getenv("TERM");
  if (getenv("NO_COLOR") || (t && !strcmp(t, "dumb"))) o.color = false;
  return o;
}

std::vector<std::string> wrap(const std::string &text, int width) {
  std::vector<std::string> out;
  if (width < 8) width = 8;
  size_t pos = 0;
  while (pos <= text.size()) {
    size_t nl = text.find('\n', pos);
    std::string para = text.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
    pos = nl == std::string::npos ? text.size() + 1 : nl + 1;
    size_t lead = para.find_first_not_of(' ');
    std::string indent = lead == std::string::npos ? "" : para.substr(0, lead);
    std::string line = indent;
    bool any = false;
    size_t i = lead == std::string::npos ? para.size() : lead;
    while (i < para.size()) {
      size_t j = para.find(' ', i);
      std::string w = para.substr(i, j == std::string::npos ? std::string::npos : j - i);
      i = j == std::string::npos ? para.size() : j + 1;
      if (w.empty()) continue;
      while (width_of(w) > width) {
        if (any) { out.push_back(line); line = indent; any = false; }
        out.push_back(indent + clip(w, width - (int)indent.size()));
        w = w.substr(clip(w, width - (int)indent.size()).size());
      }
      if (any && width_of(line) + 1 + width_of(w) > width) { out.push_back(line); line = indent; any = false; }
      line += (any ? " " : "") + w;
      any = true;
    }
    out.push_back(any ? line : "");
  }
  if (!out.empty() && out.back().empty() && !text.empty() && text.back() == '\n') out.pop_back();
  return out;
}

struct Terminal::Frame {
  std::string text;
  int row = 1;           // the row the next line goes on (1-based)
  int left = 1;          // the left margin column
  int width = 76;        // the column of content
  int free_rows = 0;     // rows left for the control and its hint
  void line(const std::string &s = "") { text += s + "\r\n"; row++; }
};

Terminal::Terminal(int in_fd, int out_fd, Options options) : in_(in_fd), out_(out_fd), rows_(options.rows), cols_(options.cols), opt_(std::move(options)) {
  tty_ = isatty(in_) != 0;
  struct winsize ws;
  memset(&ws, 0, sizeof ws);
  if ((rows_ <= 0 || cols_ <= 0) && ioctl(out_, TIOCGWINSZ, &ws) == 0 && ws.ws_row > 0 && ws.ws_col > 0) {
    if (rows_ <= 0) rows_ = ws.ws_row;
    if (cols_ <= 0) cols_ = ws.ws_col;
  }
  if (rows_ <= 0) rows_ = getenv("LINES") ? std::max(10, atoi(getenv("LINES"))) : 24;
  if (cols_ <= 0) cols_ = getenv("COLUMNS") ? std::max(40, atoi(getenv("COLUMNS"))) : 80;
  if (opt_.effects) fx_ = fx::detect(out_, cols_, rows_, opt_.color);
}

Terminal::~Terminal() { raw_off(); }

void Terminal::put(const std::string &s) {
  // A new screen (the clear that begin() starts with) is reached by a transition from the one shown, when the terminal can show one.
  static const char NEW_SCREEN[] = "\x1b[?25l\x1b[H\x1b[2J";
  bool fresh = s.compare(0, sizeof NEW_SCREEN - 1, NEW_SCREEN) == 0;
  if (fresh && fx_.enabled && !screen_.empty()) {
    try {
      auto frames = fx::transition_frames(screen_, s, cols_, rows_, fx_);
      frames.pop_back();   // the last is the screen itself, written below
      fx::play(frames, [&](const std::string &f) { write_all(f); }, 1.0 / 30, opt_.sleep);
    } catch (...) {}
  }
  if (fresh) screen_.clear();
  if (fx_.enabled) { screen_ += s; if (screen_.size() > (1u << 20)) screen_.erase(0, screen_.size() - (1u << 19)); }
  write_all(s);
}

void Terminal::write_all(const std::string &s) {
  size_t off = 0;
  while (off < s.size()) {
    ssize_t n = write(out_, s.data() + off, s.size() - off);
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) break;
    off += (size_t)n;
  }
}

void Terminal::raw_on() {
  if (!tty_ || raw_) return;
  struct termios t;
  if (tcgetattr(in_, &t) != 0) return;
  saved_.assign((const char *)&t, sizeof t);
  t.c_lflag &= ~(tcflag_t)(ICANON | ECHO);   // ISIG stays: Ctrl-C is the terminal's
  t.c_cc[VMIN] = 1;
  t.c_cc[VTIME] = 0;
  tcsetattr(in_, TCSANOW, &t);
  raw_ = true;
}

void Terminal::raw_off() {
  if (!raw_) return;
  struct termios t;
  memcpy(&t, saved_.data(), sizeof t);
  tcsetattr(in_, TCSANOW, &t);
  raw_ = false;
}

int Terminal::key() {
  auto byte = [&](int timeout_ms) -> int {   // -1: nothing within the time; EOF throws only for the first byte of a key
    if (!pending_.empty()) { int c = (unsigned char)pending_[0]; pending_.erase(0, 1); return c; }
    if (timeout_ms >= 0) {
      struct pollfd p = {in_, POLLIN, 0};
      int r;
      while ((r = poll(&p, 1, timeout_ms)) < 0 && errno == EINTR) if (intr_ && *intr_) throw Cancelled("interrupted");
      if (r <= 0) return -1;
    }
    unsigned char c;
    ssize_t n;
    while ((n = read(in_, &c, 1)) < 0 && errno == EINTR) if (intr_ && *intr_) throw Cancelled("interrupted");
    if (n <= 0) return -2;
    return c;
  };
  int c = byte(-1);
  if (c == -2) throw Cancelled("end of input");
  if (c == '\r' || c == '\n') return K_ENTER;
  if (c == 0x7f || c == 0x08) return K_BS;
  if (c == 0x15) return K_KILL;
  if (c == 0x03) throw Cancelled("interrupted");   // on a terminal ISIG turns Ctrl-C into SIGINT before it gets here
  if (c == '\t') return K_TAB;
  if (c != 0x1b) return c;
  int d = byte(80);
  if (d != '[' && d != 'O') return K_ESC;
  std::string seq;
  for (;;) {
    int e = byte(80);
    if (e < 0) return K_ESC;
    seq += (char)e;
    if (e >= 0x40 && e <= 0x7e) break;
  }
  char f = seq.back();
  if (f == 'A') return K_UP;
  if (f == 'B') return K_DOWN;
  if (f == 'C') return K_RIGHT;
  if (f == 'D') return K_LEFT;
  if (f == '~' && seq == "5~") return K_PGUP;
  if (f == '~' && seq == "6~") return K_PGDN;
  return K_ESC + 1000;   // an unknown sequence: ignored by every screen
}

// Clears the screen and draws the logo, the title and the prompt; `reserve` rows are kept free below for the control and its hint.
Terminal::Frame Terminal::begin(const std::string &prompt, int reserve, bool big_logo) {
  Frame f;
  f.width = std::min(cols_ - 4, 76);
  f.left = std::max(1, (cols_ - f.width) / 2 + 1);
  std::vector<std::string> lines = wrap(prompt, f.width);
  std::vector<std::string> big = read_logo(opt_.logo_path);
  size_t bigw = 0;
  for (auto &l : big) bigw = std::max(bigw, (size_t)width_of(l));
  // header: title + rule + blank, then the prompt, a blank, the control
  int fixed = (title_.empty() ? 0 : 2) + (int)lines.size() + 1 + reserve;
  std::vector<std::string> logo;
  if (!big.empty() && (int)bigw <= cols_ - 2 && (big_logo || rows_ >= (int)big.size() + 1 + fixed)) {
    logo = big;
  } else if (rows_ >= 5 + 1 + fixed) {
    for (auto *w : WORDMARK) logo.push_back(w);
  }
  size_t lw = 0;
  for (auto &l : logo) lw = std::max(lw, (size_t)width_of(l));
  std::string on = opt_.color ? ACCENT : "", bold = opt_.color ? BOLD : "", off = opt_.color ? RESET : "";
  f.text = "\x1b[?25l\x1b[H\x1b[2J";
  f.row = 1;
  if (logo.empty()) {
    f.line(std::string(1, ' ') + on + "DAEMONARCHY" + off);
  } else {
    int pad_left = std::max(0, ((cols_ - (int)lw) / 2));
    for (auto &l : logo) f.line(std::string((size_t)pad_left, ' ') + on + l + off);
    f.line();
  }
  if (!title_.empty()) {
    f.line(std::string((size_t)(f.left - 1), ' ') + bold + title_ + off);
    f.line(std::string((size_t)(f.left - 1), ' ') + (opt_.color ? DIM : "") + std::string((size_t)f.width, '-') + off);
  }
  for (auto &l : lines) f.line(std::string((size_t)(f.left - 1), ' ') + l);
  f.line();
  f.free_rows = rows_ - f.row + 1;
  return f;
}

void Terminal::welcome(const std::string &tagline, const std::string &hint) {
  if (fx_.enabled) {   // the logo arrives with a sweep of light, then the welcome screen dissolves in
    try {
      auto logo = read_logo(opt_.logo_path);
      size_t w = 0;
      for (auto &l : logo) w = std::max(w, (size_t)width_of(l));
      if (!logo.empty() && (int)w <= cols_ - 2 && (int)logo.size() + 8 <= rows_) {
        auto frames = fx::intro_frames(logo, cols_, rows_, fx_);
        std::string all = "\x1b[?25l\x1b[H\x1b[2J";
        for (auto &f : frames) all += f;
        fx::play(frames, [&](const std::string &f) { write_all(f); }, 1.0 / 30, opt_.sleep);
        screen_ = all;   // the "before" of the transition into the welcome screen
      }
    } catch (...) {}
  }
  std::string saved = title_;
  title_.clear();
  Frame f = begin("", 4, true);
  title_ = saved;
  std::string on = opt_.color ? ACCENT : "", off = opt_.color ? RESET : "", rev = opt_.color ? REV : "";
  f.line(std::string((size_t)std::max(0, (cols_ - width_of(tagline)) / 2), ' ') + on + tagline + off);
  f.line();
  f.line(std::string((size_t)std::max(0, (cols_ - width_of(hint) - 4) / 2), ' ') + rev + "  " + hint + "  " + off);
  put(f.text);
  raw_on();
  try {
    for (;;) if (key() == K_ENTER) break;
  } catch (...) { raw_off(); put("\x1b[?25h"); throw; }
  raw_off();
  put("\x1b[?25h" + cup(rows_) + "\r\n");
}

void Terminal::status(const std::string &text) {
  Frame f = begin(text, 0);
  put(f.text + "\x1b[?25h");
}

void Terminal::notice(const std::string &text) {
  std::vector<std::string> lines = wrap(text, std::min(cols_ - 4, 76));
  Frame f = begin("", 3 + (int)std::min<size_t>(lines.size(), 6));   // the text is the control here: it scrolls in the rows that are free
  int avail = std::max(3, rows_ - f.row + 1 - 3);
  int start = 0, total = (int)lines.size();
  std::string rev = opt_.color ? REV : "", off = opt_.color ? RESET : "", dim = opt_.color ? DIM : "";
  std::string pad_l((size_t)(f.left - 1), ' ');
  auto paint = [&]() {
    std::string s;
    for (int i = 0; i < avail; i++) {
      int idx = start + i;
      s += cup(f.row + i) + pad_l + (idx < total ? lines[(size_t)idx] : "") + "\x1b[K";
    }
    int okrow = f.row + std::min(avail, total) + 1;
    s += cup(okrow) + pad_l + rev + "[ OK ]" + off;
    if (total > avail) s += "  " + dim + "Up/Down scroll, lines " + std::to_string(start + 1) + "-" + std::to_string(std::min(total, start + avail)) + " of " + std::to_string(total) + off;
    else s += "  " + dim + "Enter continues" + off;
    s += "\x1b[K";
    return s;
  };
  if (total <= avail) {   // sequential rows first (what a plain log of the console reads as), then the button
    for (auto &l : lines) f.line(pad_l + l);
    f.line();
    f.line(pad_l + rev + "[ OK ]" + off + "  " + dim + "Enter continues" + off);
    put(f.text);
  } else {
    put(f.text + paint());
  }
  raw_on();
  try {
    for (;;) {
      int k = key();
      if (k == K_ENTER || k == ' ' || k == K_ESC) break;   // Esc only acknowledges: a message is not a step to go back from
      if (total > avail) {
        int old = start;
        if (k == K_DOWN || k == 'j') start = std::min(total - avail, start + 1);
        else if (k == K_UP || k == 'k') start = std::max(0, start - 1);
        else if (k == K_PGDN) start = std::min(total - avail, start + avail - 1);
        else if (k == K_PGUP) start = std::max(0, start - avail + 1);
        if (start != old) put(paint());
      }
    }
  } catch (...) { raw_off(); put("\x1b[?25h" + cup(rows_) + "\r\n"); throw; }
  raw_off();
  put("\x1b[?25h" + cup(rows_) + "\r\n");
}

std::string Terminal::read_line_field(const std::string &prompt, const std::string &def, bool secret) {
  Frame f = begin(prompt, 3);
  std::string pad_l((size_t)(f.left - 1), ' '), dim = opt_.color ? DIM : "", off = opt_.color ? RESET : "", on = opt_.color ? ACCENT : "";
  int row = f.row;
  std::string value = def;
  bool untouched = !def.empty();
  int fw = f.width - 4;
  auto shown = [&]() {
    std::string v = secret ? std::string(value.size(), '*') : value;
    int w = width_of(v);
    if (w > fw) v = v.substr(v.size() - (size_t)fw);   // the tail of a long value stays visible
    return v;
  };
  f.line(pad_l + on + "> " + off + shown());
  f.line();
  f.line(pad_l + dim + "Enter accepts" + (secret ? "" : ", typing replaces the suggestion") + (back_ ? ", Esc goes back" : ", Esc cancels") + off);
  put(f.text + cup(row, f.left + 2 + width_of(shown())) + "\x1b[?25h");
  raw_on();
  try {
    for (;;) {
      int k = key();
      if (k == K_ENTER) break;
      if (k == K_ESC) { if (back_) throw Back(); throw Cancelled(); }
      if (k == K_BS) { if (!value.empty()) { size_t n = value.size() - 1; while (n > 0 && ((unsigned char)value[n] & 0xc0) == 0x80) n--; value.erase(n); } untouched = false; }
      else if (k == K_KILL) { value.clear(); untouched = false; }
      else if (k >= 0x20 && k < 0x7f && k != 0x1b) {
        if (untouched) { value.clear(); untouched = false; }
        value += (char)k;
      } else if (k >= 0x80 && k < 256) {
        if (untouched) { value.clear(); untouched = false; }
        value += (char)k;
      } else continue;
      put(cup(row, f.left) + on + "> " + off + shown() + "\x1b[K");
    }
  } catch (...) { raw_off(); put("\x1b[?25h" + cup(rows_) + "\r\n"); throw; }
  raw_off();
  put(cup(row + 3) + "\r\n");
  return value;
}

std::string Terminal::input(const std::string &prompt, const std::string &def) { return read_line_field(prompt, def, false); }
std::string Terminal::password(const std::string &prompt) { return read_line_field(prompt, "", true); }

bool Terminal::yesno(const std::string &prompt, bool def) {
  Frame f = begin(prompt, 3);
  std::string pad_l((size_t)(f.left - 1), ' '), rev = opt_.color ? REV : "", off = opt_.color ? RESET : "", dim = opt_.color ? DIM : "";
  int row = f.row;
  bool yes = def;
  auto buttons = [&]() {
    return pad_l + (yes ? rev : "") + "[ Yes ]" + off + "   " + (!yes ? rev : "") + "[ No ]" + off;
  };
  f.line(buttons());
  f.line();
  f.line(pad_l + dim + "Left/Right choose, Enter confirms, y or n answer" + off);
  put(f.text);
  raw_on();
  try {
    for (;;) {
      int k = key();
      if (k == K_ENTER) break;
      if (k == 'y' || k == 'Y') { yes = true; break; }
      if (k == 'n' || k == 'N') { yes = false; break; }
      if (k == K_ESC) throw Cancelled();
      if (k == K_LEFT || k == K_RIGHT || k == K_TAB || k == 'h' || k == 'l') { yes = !yes; put(cup(row) + buttons() + "\x1b[K"); }
    }
  } catch (...) { raw_off(); put("\x1b[?25h" + cup(rows_) + "\r\n"); throw; }
  raw_off();
  put("\x1b[?25h" + cup(row + 3) + "\r\n");
  return yes;
}

std::string Terminal::menu(const std::string &prompt, const Items &items, const std::string &def) {
  if (items.empty()) throw Cancelled("nothing to choose from");
  Frame f = begin(prompt, 2 + (int)std::min<size_t>(items.size(), 6));
  int total = (int)items.size(), sel = 0;
  int avail = std::min(total, std::max(3, rows_ - f.row + 1 - 2));
  for (int i = 0; i < total; i++) if (items[(size_t)i].first == def) sel = i;
  int start = std::max(0, std::min(sel - avail / 2, total - avail));
  std::string pad_l((size_t)(f.left - 1), ' '), rev = opt_.color ? REV : "", off = opt_.color ? RESET : "", dim = opt_.color ? DIM : "";
  int cw = f.width - 3;
  auto item = [&](int i) {
    std::string t = clip(items[(size_t)i].second, cw);
    return i == sel ? pad_l + rev + "> " + pad(t, cw) + off : pad_l + "  " + t;
  };
  int row0 = f.row;
  for (int i = 0; i < avail; i++) f.line(item(start + i));
  f.line();
  f.line(pad_l + dim + "Up/Down choose, Enter selects" + (back_ ? ", Left goes back" : "") + (total > avail ? ", " + std::to_string(total) + " choices" : "") + off);
  put(f.text);
  auto repaint_all = [&]() {
    std::string s;
    for (int i = 0; i < avail; i++) s += cup(row0 + i) + item(start + i) + "\x1b[K";
    put(s);
  };
  raw_on();
  try {
    for (;;) {
      int k = key();
      if (k == K_ENTER || k == K_RIGHT) break;
      if (k == K_ESC) { if (back_) throw Back(); throw Cancelled(); }
      if (k == K_LEFT) { if (back_) throw Back(); continue; }
      int old = sel, old_start = start;
      if (k == K_DOWN || k == 'j' || k == K_TAB) sel = std::min(total - 1, sel + 1);
      else if (k == K_UP || k == 'k') sel = std::max(0, sel - 1);
      else if (k == K_PGDN) sel = std::min(total - 1, sel + avail - 1);
      else if (k == K_PGUP) sel = std::max(0, sel - avail + 1);
      else if (k >= '1' && k <= '9' && k - '1' < total) sel = k - '1';
      else continue;
      if (sel < start) start = sel;
      if (sel >= start + avail) start = sel - avail + 1;
      if (start != old_start) repaint_all();
      else if (sel != old) {
        std::string s = cup(row0 + old - start) + item(old) + "\x1b[K";
        s += cup(row0 + sel - start) + item(sel) + "\x1b[K";
        put(s);
      }
    }
  } catch (...) { raw_off(); put("\x1b[?25h" + cup(rows_) + "\r\n"); throw; }
  raw_off();
  put("\x1b[?25h" + cup(row0 + avail + 2) + "\r\n");
  return items[(size_t)sel].first;
}

}  // namespace dtui
