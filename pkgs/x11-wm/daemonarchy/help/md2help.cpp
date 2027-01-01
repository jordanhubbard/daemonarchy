// SPDX-License-Identifier: BSD-2-Clause
// md2help turns the repository's Markdown into the offline help pages of the desktop: static HTML, one search index and one script.
//
//   md2help OUTDIR NAME=SOURCE.md ...
//
// Each NAME becomes OUTDIR/NAME.html. "index" is not a NAME: the front page is generated. Names that start with "handbook" are listed under
// the Handbook, the rest under Tasks. Links between the given sources become links between the pages; a link to any other file is left as text.
//
// A level-2 heading "## Choose: QUESTION" starts a choice: each "### OPTION" under it is a branch, and the page shows the one the reader picks.
// Without JavaScript every branch is visible.
#include <cctype>
#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace {

struct Doc { std::string name, source, title; std::vector<std::string> lines; };
struct Entry { std::string page, title, anchor, heading, text; };

std::string esc(const std::string& s) {
  std::string o;
  for (char c : s) {
    if (c == '&') o += "&amp;";
    else if (c == '<') o += "&lt;";
    else if (c == '>') o += "&gt;";
    else if (c == '"') o += "&quot;";
    else o += c;
  }
  return o;
}

std::string basename_of(const std::string& p) {
  size_t s = p.rfind('/');
  return s == std::string::npos ? p : p.substr(s + 1);
}

std::string slug(const std::string& s) {
  std::string o;
  for (unsigned char c : s) {
    if (std::isalnum(c) || c >= 0x80) o += static_cast<char>(std::tolower(c));
    else if (c == ' ' || c == '-') o += '-';
    else if (c == '_') o += '_';
  }
  return o;
}

// The link target a page may carry for TARGET as written in FROM, or "" when it leads outside the help.
std::string resolve(const std::string& target, const Doc& from, const std::vector<Doc>& docs) {
  if (target.rfind("https://", 0) == 0 || target.rfind("http://", 0) == 0) return target;
  if (!target.empty() && target[0] == '#') return target;
  size_t h = target.find('#');
  const std::string path = target.substr(0, h), frag = h == std::string::npos ? "" : target.substr(h);
  // Normalize against the directory of the linking source.
  std::vector<std::string> parts;
  std::stringstream ss(from.source.substr(0, from.source.size() - basename_of(from.source).size()) + path);
  for (std::string p; std::getline(ss, p, '/');) {
    if (p.empty() || p == ".") continue;
    if (p == ".." && !parts.empty() && parts.back() != "..") parts.pop_back();
    else parts.push_back(p);
  }
  std::string full;
  for (const auto& p : parts) full += (full.empty() ? "" : "/") + p;
  for (const auto& d : docs) {
    const std::string& s = d.source;
    if (s == full || (s.size() > full.size() && s.compare(s.size() - full.size() - 1, full.size() + 1, "/" + full) == 0)) return d.name + ".html" + frag;
  }
  return "";
}

std::string inline_html(const std::string& s, const Doc& from, const std::vector<Doc>& docs) {
  std::string o;
  for (size_t i = 0; i < s.size();) {
    if (s[i] == '`') {
      size_t e = s.find('`', i + 1);
      if (e != std::string::npos) { o += "<code>" + esc(s.substr(i + 1, e - i - 1)) + "</code>"; i = e + 1; continue; }
    }
    if (s.compare(i, 2, "**") == 0) {
      size_t e = s.find("**", i + 2);
      if (e != std::string::npos) { o += "<strong>" + inline_html(s.substr(i + 2, e - i - 2), from, docs) + "</strong>"; i = e + 2; continue; }
    }
    if (s[i] == '*' && i + 1 < s.size() && s[i + 1] != ' ') {
      size_t e = s.find('*', i + 1);
      if (e != std::string::npos && s[e - 1] != ' ') { o += "<em>" + inline_html(s.substr(i + 1, e - i - 1), from, docs) + "</em>"; i = e + 1; continue; }
    }
    if (s[i] == '[') {
      int depth = 0;
      size_t e = i;
      for (; e < s.size(); ++e) {
        if (s[e] == '[') depth++;
        else if (s[e] == ']' && --depth == 0) break;
      }
      if (e + 1 < s.size() && s[e + 1] == '(') {
        size_t c = s.find(')', e + 2);
        if (c != std::string::npos) {
          const std::string text = inline_html(s.substr(i + 1, e - i - 1), from, docs), to = resolve(s.substr(e + 2, c - e - 2), from, docs);
          o += to.empty() ? text : "<a href=\"" + esc(to) + "\">" + text + "</a>";
          i = c + 1;
          continue;
        }
      }
    }
    o += esc(std::string(1, s[i]));
    i++;
  }
  return o;
}

