// SPDX-License-Identifier: BSD-2-Clause
// Port classification, option flags, build recipe synthesis, manifest/label lookup, and BUILD.bazel generation.
#include "tools/portgen/portgen_internal.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

namespace portgen {

// ---- Port -------------------------------------------------------------------------------------------------------------------------
static const char* const kEcosystem[] = {
    "python", "perl5", "cargo", "go", "gnome", "qt", "kde", "ruby", "gem", "lua", "php", "java",
    "mono", "dotnet", "elixir", "erlang", "node", "npm", "tcl", "tk", "fortran", "ocaml", "haskell",
    "dlang", "zig", "scons", "waf", "qmake", "sdl", "gl", "xorg", "gtk", "cran", "octaveforge"};

static std::vector<std::pair<std::string, std::string>> read_distinfo(const std::string& path) {
  std::vector<std::pair<std::string, std::string>> out;
  if (!fs::exists(path)) return out;
  for (const std::string& line : split_str(read_text(path), "\n")) {
    if (!starts(line, "SHA256 (")) continue;
    // greedy (.+) then ") = " and 64 lowercase hex digits
    for (size_t p = line.size() < 4 ? 0 : line.size() - 4; p >= 9 && p != std::string::npos; p--) {
      if (line.compare(p, 4, ") = ") != 0 || p + 4 + 64 > line.size()) continue;
      bool hexok = true;
      for (size_t k = 0; k < 64; k++) {
        char c = line[p + 4 + k];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) { hexok = false; break; }
      }
      if (!hexok) continue;
      std::string nm = line.substr(8, p - 8), sha = line.substr(p + 4, 64);
      bool found = false;
      for (auto& e : out)
        if (e.first == nm) { e.second = sha; found = true; }
      if (!found) out.emplace_back(nm, sha);
      break;
    }
  }
  return out;
}

Port::Port(const std::string& o, const std::string& ports_dir)
    : origin(o), dir(pjoin(ports_dir, o)), mk(read_text(pjoin(pjoin(ports_dir, o), "Makefile"))) {
  name = mk.get("PORTNAME");
  std::string dv = mk.get("DISTVERSION");
  if (dv.empty()) dv = mk.get("PORTVERSION");
  version = mk.get("DISTVERSIONPREFIX") + dv + mk.get("DISTVERSIONSUFFIX");
  for (auto& u : mk.words("USES")) uses.push_back(split_str(u, ":")[0]);
  distinfo = read_distinfo(pjoin(dir, "distinfo"));
  std::string files = pjoin(dir, "files");
  if (fs::is_directory(files)) {
    for (auto& e : fs::directory_iterator(files)) {
      std::string f = e.path().filename().string();
      if (starts(f, "patch-")) patches.push_back(pjoin(files, f));
    }
    std::sort(patches.begin(), patches.end());
  }
  on = mk.words("OPTIONS_DEFAULT");
  for (auto& opt : on)
    for (auto& x : mk.words(opt + "_EXTRA_PATCHES")) {
      std::string f = pjoin(dir, replace_all(x, "${FILESDIR}", "files"));
      if (fs::exists(f)) patches.push_back(f);
    }
}

std::pair<std::string, std::string> Port::build_system() {
  Strs eco;
  for (auto& w : uses) {
    bool hit = false;
    for (const char* e : kEcosystem)
      if (w == e || starts(w, e)) hit = true;
    if (hit && w != "gl") eco.push_back(w);
  }
  if (contains(uses, "cmake") && eco.empty()) return {"cmake", ""};
  if (contains(uses, "meson")) {
    bool other = false;
    for (auto& e : eco)
      if (e != "meson") other = true;
    if (!other) return {"meson", ""};
  }
  if (!eco.empty()) return {"manual", "USES " + join(eco, ",")};
  if (!mk.get("GNU_CONFIGURE").empty()) return {"gnu_configure", ""};
  if (!mk.get("USE_GNOME").empty() || !mk.get("USE_QT").empty() || !mk.get("USE_KDE").empty() ||
      !mk.get("USE_XORG").empty() || !mk.get("USE_GL").empty())
    return {"manual", "USE_GNOME/QT/KDE/XORG/GL"};
  return {"make", ""};
}

std::vector<Port::Patchfile> Port::patchfiles() {
  std::vector<Patchfile> r;
  Strs sites = mk.words("PATCH_SITES");
  if (sites.empty()) sites = mk.words("MASTER_SITES");
  for (auto& w : mk.words("PATCHFILES")) {
    Patchfile pf;
    size_t c = w.find(':');
    pf.name = w.substr(0, c);
    if (c != std::string::npos && starts(w.substr(c + 1), "-p")) pf.strip = std::atoi(w.substr(c + 3).c_str());
    for (auto& d : distinfo)
      if (d.first == pf.name) pf.sha = d.second;
    for (auto& site : sites)
      if (starts(site, "http")) {
        pf.url = site + (ends(site, "/") ? "" : "/") + pf.name;
        break;
      }
    r.push_back(pf);
  }
  return r;
}

