-- Tests of build/gen_world_members.lua with a stub `bazel query`: generation, per-CPU split, exclusions, the check.
local G = dofile("build/gen_world_members.lua")

local function sh(s) return "'" .. (s:gsub("'", "'\\''")) .. "'" end
local failures = 0
local function check(cond, what)
  if not cond then failures = failures + 1; io.stderr:write("FAIL: " .. what .. "\n") end
end
local function tmpdir() local h = io.popen("mktemp -d"); local d = h:read("l"); h:close(); return d end
local function write(path, text) local f = assert(io.open(path, "wb")); f:write(text); f:close() end
local function read(path) local f = io.open(path, "rb"); if not f then return nil end local s = f:read("a"); f:close(); return s end
local function set(t) local s = {}; for _, v in ipairs(t) do s[v] = true end; return s end
local function same(a, b) for k in pairs(a) do if not b[k] then return false end end for k in pairs(b) do if not a[k] then return false end end return true end

local STUB = [[#!/bin/sh
for last; do :; done
case "$last" in
  attr*x86_64*) echo //pkgs/core/ipt:libipt.so.0 ;;
  attr*aarch64*) echo //drivers/native/aw_mmc:aw_mmc ;;
  *) printf '%s\n' //pkgs/core/echo:echo //pkgs/core/ipt:libipt.so.0 //drivers/native/aw_mmc:aw_mmc //pkgs/shells/sh:mknodes //pkgs/core/share/syscons:mkscrfil_a //drivers/native/aout/x:x ;;
esac
]]

local d = tmpdir()
local stub, members, excl = d .. "/bazel", d .. "/world_members.bzl", d .. "/excl.txt"
write(stub, STUB)
os.execute("chmod +x " .. sh(stub))
write(excl, "//pkgs/shells/sh:mknodes  # generator\n//pkgs/core/share/syscons:mkscrfil_*  # generators\n//drivers/native/aout/...  # no\n")

local function run(...)
  local out, real = {}, print
  _G.print = function(...) local t = {...}; for i = 1, #t do t[i] = tostring(t[i]) end; out[#out + 1] = table.concat(t, "\t") end
  local rc = G.main({"--bazel", stub, "--members", members, "--exclusions", excl, ...})
  _G.print = real
  return rc, table.concat(out, "\n")
end

do  -- generate, split by CPU, then check
  local rc = run()
  check(rc == 0, "generates")
  local want = G.parse(read(members))
  check(same(want.WORLD_MEMBERS, set({"//pkgs/core/echo:echo"})), "common members")
  check(same(want.WORLD_MEMBERS_AMD64, set({"//pkgs/core/ipt:libipt.so.0"})), "amd64 members")
  check(same(want.WORLD_MEMBERS_AARCH64, set({"//drivers/native/aw_mmc:aw_mmc"})), "aarch64 members")
  local rc2, out = run("--check")
  check(rc2 == 0, "check passes on a fresh file: " .. out)
end

do  -- the check fails on an unlisted target and a stale one
  local text = read(members):gsub('    "//pkgs/core/echo:echo",\n', '    "//pkgs/core/gone:gone",\n')
  write(members, text)
  local rc, out = run("--check")
  check(rc == 1, "check fails")
  check(out:find("//pkgs/core/echo:echo is in the tree but not in WORLD_MEMBERS", 1, true), "reports the unlisted target: " .. out)
  check(out:find("//pkgs/core/gone:gone is listed but is not a native target", 1, true), "reports the stale target: " .. out)
end

do  -- an empty list and a missing list parse
  local p = G.parse('WORLD_MEMBERS = [\n]\n\nWORLD_MEMBERS_AMD64 = [\n    "//a:b",\n]\n')
  check(next(p.WORLD_MEMBERS) == nil and p.WORLD_MEMBERS_AMD64["//a:b"] and next(p.WORLD_MEMBERS_AARCH64) == nil, "parse edge cases")
end

do  -- a tree with packages that do not load refuses to write, unless allowed
  os.remove(members)
  write(stub, "#!/bin/sh\necho 'ERROR: package contains errors: pkgs/core/x' >&2\necho //pkgs/core/echo:echo\nexit 3\n")
  local rc = run()
  check(rc == 2, "partial tree refuses to write")
  check(read(members) == nil, "nothing was written")
  check(run("--allow-partial") == 0, "--allow-partial writes anyway")
end

do  -- the three exclusion forms
  local exact, trees, globs = G.read_exclusions(excl)
  check(G.excluded("//pkgs/shells/sh:mknodes", exact, trees, globs), "exact")
  check(G.excluded("//pkgs/core/share/syscons:mkscrfil_b", exact, trees, globs), "glob")
  check(G.excluded("//drivers/native/aout/y:z", exact, trees, globs), "tree")
  check(not G.excluded("//drivers/native/aoutx:z", exact, trees, globs), "a tree is not a prefix of a longer name")
end

do  -- kernel_build is a macro; the kernel target it creates has the rule kind kernel_link, which kind() must match
  local f = assert(io.open("build/gen_world_members.lua", "rb"))
  local src = f:read("a"); f:close()
  check(src:find('local KINDS = "[^"]*kernel_link', 1, false) and not src:find('local KINDS = "[^"]*kernel_build'), "kernel_link is queried by its rule kind")
end

os.execute("rm -rf " .. sh(d))
if failures > 0 then os.exit(1) end
print("ok")