// The words of a line without its Markdown marks, for the search index.
std::string plain(const std::string& s) {
  std::string o;
  for (size_t i = 0; i < s.size(); ++i) {
    if (s[i] == '`' || s[i] == '*' || s[i] == '|' || s[i] == '[') continue;
    if (s[i] == ']' && i + 1 < s.size() && s[i + 1] == '(') {
      size_t c = s.find(')', i + 2);
      if (c != std::string::npos) { i = c; continue; }
    }
    o += s[i];
  }
  return o;
}

size_t indent_of(const std::string& l) { size_t n = l.find_first_not_of(' '); return n == std::string::npos ? l.size() : n; }

// "- x", "* x" or "12. x": the text after the marker, whether it is numbered, and the marker's indent.
bool list_item(const std::string& l, std::string* text, bool* ordered, size_t* indent) {
  size_t i = indent_of(l);
  *indent = i;
  if (i + 1 < l.size() && (l[i] == '-' || l[i] == '*') && l[i + 1] == ' ') { *ordered = false; *text = l.substr(i + 2); return true; }
  size_t d = i;
  while (d < l.size() && std::isdigit(static_cast<unsigned char>(l[d]))) d++;
  if (d > i && d + 1 < l.size() && l[d] == '.' && l[d + 1] == ' ') { *ordered = true; *text = l.substr(d + 2); return true; }
  return false;
}

std::vector<std::string> cells(const std::string& l) {
  std::string t = l.substr(indent_of(l));
  if (!t.empty() && t.front() == '|') t.erase(0, 1);
  if (!t.empty() && t.back() == '|') t.pop_back();
  std::vector<std::string> out(1);
  bool code = false;
  for (size_t i = 0; i < t.size(); ++i) {
    if (t[i] == '\\' && i + 1 < t.size() && t[i + 1] == '|') { out.back() += '|'; i++; continue; }
    if (t[i] == '`') code = !code;
    if (t[i] == '|' && !code) out.emplace_back();
    else out.back() += t[i];
  }
  return out;
}