std::optional<Port::Distfile> Port::distfile() {
  if (distinfo.empty()) return std::nullopt;
  size_t di = 0;
  auto pfs = patchfiles();
  auto is_pf = [&](const std::string& n) {
    for (auto& f : pfs)
      if (f.name == n) return true;
    return false;
  };
  while (di + 1 < distinfo.size() &&
         (is_pf(distinfo[di].first) || ends(distinfo[di].first, ".asc") ||
          ends(distinfo[di].first, ".sig") || ends(distinfo[di].first, ".sign")))
    di++;
  const std::string& nm = distinfo[di].first;
  std::string url;
  if (!mk.get("USE_GITHUB").empty() && nm.find("_GH") != std::string::npos) {
    std::string acct = mk.get("GH_ACCOUNT");
    if (acct.empty()) acct = name;
    std::string proj = mk.get("GH_PROJECT");
    if (proj.empty()) proj = name;
    std::string tag = mk.get("GH_TAGNAME");
    if (tag.empty()) {
      std::string dv = mk.get("DISTVERSION");
      if (dv.empty()) dv = mk.get("PORTVERSION");
      tag = mk.get("DISTVERSIONPREFIX") + dv + mk.get("DISTVERSIONSUFFIX");
    }
    url = "https://codeload.github.com/" + acct + "/" + proj + "/tar.gz/" + tag;
  }
  return Distfile{nm, distinfo[di].second, url};
}

std::string Port::clean(const std::string& a) {
  return replace_all(replace_all(replace_all(a, "${PREFIX}", "/usr"), "${LOCALBASE}", "/usr"), "/usr/local", "/usr");
}

Strs Port::args(const std::string& var) {
  std::string text = clean(mk.get(var));
  bool ok;
  Strs r = shlex_split(text, &ok);
  return ok ? r : split_ws(text);  // quoted values stay one word
}

const Port::Hooks& Port::hook_shell(const std::string& system_in) {
  std::string system = system_in.empty() ? build_system().first : system_in;
  if (hooks_ && hooks_system_ == system) return *hooks_;
  Hooks h;
  std::set<std::string> onset(on.begin(), on.end());
  for (auto& t : mk.targets) {
    const std::string& tname = t.first;
    // ^((?:pre|post|do)-[a-z]+)(?:-([A-Z0-9_]+)-(on|off))?$
    size_t p;
    if (starts(tname, "pre-")) p = 4;
    else if (starts(tname, "post-")) p = 5;
    else if (starts(tname, "do-")) p = 3;
    else continue;
    size_t q = p;
    while (q < tname.size() && tname[q] >= 'a' && tname[q] <= 'z') q++;
    if (q == p) continue;
    std::string phase = tname.substr(0, q), opt, state;
    if (q < tname.size()) {
      if (tname[q] != '-') continue;
      size_t r = q + 1;
      while (r < tname.size() && ((tname[r] >= 'A' && tname[r] <= 'Z') ||
                                  (tname[r] >= '0' && tname[r] <= '9') || tname[r] == '_'))
        r++;
      if (r == q + 1 || r >= tname.size() || tname[r] != '-') continue;
      opt = tname.substr(q + 1, r - q - 1);
      state = tname.substr(r + 1);
      if (state != "on" && state != "off") continue;
    }
    if (!opt.empty() && (onset.count(opt) != 0) != (state == "on")) continue;
    if (ends(phase, "-test")) continue;  // the ports' own test suites are not run here
    static const char* const known[] = {
        "pre-patch", "post-patch", "pre-configure", "do-configure", "post-configure",
        "pre-build", "do-build", "post-build", "pre-install", "do-install", "post-install",
        "post-stage", "do-extract", "post-extract", "pre-extract"};
    bool k = false;
    for (const char* x : known)
      if (phase == x) k = true;
    if (!k) { h.problems.push_back("unknown hook " + tname); continue; }
    if (phase == "do-extract" || phase == "pre-extract") {
      h.problems.push_back("hook " + tname + " changes the source before the tree is unpacked");
      continue;
    }
    Translated tr = translate_hook(*this, t.second, system);
    if (!tr.ok) {
      h.problems.push_back(tname + ": " + tr.why);
    } else if (!tr.sh.empty()) {
      bool found = false;
      for (auto& o : h.out)
        if (o.first == phase) { o.second = strip(o.second + "\n" + tr.sh); found = true; }
      if (!found) h.out.emplace_back(phase, strip("\n" + tr.sh));
    }
  }
  hooks_ = h;
  hooks_system_ = system;
  return *hooks_;
}

