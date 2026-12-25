-- Tests of build/fetch/genindex.lua and that the committed pkgs/INDEX is fresh.
local G = dofile("build/fetch/genindex.lua")

local function sh(s) return "'" .. (s:gsub("'", "'\\''")) .. "'" end
local failures = 0
local function check(cond, what)
  if not cond then failures = failures + 1; io.stderr:write("FAIL: " .. what .. "\n") end
end
local function tmpdir() local h = io.popen("mktemp -d"); local d = h:read("l"); h:close(); return d end
local function write(root, rel, text)
  os.execute("mkdir -p " .. sh(root .. "/" .. (rel:match("^(.*)/[^/]*$") or ".")))
  local f = assert(io.open(root .. "/" .. rel, "wb")); f:write(text); f:close()
end
local function tree()
  local d = tmpdir()
  write(d, "pkgs/net/tcpdump/BUILD.bazel", "# dump traffic\nx\n")
  write(d, "pkgs/core/ls/BUILD.bazel", "x\n")
  write(d, "pkgs/core/tab/BUILD.bazel", "# Copyright someone\n# SPDX-License-Identifier: BSD\n# the\ttab\nx\n")
  write(d, "build/fetch/taxonomy-map.tsv",
        "current\tnew\tcategory\tkind\torigin\trationale\n" ..
        "pkgs/net/tcpdump\tpkgs/net/tcpdump\tnet\tport\tnet/tcpdump\t\n" ..
        "pkgs/core/ls\tpkgs/core/ls\tcore\tbase\tsrc:bin/ls\tDEFAULT list files\n")
  return d
end
local function run(args)
  local real = print
  _G.print = function() end
  local rc = G.main(args)
  _G.print = real
  return rc
end
local function split(line) local t = {}; for f in (line .. "\t"):gmatch("([^\t]*)\t") do t[#t + 1] = f end; return t end

do  -- the lines: identity, origin, default, description
  local d = tree()
  write(d, "closure.txt", "# the default set\n//pkgs/core/ls:ls  # one label\n")
  local out = io.open(d .. "/INDEX", "wb")
  out:close()
  check(run({"--root", d, "--out", d .. "/INDEX", "--closure", d .. "/closure.txt"}) == 0, "generates")
  local lines = {}
  for l in io.lines(d .. "/INDEX") do lines[#lines + 1] = l end
  local function eq(a, b) return table.concat(a, "|") == table.concat(b, "|") end
  check(#lines == 4, "header and three components: " .. #lines)
  check(eq(split(lines[2]), {"core/ls", "//pkgs/core/ls", "freebsd-src:bin/ls", "src:bin/ls", "default", "list files"}), "ls line: " .. lines[2])
  check(eq(split(lines[3]), {"core/tab", "//pkgs/core/tab", "daemonarchy:pkgs/core/tab", "", "", "the tab"}), "tab line: " .. lines[3])
  check(eq(split(lines[4]), {"net/tcpdump", "//pkgs/net/tcpdump", "freebsd-ports:net/tcpdump", "net/tcpdump", "", "dump traffic"}), "tcpdump line: " .. lines[4])
  os.execute("rm -rf " .. sh(d))
end

do  -- --check: stale until generated, stale again when a component appears
  local d = tree()
  local real_stderr = io.stderr
  check(run({"--root", d, "--check"}) == 1, "a missing INDEX is stale")
  check(run({"--root", d}) == 0, "generate")
  check(run({"--root", d, "--check"}) == 0, "fresh after generating")
  write(d, "pkgs/net/new/BUILD.bazel", "x\n")
  check(run({"--root", d, "--check"}) == 1, "a new component makes it stale")
  os.execute("rm -rf " .. sh(d))
end

do  -- the committed pkgs/INDEX is fresh (only where the checkout is whole)
  local f = io.open("pkgs/INDEX", "rb")
  if f then
    f:close()
    check(run({"--root", ".", "--check"}) == 0, "pkgs/INDEX is stale: rerun lua5.4 build/fetch/genindex.lua")
  end
end

if failures > 0 then os.exit(1) end
print("ok")