std::string render(const Doc& d, const std::vector<Doc>& docs, std::vector<Entry>* index) {
  std::string out, para;
  std::vector<std::pair<size_t, bool>> lists;   // indent, ordered
  std::map<std::string, int> ids;
  Entry cur{d.name + ".html", d.title, "", d.title, ""};
  bool choose = false, option = false;
  const auto flush = [&] {
    if (!para.empty()) out += "<p>" + inline_html(para, d, docs) + "</p>\n";
    para.clear();
  };
  const auto close_lists = [&](size_t keep) {
    while (lists.size() > keep) {
      out += lists.back().second ? "</li></ol>\n" : "</li></ul>\n";
      lists.pop_back();
    }
  };
  const auto note = [&](const std::string& l) { if (cur.text.size() < 4000) cur.text += plain(l) + " "; };
  const auto& L = d.lines;
  for (size_t i = 0; i < L.size(); ++i) {
    const std::string& l = L[i];
    const size_t ind = indent_of(l);
    if (l.compare(ind, 3, "```") == 0) {
      flush();
      if (ind <= (lists.empty() ? 0 : lists.back().first)) close_lists(0);
      out += "<pre><code>";
      for (++i; i < L.size() && L[i].compare(indent_of(L[i]), 3, "```") != 0; ++i) {
        out += esc(L[i].substr(std::min(ind, indent_of(L[i])))) + "\n";
        note(L[i]);
      }
      out += "</code></pre>\n";
      continue;
    }
    if (ind == l.size()) { flush(); continue; }
    if (l[0] == '#') {
      size_t n = l.find_first_not_of('#');
      if (n != std::string::npos && n <= 6 && l[n] == ' ') {
        flush();
        close_lists(0);
        std::string text = l.substr(n + 1);
        const bool is_choice = n == 2 && text.rfind("Choose: ", 0) == 0;
        if (is_choice) text = text.substr(8);
        std::string id = slug(plain(text));
        if (int k = ids[id]++) id += "-" + std::to_string(k);
        if (!cur.text.empty() || !cur.anchor.empty()) index->push_back(cur);
        cur = Entry{d.name + ".html", d.title, n == 1 ? "" : id, plain(text), ""};
        if (option && n <= 3) { out += "</div>\n"; option = false; }
        if (choose && n <= 2) { out += "</section>\n"; choose = false; }
        if (is_choice) { out += "<section class=\"choose\">\n"; choose = true; }
        if (choose && n == 3) { out += "<div class=\"option\" data-label=\"" + esc(plain(text)) + "\">\n"; option = true; }
        const std::string h = "h" + std::to_string(n);
        out += "<" + h + " id=\"" + esc(id) + "\">" + inline_html(text, d, docs) + "</" + h + ">\n";
        continue;
      }
    }
    std::string item;
    bool ordered = false;
    size_t at = 0;
    if (list_item(l, &item, &ordered, &at) && (para.empty() || !lists.empty() || !ordered)) {
      flush();
      while (!lists.empty() && at < lists.back().first) close_lists(lists.size() - 1);
      if (!lists.empty() && at == lists.back().first && ordered != lists.back().second) close_lists(lists.size() - 1);
      if (lists.empty() || at > lists.back().first) {
        out += ordered ? "<ol>\n<li>" : "<ul>\n<li>";
        lists.emplace_back(at, ordered);
      } else {
        out += "</li>\n<li>";
      }
      // Continuation lines of the item.
      std::string next_text;
      bool next_ordered;
      size_t next_at;
      while (i + 1 < L.size() && indent_of(L[i + 1]) > at && indent_of(L[i + 1]) < L[i + 1].size() && !list_item(L[i + 1], &next_text, &next_ordered, &next_at) &&
             L[i + 1].compare(indent_of(L[i + 1]), 3, "```") != 0) {
        ++i;
        item += " " + L[i].substr(indent_of(L[i]));
      }
      out += inline_html(item, d, docs);
      note(item);
      continue;
    }
    if (!lists.empty()) {
      if (ind == 0) close_lists(0);
      else { out += "<p>" + inline_html(l.substr(ind), d, docs) + "</p>\n"; note(l); continue; }
    }
    if (l[ind] == '|' && i + 1 < L.size() && L[i + 1].find_first_not_of("|-: ") == std::string::npos && L[i + 1].find('-') != std::string::npos) {
      flush();
      out += "<table>\n<tr>";
      for (const auto& c : cells(l)) out += "<th>" + inline_html(c, d, docs) + "</th>";
      out += "</tr>\n";
      note(l);
      for (i += 2; i < L.size() && indent_of(L[i]) < L[i].size() && L[i][indent_of(L[i])] == '|'; ++i) {
        out += "<tr>";
        for (const auto& c : cells(L[i])) out += "<td>" + inline_html(c, d, docs) + "</td>";
        out += "</tr>\n";
        note(L[i]);
      }
      out += "</table>\n";
      --i;
      continue;
    }
    if (l[ind] == '>') {
      flush();
      out += "<blockquote>" + inline_html(l.substr(ind + 1), d, docs) + "</blockquote>\n";
      note(l);
      continue;
    }
    para += (para.empty() ? "" : " ") + l.substr(ind);
    note(l);
  }
  flush();
  close_lists(0);
  if (option) out += "</div>\n";
  if (choose) out += "</section>\n";
  index->push_back(cur);
  return out;
}