Strs option_flags(Makefile& mk, const std::string& kind) {
  std::set<std::string> on;
  for (auto& w : mk.words("OPTIONS_DEFAULT")) on.insert(w);
  Strs opts = mk.words("OPTIONS_DEFINE"), d = mk.words("OPTIONS_DEFAULT"), all;
  opts.insert(opts.end(), d.begin(), d.end());
  for (auto& o : opts)
    if (!contains(all, o)) all.push_back(o);  // each option once, in order
  Strs out;
  auto add = [&](const Strs& v) { out.insert(out.end(), v.begin(), v.end()); };
  for (auto& opt : all) {
    bool state = on.count(opt) != 0;
    // a test option that pulls in a test framework as a build dependency (googletest) is left off: the framework is not part of the build environment
    if (state && (opt == "TEST" || opt == "TESTS") && !mk.get(opt + "_BUILD_DEPENDS").empty()) state = false;
    if (kind == "cmake") {
      for (auto& x : mk.words(opt + "_CMAKE_BOOL")) out.push_back("-D" + x + "=" + (state ? "ON" : "OFF"));
      for (auto& x : mk.words(opt + "_CMAKE_BOOL_OFF")) out.push_back("-D" + x + "=" + (state ? "OFF" : "ON"));
      add(mk.words(opt + (state ? "_CMAKE_ON" : "_CMAKE_OFF")));
    } else if (kind == "meson") {
      for (auto& x : mk.words(opt + "_MESON_TRUE")) out.push_back("-D" + x + "=" + (state ? "true" : "false"));
      for (auto& x : mk.words(opt + "_MESON_FALSE")) out.push_back("-D" + x + "=" + (state ? "false" : "true"));
      for (auto& x : mk.words(opt + "_MESON_ENABLED")) out.push_back("-D" + x + "=" + (state ? "enabled" : "disabled"));
      for (auto& x : mk.words(opt + "_MESON_DISABLED")) out.push_back("-D" + x + "=" + (state ? "disabled" : "enabled"));
      add(mk.words(opt + (state ? "_MESON_ON" : "_MESON_OFF")));
    } else if (kind == "configure") {
      for (auto& x : mk.words(opt + "_CONFIGURE_ENABLE")) out.push_back((state ? "--enable-" : "--disable-") + x);
      for (auto& x : mk.words(opt + "_CONFIGURE_WITH")) out.push_back((state ? "--with-" : "--without-") + x);
      add(mk.words(opt + (state ? "_CONFIGURE_ON" : "_CONFIGURE_OFF")));
    }
    if (kind == "make") {
      std::string text = mk.get(opt + (state ? "_MAKE_ARGS" : "_MAKE_ARGS_OFF"));
      bool ok = false;
      Strs w = text.find_first_of("\"'") != std::string::npos ? shlex_split(text, &ok) : Strs();  // a quoted value is one word
      add(ok ? w : mk.words(opt + (state ? "_MAKE_ARGS" : "_MAKE_ARGS_OFF")));
    }
  }
  return out;
}

std::vector<std::pair<std::string, std::string>> split_deps(Makefile& mk, const std::string& name) {
  std::vector<std::pair<std::string, std::string>> res;
  for (auto& w : mk.words(name)) {
    Strs parts = split_str(w, ":");
    if (parts.size() >= 2) res.emplace_back(parts[0], rstrip_ch(parts[1], '/'));
  }
  return res;
}

// ---- recipe -----------------------------------------------------------------------------------------------------------------------
static void append_base_pc_files(Strs& W, const Strs& uses) {
  W.push_back("mkdir -p \"$W/pc\"");  // base libraries have no .pc in the private pkg-config directory; describe them
  W.push_back("printf 'Name: zlib\\nDescription: zlib in base\\nVersion: 1.3.1\\nLibs: -lz\\n' > \"$W/pc/zlib.pc\"");
  for (auto& nl : std::vector<std::pair<std::string, std::string>>{{"libzstd", "zstd"}, {"liblzma", "lzma"}, {"libusb-1.0", "usb"}})
    W.push_back("printf 'Name: " + nl.first + "\\nDescription: in base\\nVersion: 1.0\\nLibs: -l" + nl.second + "\\n' > \"$W/pc/" + nl.first + ".pc\"");
  if (contains(uses, "ssl"))
    for (const char* n : {"openssl", "libssl", "libcrypto"})
      W.push_back(std::string("printf 'Name: ") + n + "\\nDescription: OpenSSL in base\\nVersion: 3.0.0\\nLibs: -lssl -lcrypto\\n' > \"$W/pc/" + n + ".pc\"");
  W.push_back("PKG_CONFIG_PATH=\"$W/pc${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}\"; export PKG_CONFIG_PATH");
}

static void append_binary_aliases(Strs& W, Makefile& mk) {
  std::vector<std::pair<std::string, std::string>> aliases;
  for (auto& a : mk.words("BINARY_ALIAS")) {
    size_t e = a.find('=');
    if (e != std::string::npos) aliases.emplace_back(a.substr(0, e), a.substr(e + 1));
  }
  if (aliases.empty()) return;
  W.push_back("mkdir -p \"$W/alias\"");
  for (auto& a : aliases) {
    std::string t = a.second == "${CC}" ? "cc" : a.second == "${CXX}" ? "c++" : a.second;
    W.push_back("ln -s \"$(command -v " + t + ")\" \"$W/alias/" + a.first + "\"");
  }
  W.push_back("PATH=\"$W/alias:$PATH\"; export PATH");
}

static void append_rln_helper(Strs& W, const Port::Hooks& hk) {
  bool rln = false;
  for (auto& o : hk.out)
    if (o.second.find("rln ") != std::string::npos) rln = true;
  if (!rln) return;
  // ${RLN} links inside the stage directory: the link target is the path the file will have once installed
  W.push_back("rln1() {");
  W.push_back("  case \"$1\" in /*) ;; *) ln -sf \"$1\" \"$2\"; return ;; esac");
  W.push_back("  sd=\"${1%/*}\"; dd=\"${2%/*}\"; rel=");
  W.push_back("  while [ \"${sd#\"$dd\"/}\" = \"$sd\" ] && [ \"$sd\" != \"$dd\" ]; do dd=\"${dd%/*}\"; rel=\"../$rel\"; done");
  W.push_back("  rest=\"${sd#\"$dd\"}\"; rest=\"${rest#/}\"");
  W.push_back("  ln -sf \"$rel${rest:+$rest/}${1##*/}\" \"$2\"");
  W.push_back("}");
  W.push_back("rln() {");
  W.push_back("  for last; do :; done");
  W.push_back("  if [ -d \"$last\" ]; then for s; do [ \"$s\" = \"$last\" ] || rln1 \"$s\" \"$last/${s##*/}\"; done; else rln1 \"$1\" \"$last\"; fi");
  W.push_back("}");
}

