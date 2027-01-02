// SPDX-License-Identifier: BSD-2-Clause
// The step view, and build/rules/steps.sh against a scripted recipe: it must record the steps and change nothing about the recipe.
#include <cstdlib>

#include "components.hpp"
#include "steps.hpp"
#include "testutil.hpp"

using namespace tu;

TEST(events_are_read_from_complete_lines_and_shown_once) {
  long long used = 0;
  const std::string text = "0\t@\tr-amd64-1\n100\t//a:a\tprepare\n101\t//a:a\tbuild\n102\t//a:a\tins";
  auto ev = steps::parse(text, &used);
  CHECK_EQ(used, static_cast<long long>(text.rfind('\n') + 1));
  steps::View v(2);
  auto lines = v.feed({ev.begin(), ev.end()}, "w1", 101);
  CHECK_EQ(lines.size(), 2u);
  CHECK_EQ(lines[0], std::string("===> [0/2] //a:a: prepare (w1, 0s)"));
  CHECK_EQ(lines[1], std::string("===> [0/2] //a:a: build (w1, 1s)"));
  CHECK_EQ(v.feed({ev.begin(), ev.end()}, "w1", 130).size(), 0u);   // read again: not said again
  CHECK_EQ(v.summary(161), std::string("---- 0/2 done; 1 running: //a:a build 1m01s (w1)"));
  auto done = v.finished("//a:a", true, 162);
  CHECK_EQ(done[0], std::string("===> [1/2] //a:a: done (w1, 1m02s)"));
  CHECK_EQ(v.finished("//b:b", true, 162).size(), 0u);   // cached: counted, not announced
  CHECK_EQ(v.done(), 2u);
  CHECK_EQ(v.summary(200), std::string(""));
}

TEST(a_failed_package_names_the_step_it_failed_in) {
  steps::View v;
  v.feed({{10, "//a:a", "configure"}}, "", 10);
  CHECK_EQ(v.finished("//a:a", false, 75)[0], std::string("===> [1/?] //a:a: FAILED (1m05s, in configure)"));
}

TEST(components_are_the_package_rules_and_the_programs) {
  auto c = components::parse("upstream_build rule //pkgs/a:a\ncc_binary rule //pkgs/core/cat:cat\ncc_binary rule //pkgs/core/cat:cat_test\ncc_binary rule //tests/x:y\nfilegroup rule //pkgs/core/cat:man\nupstream_build rule //.claude/worktrees/x/pkgs/a:a\n", false);
  CHECK_EQ(c.size(), 2u);
  CHECK_EQ(c[0].label, std::string("//pkgs/a:a"));
  CHECK_EQ(c[1].name, std::string("cat"));
  CHECK(components::matches(c[1], {"ca*"}));
  CHECK(components::matches(c[1], {"//pkgs/core/*"}));
  CHECK(!components::matches(c[1], {"ls", "//pkgs/devel/*"}));
}

TEST(steps_sh_records_the_steps_and_leaves_the_recipe_alone) {
  if (access("/bin/bash", X_OK) != 0 && access("/usr/local/bin/bash", X_OK) != 0) return;
  TmpDir td;
  const std::string root = td.path + "/ob", cwd = root + "/sandbox/x/1/execroot/_main", script = td.path + "/recipe.sh";
  CHECK_EQ(system(("mkdir -p " + cwd + " " + td.path + "/bin").c_str()), 0);
  const char* srcdir = getenv("TEST_SRCDIR");
  const std::string steps_sh = std::string(srcdir ? srcdir : ".") + "/_main/build/rules/steps.sh";
  std::ofstream(script) << "set -eu\n. " << steps_sh << "\n"
                        << "W=$(mktemp -d \"${TMPDIR:-/tmp}/x.XXXXXX\"); trap 'rm -rf \"$W\"' EXIT; export TMPDIR=\"$W\"\n"
                        << "for t in cmake gmake patch patchelf; do printf '#!/bin/sh\\necho tool $*\\n' >" << td.path << "/bin/$t; chmod +x " << td.path << "/bin/$t; done\n"
                        << "PATH=" << td.path << "/bin:$PATH\n"
                        << "GM=gmake\n"
                        << "patch -p1 >\"$W/patch.log\" 2>&1\n"
                        << "cmake -S . -B b >\"$W/cmake.log\" 2>&1\n"
                        << "\"$GM\" -j4 >\"$W/build.log\" 2>&1\n"
                        << "DESTDIR=/x \"$GM\" install >\"$W/install.log\" 2>&1\n"
                        << "patchelf --remove-rpath a\n"
                        << "echo captured=$(echo value)\n"
                        << "sleep 2\n_step_done\nexit 7\n";
  const int rc = system(("cd " + cwd + " && STEP_LABEL=//a:b bash " + script + " >" + td.path + "/stdout 2>&1; echo $? >" + td.path + "/rc; sleep 3").c_str());
  CHECK_EQ(rc, 0);
  CHECK_EQ(slurp(td.path + "/rc"), std::string("7\n"));                       // the recipe's own exit status
  CHECK(slurp(td.path + "/stdout").find("captured=value") != std::string::npos);
  long long used = 0;
  std::string seen;
  for (const auto& e : steps::parse(slurp(root + "/steps.events"), &used)) { CHECK_EQ(e.label, std::string("//a:b")); seen += e.step + " "; }
  CHECK_EQ(seen, std::string("prepare patch configure build install package done "));
  const std::string out = slurp(root + "/steps.out");
  CHECK(out.find("//a:b| captured=value") != std::string::npos);
  CHECK(out.find("//a:b| tool -j4") != std::string::npos);                    // from a private log the recipe then removed
}

TEST(steps_sh_fails_a_recipe_that_installs_nothing) {
  if (access("/bin/bash", X_OK) != 0 && access("/usr/local/bin/bash", X_OK) != 0) return;
  TmpDir td;
  const char* srcdir = getenv("TEST_SRCDIR");
  const std::string steps_sh = std::string(srcdir ? srcdir : ".") + "/_main/build/rules/steps.sh";
  auto run = [&](const std::string& recipe) {
    std::ofstream(td.path + "/recipe.sh") << "set -eu\nmkdir -p \"$STAGE_OUT\"\n. " << steps_sh << "\n" << recipe << "\n_step_done\n";
    const int rc = system(("cd " + td.path + " && rm -rf out && STAGE_OUT=out bash recipe.sh >log 2>&1").c_str());
    return rc == 0;
  };
  CHECK(!run(":"));
  CHECK(slurp(td.path + "/log").find("installed nothing") != std::string::npos);
  CHECK(!run("mkdir -p \"$STAGE_OUT/usr/lib\""));            // directories only
  CHECK(run("echo x >\"$STAGE_OUT/file\"; cd /"));           // the recipe may leave its directory
  CHECK(run("ln -s elsewhere \"$STAGE_OUT/link\""));
}

TEST_MAIN()