const char* const kStyle =
    "body{margin:0 auto;max-width:52rem;padding:1.5rem;font:16px/1.55 sans-serif;background:#1a1b26;color:#c0caf5}"
    "a{color:#7aa2f7}h1,h2,h3{line-height:1.25}code,pre{font-family:monospace;background:#24283b;border-radius:4px}"
    "code{padding:.1em .3em}pre{padding:.8em;overflow-x:auto}pre code{padding:0}table{border-collapse:collapse;display:block;overflow-x:auto}"
    "td,th{border:1px solid #414868;padding:.3em .6em;text-align:left;vertical-align:top}"
    "nav{display:flex;gap:1rem;flex-wrap:wrap;align-items:center}input{flex:1;min-width:12rem;padding:.5em;background:#24283b;color:inherit;border:1px solid #414868;border-radius:4px}"
    "#results li{margin:.4em 0}.choose button{margin:.2em .4em .2em 0;padding:.5em .9em;background:#24283b;color:inherit;border:1px solid #414868;border-radius:4px;cursor:pointer}"
    ".choose button[aria-pressed=true]{border-color:#7aa2f7;background:#3b4261}\n";

const char* const kScript = R"js("use strict";
(function () {
  var box = document.getElementById("q"), results = document.getElementById("results"), body = document.getElementById("body");
  function search() {
    var words = box.value.toLowerCase().split(/\s+/).filter(Boolean);
    results.textContent = "";
    body.hidden = words.length > 0;
    if (!words.length) return;
    var hits = [];
    HELP_INDEX.forEach(function (e) {
      var head = (e.title + " " + e.heading).toLowerCase(), text = e.text.toLowerCase(), score = 0;
      if (words.every(function (w) {
        if (head.indexOf(w) >= 0) { score += 10; return true; }
        if (text.indexOf(w) >= 0) { score += 1; return true; }
        return false;
      })) hits.push([score, e]);
    });
    hits.sort(function (a, b) { return b[0] - a[0]; });
    if (!hits.length) results.appendChild(document.createElement("li")).textContent = "Nothing found.";
    hits.slice(0, 40).forEach(function (h) {
      var e = h[1], li = results.appendChild(document.createElement("li")), a = li.appendChild(document.createElement("a"));
      a.href = e.page + (e.anchor ? "#" + e.anchor : "");
      a.textContent = e.heading === e.title ? e.title : e.title + ": " + e.heading;
      a.addEventListener("click", function () { box.value = ""; search(); });
    });
  }
  box.addEventListener("input", search);
  document.querySelectorAll("section.choose").forEach(function (section) {
    var options = section.querySelectorAll(".option"), bar = document.createElement("p"), buttons = [];
    function pick(n) {
      options.forEach(function (o, i) { o.hidden = i !== n; buttons[i].setAttribute("aria-pressed", String(i === n)); });
    }
    options.forEach(function (o, i) {
      var b = bar.appendChild(document.createElement("button"));
      b.type = "button";
      b.textContent = o.getAttribute("data-label");
      b.addEventListener("click", function () { pick(i); });
      buttons.push(b);
    });
    section.insertBefore(bar, section.children[1] || null);
    pick(-1);
    // A link or search result that points into a branch opens it.
    function follow() {
      var t = location.hash && document.getElementById(decodeURIComponent(location.hash.slice(1)));
      options.forEach(function (o, i) { if (t && o.contains(t)) { pick(i); t.scrollIntoView(); } });
    }
    window.addEventListener("hashchange", follow);
    follow();
  });
})();
)js";