static void append_sub_files(Strs& W, Port& port) {
  for (auto& sf : port.mk.words("SUB_FILES")) {
    if (starts(sf, "pkg-")) continue;
    std::string src = pjoin(pjoin(port.dir, "files"), sf + ".in");
    if (!fs::exists(src)) continue;
    std::vector<std::pair<std::string, std::string>> subs = {
        {"PREFIX", "/usr"}, {"LOCALBASE", "/usr"}, {"DATADIR", "/usr/share/" + port.name},
        {"DOCSDIR", "/usr/share/doc/" + port.name}, {"EXAMPLESDIR", "/usr/share/examples/" + port.name},
        {"ETCDIR", "/usr/etc/" + port.name}, {"PORTNAME", port.name}, {"PORTVERSION", ""},
        {"WWWDIR", "/usr/share/" + port.name}};
    std::string pv = port.mk.get("PORTVERSION");
    if (pv.empty()) pv = port.mk.get("DISTVERSION");
    for (auto& s : subs)
      if (s.first == "PORTVERSION") s.second = pv;
    for (auto& kv : port.args("SUB_LIST")) {
      size_t e = kv.find('=');
      if (e == std::string::npos) continue;
      std::string k = kv.substr(0, e), v = Port::clean(kv.substr(e + 1));
      bool found = false;
      for (auto& s : subs)
        if (s.first == k) { s.second = v; found = true; }
      if (!found) subs.emplace_back(k, v);
    }
    std::string body = read_text(src);
    for (auto& s : subs) body = replace_all(body, "%%" + s.first + "%%", s.second);
    W.push_back("cat > \"$W/" + sf + "\" <<'PORTGEN_EOF'\n" + (ends(body, "\n") ? body : body + "\n") + "PORTGEN_EOF");
  }
}

