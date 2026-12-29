// Tests of the screens: the keys come through a pipe, the drawn screens are read back from another.
#include <fcntl.h>
#include <unistd.h>

#include <cstdio>
#include <string>

#include "tui.h"

static int failures = 0;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

namespace {
struct Pipes {
  int in_r, in_w, out_r, out_w;
  explicit Pipes(const std::string &keys) {
    int a[2], b[2];
    if (pipe(a) || pipe(b)) abort();
    in_r = a[0]; in_w = a[1]; out_r = b[0]; out_w = b[1];
    if (write(in_w, keys.data(), keys.size()) < 0) abort();
    close(in_w);
    fcntl(out_r, F_SETFL, O_NONBLOCK);
  }
  std::string drawn() {
    std::string s;
    char b[4096];
    ssize_t n;
    while ((n = read(out_r, b, sizeof b)) > 0) s.append(b, (size_t)n);
    return s;
  }
  ~Pipes() { close(in_r); close(out_r); close(out_w); }
};
dtui::Options opts(int rows = 30, int cols = 100, const std::string &logo = "/nonexistent/logo.txt") {
  dtui::Options o;
  o.rows = rows; o.cols = cols; o.logo_path = logo;
  return o;
}
bool has(const std::string &s, const std::string &t) { return s.find(t) != std::string::npos; }
const dtui::Items DISKS = {{"nda0", "nda0 SSD 256 GiB"}, {"nda1", "nda1 SSD 24 GiB"}, {"da0", "da0 USB 16 GiB"}};
}  // namespace