std::string js_string(const std::string& s) {
  std::string o = "\"";
  for (unsigned char c : s) {
    if (c == '"' || c == '\\') { o += '\\'; o += static_cast<char>(c); }
    else if (c < 0x20) { char b[8]; std::snprintf(b, sizeof(b), "\\u%04x", c); o += b; }
    else o += static_cast<char>(c);
  }
  return o + "\"";
}

std::string page(const std::string& title, const std::string& body) {
  return "<!DOCTYPE html>\n<html lang=\"en\">\n<head>\n<meta charset=\"utf-8\">\n<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">\n"
         "<title>" + esc(title) + "</title>\n<link rel=\"stylesheet\" href=\"help.css\">\n</head>\n<body>\n"
         "<nav><a href=\"index.html\">Daemonarchy Guide</a><a href=\"handbook.html\">Handbook</a>"
         "<input id=\"q\" type=\"search\" placeholder=\"Search the guide and handbook\" aria-label=\"Search\"></nav>\n<ul id=\"results\"></ul>\n"
         "<main id=\"body\">\n" + body + "</main>\n<script src=\"index.js\"></script>\n<script src=\"help.js\"></script>\n</body>\n</html>\n";
}

bool write(const std::string& path, const std::string& text) {
  std::ofstream f(path, std::ios::binary);
  f << text;
  f.close();
  if (!f) std::fprintf(stderr, "md2help: cannot write %s\n", path.c_str());
  return static_cast<bool>(f);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) { std::fprintf(stderr, "usage: md2help OUTDIR NAME=SOURCE.md ...\n"); return 2; }
  const std::string out = argv[1];
  std::vector<Doc> docs;
  for (int i = 2; i < argc; ++i) {
    const std::string a = argv[i];
    const size_t eq = a.find('=');
    if (eq == std::string::npos || eq == 0) { std::fprintf(stderr, "md2help: %s is not NAME=SOURCE\n", argv[i]); return 2; }
    Doc d{a.substr(0, eq), a.substr(eq + 1), "", {}};
    std::ifstream f(d.source, std::ios::binary);
    if (!f || d.name == "index") { std::fprintf(stderr, "md2help: cannot use %s\n", argv[i]); return 1; }
    for (std::string l; std::getline(f, l);) {
      if (!l.empty() && l.back() == '\r') l.pop_back();
      if (d.title.empty() && l.rfind("# ", 0) == 0) d.title = plain(l.substr(2));
      d.lines.push_back(l);
    }
    if (d.title.empty()) { std::fprintf(stderr, "md2help: %s has no title\n", d.source.c_str()); return 1; }
    docs.push_back(d);
  }
  std::vector<Entry> index;
  std::string tasks, handbook;
  for (const auto& d : docs) {
    if (!write(out + "/" + d.name + ".html", page(d.title, render(d, docs, &index)))) return 1;
    (d.name.rfind("handbook", 0) == 0 ? handbook : tasks) += "<li><a href=\"" + esc(d.name) + ".html\">" + esc(d.title) + "</a></li>\n";
  }
  std::string js = "var HELP_INDEX=[\n";
  for (const auto& e : index)
    js += "{page:" + js_string(e.page) + ",title:" + js_string(e.title) + ",anchor:" + js_string(e.anchor) + ",heading:" + js_string(e.heading) + ",text:" + js_string(e.text) + "},\n";
  js += "];\n";
  const std::string front = "<h1>Daemonarchy Guide</h1>\n<h2>What do you want to do?</h2>\n<ul>\n" + tasks + "</ul>\n<h2>Handbook</h2>\n<ul>\n" + handbook + "</ul>\n";
  return write(out + "/index.html", page("Daemonarchy Guide", front)) && write(out + "/index.js", js) && write(out + "/help.js", kScript) &&
                 write(out + "/help.css", kStyle) ? 0 : 1;
}