std::string Port::recipe(const std::string& system, const std::string& dest,
                         const std::vector<std::pair<std::string, std::string>>& links) {
  Hooks hk = hook_shell(system);
  std::map<std::string, std::string> hooks(hk.out.begin(), hk.out.end());
  Strs W = {"set -eu", "PATH=\"$PATH:/usr/local/bin\"; export PATH", "OUT=\"$(cd \"$STAGE_OUT\" && pwd)\"",
            "W=\"$(mktemp -d \"${TMPDIR:-/tmp}/" + name + "-build.XXXXXX\")\"", "trap 'rm -rf \"$W\"' EXIT", "export TMPDIR=\"$W\"",
            ". build/rules/dep_env.sh", "unset SRCS",  // the rule exports its source list as SRCS, which a BSD makefile reads as its own
            "cp -RL " + dest + "/src \"$W/src\"", "chmod -R u+w \"$W/src\"",
            "cd \"$W/src\"",
            "GM=gmake", "command -v \"$GM\" >/dev/null 2>&1 || GM=/usr/local/bin/gmake"};
  // a plain-make port whose USES lack gmake has a BSD makefile (.include <bsd.prog.mk>): the base make, not GNU make
  if (system == "make" && !contains(uses, "gmake")) { W.pop_back(); W.back() = "GM=make"; }
  if (files_used) W.insert(W.begin() + 10, "cp -RL " + dest + "/files \"$W/files\"");  // before the cd into the tree
  append_base_pc_files(W, uses);
  append_binary_aliases(W, mk);
  for (auto& l : links) {  // symlinks that loop or point at directories were dropped from the tree (Bazel's glob cannot follow them)
    std::string d = dirname_(l.first);
    W.push_back("mkdir -p " + shq(d.empty() ? "." : d) + " && ln -s " + shq(l.second) + " " + shq(l.first));
  }
  append_rln_helper(W, hk);
  {
    std::string sub = mk.get("WRKSRC_SUBDIR");
    if (!sub.empty()) W.push_back("cd " + shq(sub));
  }
  append_sub_files(W, *this);
  Strs env;
  {
    Strs ws = args("CONFIGURE_ENV"), w2 = args("MAKE_ENV");
    ws.insert(ws.end(), w2.begin(), w2.end());
    for (auto& w : ws) {
      size_t e = w.find('=');
      if (e != std::string::npos && w.find('$') == std::string::npos)
        env.push_back(w.substr(0, e) + "=" + shq(w.substr(e + 1)));
    }
  }
  for (const char* k : {"CFLAGS", "CXXFLAGS", "LDFLAGS", "CPPFLAGS"}) {
    std::string v = clean(mk.get(k));
    if (!v.empty() && v.find('$') == std::string::npos)
      W.push_back(std::string("export ") + k + "=\"${" + k + ":-} " + v + "\"");
  }
  W.push_back("mkdir -p \"$OUT/usr/bin\" \"$OUT/usr/sbin\" \"$OUT/usr/lib\" \"$OUT/usr/libexec\" \"$OUT/usr/include\" \"$OUT/usr/share/man/man1\" \"$OUT/usr/share/man/man3\" \"$OUT/usr/share/man/man5\" \"$OUT/usr/share/man/man8\" \"$OUT/usr/libdata/pkgconfig\"");
  W.push_back("for l in ja ru de fr it; do mkdir -p \"$OUT/usr/share/man/$l/man1\"; done");
  Strs mav = args("MAKE_ARGS");
  for (auto& a : option_flags(mk, "make")) mav.push_back(clean(a));
  Strs q;
  for (auto& x : mav) {
    // CFLAGS="${CFLAGS} -static": a make variable that extends itself.  Left to make it recurses; the shell takes the value from the environment.
    size_t eq = x.find('=');
    if (eq != std::string::npos && eq > 0 && x.find("${" + x.substr(0, eq) + "}") != std::string::npos &&
        x.find_first_of("\"'`\\") == std::string::npos) {
      std::string n = x.substr(0, eq);
      q.push_back(n + "=\"" + replace_all(x.substr(eq + 1), "${" + n + "}", "${" + n + ":-}") + "\"");
    } else {
      q.push_back(shq(x));
    }
  }
  std::string margs = join(q, " ");
  std::string install_target = mk.get("INSTALL_TARGET");
  if (install_target.empty()) install_target = "install";
  bool no_build = !mk.get("NO_BUILD").empty();

  bool env_destdir = false;
  auto quote_all = [](const Strs& v) { Strs o; for (auto& x : v) o.push_back(shq(x)); return join(o, " "); };
  auto step = [&](const char* n, const Strs& def) -> Strs {
    auto it = hooks.find(n);
    return it != hooks.end() ? Strs{it->second} : def;
  };
  auto add = [&](const Strs& v) { W.insert(W.end(), v.begin(), v.end()); };
  auto hooked = [&](std::initializer_list<const char*> ns) {
    for (auto n : ns) {
      auto it = hooks.find(n);
      if (it != hooks.end()) W.push_back(it->second);
    }
  };
  hooked({"post-extract", "pre-patch", "post-patch", "pre-configure"});
  if (system == "cmake") {
    Strs extra;
    if (contains(uses, "ssl")) extra.push_back("-DOPENSSL_ROOT_DIR=/usr");
    for (auto& x : args("CMAKE_ARGS")) extra.push_back(x);
    for (auto& x : mk.words("CMAKE_ON")) extra.push_back("-D" + x + "=ON");
    for (auto& x : mk.words("CMAKE_OFF")) extra.push_back("-D" + x + "=OFF");
    for (auto& x : option_flags(mk, "cmake")) extra.push_back(x);
    add(step("do-configure", {"mkdir \"$W/b\"", "cmake -S . -B \"$W/b\" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_INSTALL_LIBDIR=lib " + quote_all(extra) + " >cmake.log 2>&1 || { tail -40 cmake.log; exit 1; }"}));
    hooked({"post-configure", "pre-build"});
    add(step("do-build", no_build ? Strs{} : Strs{"cmake --build \"$W/b\" -j\"${JOBS:-4}\" >build.log 2>&1 || { tail -40 build.log; exit 1; }"}));
    hooked({"post-build", "pre-install"});
    add(step("do-install", {"DESTDIR=\"$OUT\" cmake --install \"$W/b\" >install.log 2>&1 || { tail -40 install.log; exit 1; }"}));
  } else if (system == "meson") {
    Strs extra = args("MESON_ARGS");
    for (auto& x : mk.words("MESON_TRUE")) extra.push_back("-D" + x + "=true");
    for (auto& x : mk.words("MESON_FALSE")) extra.push_back("-D" + x + "=false");
    for (auto& x : option_flags(mk, "meson")) extra.push_back(x);
    add(step("do-configure", {"meson setup \"$W/b\" . --prefix=/usr --libdir=lib --buildtype=release --wrap-mode=nodownload " + quote_all(extra) + " >meson.log 2>&1 || { tail -40 meson.log; exit 1; }"}));
    hooked({"post-configure", "pre-build"});
    add(step("do-build", no_build ? Strs{} : Strs{"ninja -C \"$W/b\" -j \"${JOBS:-4}\" >build.log 2>&1 || { tail -40 build.log; exit 1; }"}));
    hooked({"post-build", "pre-install"});
    add(step("do-install", {"DESTDIR=\"$OUT\" meson install -C \"$W/b\" --no-rebuild >install.log 2>&1 || { tail -40 install.log; exit 1; }"}));
  } else if (system == "gnu_configure") {
    Strs extra = args("CONFIGURE_ARGS");
    for (auto& a : option_flags(mk, "configure")) extra.push_back(clean(a));
    // automake in gnu mode insists on these files: touch the ones the source tree lacks (known only once it is unpacked)
    std::string gnu_files;
    if (contains(uses, "autoreconf") && !src_dir.empty())
      for (const char* f : {"ChangeLog", "NEWS", "README", "AUTHORS"})
        if (!fs::exists(src_dir + "/" + f)) gnu_files += std::string(gnu_files.empty() ? "" : " ") + f;
    Strs pre = contains(uses, "autoreconf")
                   ? Strs{(gnu_files.empty() ? std::string() : "touch " + gnu_files + "; ") + "autoreconf -fi >autoreconf.log 2>&1 || { tail -40 autoreconf.log; exit 1; }"}
                   : Strs{"find . -name aclocal.m4 -exec touch {} +; sleep 1; find . -name configure -exec touch {} +; sleep 1; find . \\( -name Makefile.in -o -name config.h.in -o -name stamp-h.in \\) -exec touch {} +; sleep 1; find . -type f \\( -name \"*.[1-8]\" -o -name \"*.info\" \\) -exec touch {} +"};
    W.push_back("export MAKEINFO=true TEXI2DVI=true TEXI2PDF=true");  // documentation tools are not part of the build environment
    W.push_back("export CFLAGS=\"${CFLAGS:-} -std=gnu17 -Wno-error=incompatible-pointer-types -Wno-error=int-conversion\"");  // old C (K&R declarations, hidden BSD functions) breaks under the default C23 of a current clang
    Strs cfg = pre;
    cfg.push_back((env.empty() ? std::string() : join(env, " ") + " ") + "./configure --prefix=/usr --mandir=/usr/share/man --infodir=/usr/share/info --disable-static --enable-shared " + quote_all(extra) + " >configure.log 2>&1 || { tail -40 configure.log; exit 1; }");
    add(step("do-configure", cfg));
    hooked({"post-configure", "pre-build"});
    add(step("do-build", no_build ? Strs{} : Strs{"\"$GM\" -j\"${JOBS:-4}\" MAKEINFO=true TEXI2DVI=true TEXI2PDF=true A2X=true " + mk.get("ALL_TARGET") + " " + margs + " >make.log 2>&1 || { tail -40 make.log; exit 1; }"}));
    hooked({"post-build", "pre-install"});
    add(step("do-install", {"\"$GM\" " + install_target + " DESTDIR=\"$OUT\" MAKEINFO=true TEXI2DVI=true TEXI2PDF=true A2X=true " + margs + " >install.log 2>&1 || { tail -40 install.log; exit 1; }"}));
    W.push_back("find \"$OUT\" -name '*.la' -delete");
  } else {  // plain make
    // -std goes in CC, not CFLAGS: a makefile that compiles C++ with CFLAGS rejects it
    if (!contains(uses, "gmake")) W.push_back("export LOCALBASE=/usr");
    // a plain makefile installs with install(1) into directories that the port's mtree would have made
    W.push_back("mkdir -p \"$OUT/usr/etc/rc.d\" \"$OUT/usr/etc/devd\" \"$OUT/usr/local/bin\" \"$OUT/usr/local/sbin\" \"$OUT/usr/local/etc/rc.d\" \"$OUT/usr/local/share\" \"$OUT/usr/local/man/man8\"");
    // MAKE_ENV: variables the port's Makefile reads from the environment, with the stage directory spelled the way this recipe does
    for (auto& w : args("MAKE_ENV")) {
      size_t e = w.find('=');
      if (e == std::string::npos || w.find("${") != std::string::npos) continue;
      if (w.substr(0, e) == "DESTDIR") env_destdir = true;
      W.push_back("export " + w.substr(0, e) + "=\"" + replace_all(w.substr(e + 1), "$STAGE_OUT", "$OUT") + "\"");
    }
    Strs cfg;
    if (!mk.get("HAS_CONFIGURE").empty()) {  // a hand-written ./configure script (not autoconf's conventions): run it with the port's own arguments
      Strs ca = args("CONFIGURE_ARGS");
      bool has_prefix = false;
      for (auto& a : ca)
        if (starts(a, "--prefix")) has_prefix = true;
      if (!has_prefix) ca.insert(ca.begin(), "--prefix=/usr");  // the port's framework would have it install under its own prefix; ours is /usr
      cfg.push_back((env.empty() ? std::string() : join(env, " ") + " ") + "./configure " + quote_all(ca) + " >configure.log 2>&1 || { tail -40 configure.log; exit 1; }");
    }
    add(step("do-configure", cfg));
    hooked({"post-configure", "pre-build"});
    // the base make installs with -o root -g wheel (BINOWN...): the build user owns the staged files instead
    if (!contains(uses, "gmake")) {
      for (const char* x : {"BINOWN", "LIBOWN", "SHAREOWN", "MANOWN", "DOCOWN"}) margs += std::string(" ") + x + "=\"$(id -un)\"";
      for (const char* x : {"BINGRP", "LIBGRP", "SHAREGRP", "MANGRP", "DOCGRP"}) margs += std::string(" ") + x + "=\"$(id -gn)\"";
    }
    margs += " CC=\"cc -std=gnu17 -Wno-error=incompatible-pointer-types -Wno-error=int-conversion\"";
    add(step("do-build", no_build ? Strs{} : Strs{"\"$GM\" -j\"${JOBS:-4}\" " + mk.get("ALL_TARGET") + " PREFIX=/usr CXX=c++ " + margs + " >make.log 2>&1 || { tail -40 make.log; exit 1; }"}));
    hooked({"post-build", "pre-install"});
    add(step("do-install", {"\"$GM\" " + install_target + " PREFIX=/usr" + (env_destdir ? "" : " DESTDIR=\"$OUT\"") + " " + margs + " >install.log 2>&1 || { tail -40 install.log; exit 1; }"}));
  }
  hooked({"post-install", "post-stage"});
  // a library or program linked against a dependency's stage directory carries that build-tree path in its RUNPATH, which the Nix packager rejects
  // (build/nix/stage.py check_runpaths): remove those entries, keep the others
  add({"if command -v patchelf >/dev/null 2>&1; then",
       "  find \"$OUT\" -type f \\( -perm -u+x -o -name \"*.so*\" \\) | while read -r f; do",
       "    rp=\"$(patchelf --print-rpath \"$f\" 2>/dev/null || true)\"",
       "    case \"$rp\" in *bazel-out/*|*-build.*) new=\"$(printf \"%s\" \"$rp\" | tr \":\" \"\\n\" | grep -v -e \"bazel-out/\" -e \"-build\\.\" | paste -sd: - || true)\"; chmod u+w \"$f\"; if [ -n \"$new\" ]; then patchelf --set-rpath \"$new\" \"$f\"; else patchelf --remove-rpath \"$f\"; fi ;; esac",
       "  done",
       "fi"});
  add({"find \"$OUT\" -type d -empty -delete 2>/dev/null || true",
       "if [ -d \"$OUT/usr/lib/pkgconfig\" ]; then mkdir -p \"$OUT/usr/libdata\"; mv \"$OUT/usr/lib/pkgconfig\" \"$OUT/usr/libdata/pkgconfig\"; fi",
       // a makefile that hard-codes /usr/local (BINDIR?=/usr/local/sbin) installed there although PREFIX=/usr was asked for: it moves to /usr
       "if [ -d \"$OUT/usr/local\" ] && [ \"" + system + "\" = make ]; then (set -o pipefail; (cd \"$OUT/usr/local\" && tar cf - .) | (cd \"$OUT/usr\" && tar xf -)); rm -rf \"$OUT/usr/local\"; fi",
       "if [ -d \"$OUT/usr/local\" ]; then echo \"installed under /usr/local; the recipe must use /usr\" >&2; exit 1; fi"});
  return join(W, "\n");
}