int main() {
  {
    auto w = dtui::wrap("one two three four five six seven", 12);
    CHECK(w.size() == 4 && w[0] == "one two" && w[1] == "three four" && w[2] == "five six" && w[3] == "seven");
    CHECK(dtui::wrap("a\n\nb", 20).size() == 3);
    CHECK(dtui::wrap("abcdefghijklmnopqrstuvwxyz", 10).size() == 3);
  }
  {  // menu: Down, Enter
    Pipes p("\x1b[B\r");
    dtui::Terminal t(p.in_r, p.out_w, opts());
    t.set_title("Step 4 of 9: Disk");
    CHECK(t.menu("Which disk", DISKS) == "nda1");
    std::string d = p.drawn();
    CHECK(has(d, "Step 4 of 9: Disk") && has(d, "Which disk") && has(d, "nda0 SSD 256 GiB") && has(d, "da0 USB 16 GiB"));
    CHECK(has(d, "DAEMONARCHY") || has(d, "| |) /"));   // no logo file: the wordmark or the name
  }
  {  // application-mode arrows and a default
    Pipes p("\x1bOB\x1bOB\r");
    dtui::Terminal t(p.in_r, p.out_w, opts());
    CHECK(t.menu("pick", DISKS, "nda0") == "da0");
  }
  {
    Pipes p("\r");
    dtui::Terminal t(p.in_r, p.out_w, opts());
    CHECK(t.menu("pick", DISKS, "nda1") == "nda1");
  }
  {  // fewer items than the smallest window
    Pipes p("\x1b[B\r");
    dtui::Terminal t(p.in_r, p.out_w, opts());
    CHECK(t.menu("pick", {{"a", "A"}, {"b", "B"}}) == "b");
    Pipes q("\r");
    dtui::Terminal t2(q.in_r, q.out_w, opts());
    CHECK(t2.menu("pick", {{"only", "Only"}}) == "only");
  }
  {  // a number selects
    Pipes p("3\r");
    dtui::Terminal t(p.in_r, p.out_w, opts());
    CHECK(t.menu("pick", DISKS) == "da0");
  }
  {  // a text field: typing replaces the suggestion; Enter keeps it; Backspace edits
    Pipes p("bob\r");
    dtui::Terminal t(p.in_r, p.out_w, opts());
    CHECK(t.input("name", "alice") == "bob");
    Pipes q("\r");
    dtui::Terminal t2(q.in_r, q.out_w, opts());
    CHECK(t2.input("name", "alice") == "alice");
    Pipes r("\x7f\x7f" "ce\r");
    dtui::Terminal t3(r.in_r, r.out_w, opts());
    CHECK(t3.input("name", "alice") == "alice");
    Pipes s("ab\x15xy\r");
    dtui::Terminal t4(s.in_r, s.out_w, opts());
    CHECK(t4.input("name") == "xy");
  }
  {  // a password is never drawn
    Pipes p("s3cret\r");
    dtui::Terminal t(p.in_r, p.out_w, opts());
    CHECK(t.password("Password for root") == "s3cret");
    std::string d = p.drawn();
    CHECK(!has(d, "s3cret") && has(d, "******"));
  }
  {
    Pipes p("n");
    dtui::Terminal t(p.in_r, p.out_w, opts());
    CHECK(!t.yesno("Erase it", true));
    Pipes q("\r");
    dtui::Terminal t2(q.in_r, q.out_w, opts());
    CHECK(t2.yesno("Erase it", true));
    Pipes r("\x1b[C\r");   // Right toggles Yes to No
    dtui::Terminal t3(r.in_r, r.out_w, opts());
    CHECK(!t3.yesno("Erase it", true));
    std::string d = r.drawn();
    CHECK(has(d, "[ Yes ]") && has(d, "[ No ]"));
  }
  {  // Esc: Back where it is offered, Cancelled elsewhere; the end of input cancels
    Pipes p("\x1b");
    dtui::Terminal t(p.in_r, p.out_w, opts());
    t.set_back(true);
    bool back = false;
    try { t.menu("pick", DISKS); } catch (const dtui::Back &) { back = true; }
    CHECK(back);
    Pipes q("\x1b");
    dtui::Terminal t2(q.in_r, q.out_w, opts());
    bool cancelled = false, was_back = false;
    try { t2.input("x"); } catch (const dtui::Back &) { was_back = true; } catch (const dtui::Cancelled &) { cancelled = true; }
    CHECK(cancelled && !was_back);
    Pipes r("");
    dtui::Terminal t3(r.in_r, r.out_w, opts());
    cancelled = false;
    try { t3.yesno("x", false); } catch (const dtui::Cancelled &) { cancelled = true; }
    CHECK(cancelled);
    Pipes s("\x1b[D");   // Left in a menu goes back as well
    dtui::Terminal t4(s.in_r, s.out_w, opts());
    t4.set_back(true);
    back = false;
    try { t4.menu("pick", DISKS); } catch (const dtui::Back &) { back = true; }
    CHECK(back);
  }
  {  // a message waits for Enter; a long one scrolls
    Pipes p("\r");
    dtui::Terminal t(p.in_r, p.out_w, opts());
    t.notice("Using Daemonarchy Base");
    std::string d = p.drawn();
    CHECK(has(d, "Using Daemonarchy Base") && has(d, "[ OK ]"));
    std::string longtext;
    for (int i = 0; i < 60; i++) longtext += "line " + std::to_string(i) + "\n";
    Pipes q("\x1b[B\x1b[B\r");
    dtui::Terminal t2(q.in_r, q.out_w, opts(14, 80));
    t2.notice(longtext);
    d = q.drawn();
    CHECK(has(d, "Up/Down scroll") && has(d, "of 60") && has(d, "line 0") && has(d, "lines 3-"));
  }
  {  // the long menu scrolls and still answers
    dtui::Items many;
    for (int i = 0; i < 40; i++) many.push_back({"k" + std::to_string(i), "item " + std::to_string(i)});
    std::string keys;
    for (int i = 0; i < 30; i++) keys += "\x1b[B";
    Pipes p(keys + "\r");
    dtui::Terminal t(p.in_r, p.out_w, opts(16, 80));
    CHECK(t.menu("pick", many) == "k30");
    CHECK(has(p.drawn(), "40 choices"));
  }
  {  // the block-letter logo is used when the screen has room, the small wordmark when it has not
    FILE *f = fopen("/tmp/dtui_test_logo.txt", "w");
    fputs("BLOCKLOGO-1\nBLOCKLOGO-2\n", f);
    fclose(f);
    Pipes p("\r");
    dtui::Terminal t(p.in_r, p.out_w, opts(40, 100, "/tmp/dtui_test_logo.txt"));
    t.notice("hello");
    CHECK(has(p.drawn(), "BLOCKLOGO-1"));
    Pipes q("\r");
    dtui::Terminal t2(q.in_r, q.out_w, opts(7, 100, "/tmp/dtui_test_logo.txt"));
    t2.notice("hello");
    CHECK(!has(q.drawn(), "BLOCKLOGO-1"));
    Pipes r("\r");
    dtui::Terminal t3(r.in_r, r.out_w, opts(40, 100, "/tmp/dtui_test_logo.txt"));
    t3.welcome("Welcome", "Press Enter");
    std::string d = r.drawn();
    CHECK(has(d, "BLOCKLOGO-2") && has(d, "Welcome") && has(d, "Press Enter"));
    unlink("/tmp/dtui_test_logo.txt");
  }
  if (failures) { fprintf(stderr, "%d failure(s)\n", failures); return 1; }
  puts("tui_test: ok");
  return 0;
}
