-- Tests of build/closure/check_labels.lua on small synthetic trees (the repository label check; MONO-001).
local T = dofile("build/closure/check_labels.lua")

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
local function read(path) local f = assert(io.open(path, "rb")); local s = f:read("a"); f:close(); return s end

-- runs the tool, returns exit status and the lines it printed
local function run(tree, ...)
  local out, real = {}, print
  _G.print = function(...) local t = {...}; for i = 1, #t do t[i] = tostring(t[i]) end; out[#out + 1] = table.concat(t, "\t") end
  local rc = T.main({"--tree", tree, ...})
  _G.print = real
  return rc, table.concat(out, "\n")
end

local function fixture()
  local d = tmpdir()
  write(d, "pkgs/core/cat/BUILD.bazel", 'cc_binary(\n    name = "cat",\n    deps = ["//pkgs/core/lib:lib", "//pkgs/net/tool:pkg"],\n)\n')
  write(d, "pkgs/core/lib/BUILD.bazel", 'cc_library(\n    name = "lib",\n)\n')
  write(d, "pkgs/net/tool/BUILD.bazel", 'port_build(\n    name = "pkg",\n)\n')
  write(d, "third_party/zlib/BUILD.bazel", 'cc_library(\n    name = "z",\n    deps = ["//pkgs/core/lib"],\n)\n')
  return d
end

do  -- a clean tree passes
  local d = fixture()
  local rc, out = run(d)
  check(rc == 0, "clean tree passes: " .. out)
  check(out:find("0 unresolved label(s)", 1, true), "clean tree reports zero")
  os.execute("rm -rf " .. sh(d))
end

do  -- a label to a package that has no BUILD file, and a :pkg that is not defined
  local d = fixture()
  write(d, "pkgs/core/cat/BUILD.bazel", 'x(deps = ["//pkgs/core/gone:gone", "//pkgs/core/lib:pkg", "//pkgs/core/lib:lib", "//pkgs/core/lib"])\n')
  local rc, out = run(d)
  check(rc == 1, "broken labels fail")
  check(out:find('pkgs/core/cat: unresolved "//pkgs/core/gone:gone"', 1, true), "names the missing package: " .. out)
  check(out:find('pkgs/core/cat: unresolved "//pkgs/core/lib:pkg"', 1, true), "names the missing :pkg target")
  check(out:find("2 unresolved label(s)", 1, true), "counts two: " .. out)
  os.execute("rm -rf " .. sh(d))
end

do  -- files/ labels resolve to a file in the package, or to a target of that name
  local d = fixture()
  write(d, "pkgs/core/cat/BUILD.bazel", 'x(srcs = ["//pkgs/core/lib:files/a.patch", "//pkgs/core/lib:files/b.patch", "//pkgs/core/lib:files/c.patch"])\n')
  write(d, "pkgs/core/lib/files/a.patch", "")
  write(d, "pkgs/core/lib/BUILD.bazel", 'x(\n    name = "files/b.patch",\n)\n')
  local rc, out = run(d)
  check(rc == 1 and out:find("files/c.patch", 1, true) and not out:find("files/a.patch", 1, true) and not out:find("files/b.patch", 1, true),
        "only the missing files/ label is reported: " .. out)
  os.execute("rm -rf " .. sh(d))
end

do  -- .bazelignore keeps a package out: it is not a valid target
  local d = fixture()
  write(d, ".bazelignore", "# comment\npkgs/core/lib/\n")
  local rc, out = run(d)
  check(rc == 1 and out:find('//pkgs/core/lib:lib', 1, true), ".bazelignore'd package is unresolved: " .. out)
  os.execute("rm -rf " .. sh(d))
end

do  -- build/*.bzl naming a :pkg that a native package no longer defines
  local d = fixture()
  write(d, "build/ports/toolchain.bzl", 'TOOL = "//pkgs/core/lib:pkg"\nOK = "//pkgs/net/tool:pkg"\n')
  local rc, out = run(d)
  check(rc == 1 and out:find('build/ports/toolchain.bzl: unresolved "//pkgs/core/lib:pkg"', 1, true) and select(2, out:gsub("unresolved \"", "")) == 1,
        "the .bzl reference is reported: " .. out)
  os.execute("rm -rf " .. sh(d))
end

do  -- --fix rewrites a label whose package moved to the one other directory of that name
  local d = fixture()
  write(d, "pkgs/core/cat/BUILD.bazel", 'x(deps = ["//pkgs/old/lib:lib", "//pkgs/old/lib", "//pkgs/old/nowhere:n"])\n')
  local rc, out = run(d, "--fix")
  check(rc == 1 and out:find("1 unresolved label(s)", 1, true), "--fix leaves what it cannot place: " .. out)
  check(read(d .. "/pkgs/core/cat/BUILD.bazel") == 'x(deps = ["//pkgs/core/lib:lib", "//pkgs/core/lib", "//pkgs/old/nowhere:n"])\n',
        "--fix rewrote the moved package: " .. read(d .. "/pkgs/core/cat/BUILD.bazel"))
  os.execute("rm -rf " .. sh(d))
end

do  -- --closure lists the packages that depend, directly or not, on an unresolved label
  local d = fixture()
  write(d, "pkgs/core/lib/BUILD.bazel", 'x(name = "lib", deps = ["//pkgs/core/gone:gone"])\n')
  local rc, out = run(d, "--closure")
  check(rc == 0, "--closure exits 0")
  check(out == "pkgs/core/cat\npkgs/core/lib\nthird_party/zlib", "dependents of the broken package: " .. out)
  os.execute("rm -rf " .. sh(d))
end

do  -- the real labels of the repository (only where the checkout is whole)
  local f = io.open("pkgs/INDEX", "rb")
  if f then
    f:close()
    local rc, out = run(".")
    check(rc == 0, "the repository's labels resolve: " .. out)
  end
end

if failures > 0 then os.exit(1) end
print("ok")