// ---- manifest and labels ----------------------------------------------------------------------------------------------------------
static std::vector<Strs> csv_rows(const std::string& text) {  // csv.reader(delimiter="\t"), quotechar '"'
  std::vector<Strs> rows;
  Strs row;
  std::string f;
  bool inq = false, any = false;
  for (size_t i = 0; i < text.size(); i++) {
    char c = text[i];
    if (inq) {
      if (c == '"') {
        if (i + 1 < text.size() && text[i + 1] == '"') { f += '"'; i++; }
        else inq = false;
      } else {
        f += c;
      }
    } else if (c == '"' && f.empty()) { inq = true; any = true; }
    else if (c == '\t') { row.push_back(f); f.clear(); any = true; }
    else if (c == '\n') {
      if (any || !f.empty()) { row.push_back(f); rows.push_back(row); }
      else rows.push_back(Strs());
      row.clear(); f.clear(); any = false;
    } else {
      f += c; any = true;
    }
  }
  if (any || !f.empty()) { row.push_back(f); rows.push_back(row); }
  return rows;
}

Manifest load_manifest(const std::string& path) {
  Manifest m;
  auto rows = csv_rows(read_text(path));
  if (rows.empty()) return m;
  Strs head = rows[0];
  for (size_t r = 1; r < rows.size(); r++) {
    if (rows[r].empty()) continue;  // DictReader skips blank rows
    std::map<std::string, std::string> row;
    for (size_t c = 0; c < head.size(); c++) row[head[c]] = c < rows[r].size() ? rows[r][c] : "";
    m[row["origin"]] = row;
  }
  return m;
}

static bool is_name_start(const std::string& t, size_t i, size_t* after, std::string* value) {  // \(\s*name\s*=\s*"([^"]+)" at t[i] == '('; sets *after past the closing quote
  size_t p = i + 1;
  auto skip = [&]() { while (p < t.size() && isws(t[p])) p++; };
  skip();
  if (t.compare(p, 4, "name") != 0) return false;
  p += 4;
  skip();
  if (p >= t.size() || t[p] != '=') return false;
  p++;
  skip();
  if (p >= t.size() || t[p] != '"') return false;
  p++;
  size_t q = t.find('"', p);
  if (q == std::string::npos || q == p) return false;
  *after = q + 1;
  *value = t.substr(p, q - p);
  return true;
}

std::optional<std::string> label_for(const std::string& tree, const Manifest& manifest, const std::string& origin) {
  Strs cands;
  auto r = manifest.find(origin);
  if (r != manifest.end()) cands.push_back(r->second.at("monorepo_pkg"));
  cands.push_back("pkgs/" + origin);
  for (auto& c : cands) {
    std::string b = pjoin(pjoin(tree, c), "BUILD.bazel");
    if (!fs::exists(b)) continue;
    std::string text = read_text(b);
    std::optional<std::string> found;
    for (size_t i = 0; i < text.size() && !found; i++) {
      for (const char* kw : {"upstream_build", "daemonarchy_pkg", "cc_pkg"}) {
        size_t n = std::strlen(kw), after;
        std::string val;
        if (text.compare(i, n, kw) == 0 && i + n < text.size() && text[i + n] == '(' &&
            is_name_start(text, i + n, &after, &val)) {
          found = val;
          break;
        }
      }
    }
    if (!found) {
      bool wrapper = false;  // \bport\(\s*name\s*=\s*"pkg"
      for (size_t i = 0; i + 5 <= text.size() && !wrapper; i++) {
        if (text.compare(i, 5, "port(") != 0 || (i > 0 && word_ch(text[i - 1]))) continue;
        size_t after;
        std::string val;
        if (is_name_start(text, i + 4, &after, &val) && val == "pkg") wrapper = true;
      }
      if (wrapper) return "//" + c + ":pkg";
      continue;
    }
    std::string base = basename_(c);
    return "//" + c + (*found == base ? "" : ":" + *found);
  }
  return std::nullopt;
}

// ---- build_text -------------------------------------------------------------------------------------------------------------------
static Strs own_deps(const std::string& tree, const std::string& label, int depth = 0) {
  std::string pkg = split_str(label.substr(2), ":")[0];
  std::string text;
  try { text = read_text(pjoin(pjoin(tree, pkg), "BUILD.bazel")); } catch (std::exception&) { return {}; }
  Strs res;
  size_t a = text.find("\n    deps = [");
  if (a != std::string::npos) {
    size_t s = a + std::strlen("\n    deps = [");
    size_t e = text.find("],\n", s);
    if (e != std::string::npos) {
      std::string body = text.substr(s, e - s);
      for (size_t i = 0; i < body.size(); i++) {
        if (body[i] != '"') continue;
        size_t q = body.find('"', i + 1);
        if (q == std::string::npos) break;
        std::string v = body.substr(i + 1, q - i - 1);
        if (starts(v, "//pkgs/") && v.size() > 7) res.push_back(v);
        i = q;
      }
    }
  }
  Strs all = res;
  if (depth < 3)
    for (auto& r : res) {
      Strs d = own_deps(tree, r, depth + 1);
      all.insert(all.end(), d.begin(), d.end());
    }
  return all;
}

std::string build_text(Port& port, const std::string& system, const std::string& dest,
                       const std::string& tree, const Manifest& manifest,
                       const std::vector<std::pair<std::string, std::string>>& links,
                       Strs* deps_out, Strs* missing_out) {
  Strs deps, missing;
  std::vector<std::pair<std::string, std::string>> pairs;
  for (const char* var : {"LIB_DEPENDS", "BUILD_DEPENDS", "RUN_DEPENDS"}) {
    auto p = split_deps(port.mk, var);
    pairs.insert(pairs.end(), p.begin(), p.end());
    for (auto& opt : port.on) {
      auto o = split_deps(port.mk, opt + "_" + var);
      pairs.insert(pairs.end(), o.begin(), o.end());
    }
  }
  for (auto& pr : pairs) {
    auto lab = label_for(tree, manifest, pr.second);
    if (lab && !contains(deps, *lab)) deps.push_back(*lab);
    else if (!lab && !contains(missing, pr.second)) missing.push_back(pr.second);
  }
  auto norm = [](const std::string& l) {  // //pkgs/a/b:b is //pkgs/a/b
    size_t c = l.find(':');
    if (c == std::string::npos) return l;
    std::string pkg = l.substr(0, c), tgt = l.substr(c + 1);
    return (tgt.empty() || tgt == basename_(pkg)) ? pkg : l;
  };
  for (auto& d : deps) d = norm(d);
  for (auto d : Strs(deps))
    for (auto& t : own_deps(tree, d))
      if (!contains(deps, norm(t))) deps.push_back(norm(t));
  port.mk.get("LICENSE");
  std::string head = "# " + port.name + " " + port.version + ", unpacked in src/ (SOURCE.json), built with the recipe below against the dependency roots, staged under /usr.\n";
  head += std::string("# ") + kGeneratedMark + " from the port " + port.origin + " (" + system + "); a first draft that the farm build confirms or fixes.\n";
  const auto& hs = port.hook_shell();
  if (!hs.out.empty()) {
    Strs names;
    for (auto& o : hs.out) names.push_back(o.first);
    std::sort(names.begin(), names.end());
    head += "# Port hooks carried into the recipe: " + join(names, " ") + "\n";
  }
  if (!hs.problems.empty()) {  // gen --ignore-hooks: the hooks that could not be translated are not carried; the farm build shows whether they mattered
    head += "# Port hooks left out (not translatable, reviewed by hand):";
    for (auto& pr : hs.problems) head += " [" + pr + "]";
    head += "\n";
  }
  if (!missing.empty()) head += "# Dependencies not in the monorepo yet (the host provides them for now): " + join(missing, " ") + "\n";
  std::string pn = basename_(dest);  // the label is //pkgs/<category>/<dir>, so the target is named after the directory
  std::string out = head + "load(\"//build/nix:defs.bzl\", \"nix_pkg\")\nload(\"//build/rules:pkg.bzl\", \"upstream_build\")\n\npackage(default_visibility = [\"//visibility:public\"])\n\nupstream_build(\n";
  out += "    name = " + jstr(pn) + ",\n    aliases = [" + jstr(port.name != pn ? port.name : pn) + "],\n    build_system = " + jstr(system) + ",\n";
  port.src_dir = pjoin(tree, dest) + "/src";
  out += "    cmd = \"\"\"\n" + replace_all(port.recipe(system, dest, links), "\\", "\\\\") + "\n\"\"\",\n";
  out += "    origin = " + jstr(port.origin) + ",\n    owner = " + jstr(pn) + ",\n    pname = " + jstr(pn) + ",\n";
  out += std::string("    srcs = glob([\"src/**\"") + (port.files_used ? ", \"files/**\"" : "") + "]) + [\"//build/rules:dep_env.sh\"],\n    stratum = \"app\",\n    version = " + jstr(port.version) + ",\n";
  if (!deps.empty()) {
    Strs q;
    for (auto& d : deps) q.push_back(jstr(d));
    out += "    deps = [" + join(q, ", ") + "],\n";
  }
  out += ")\n";
  // The Nix package of this component: Bazel emits it from the staged tree (build/nix/defs.bzl).
  out += "\nnix_pkg(\n    name = " + jstr(pn + "_nix") + ",\n    pkg = \":" + pn + "\",\n)\n";
  *deps_out = deps;
  *missing_out = missing;
  return out;
}

}  // namespace portgen
