-- build/rules/dep_env.sh: the environment derived from dependency roots never names /usr/local or the host.
local function sh(s) return "'" .. (s:gsub("'", "'\\''")) .. "'" end
local failures = 0
local function check(cond, what)
  if not cond then failures = failures + 1; io.stderr:write("FAIL: " .. what .. "\n") end
end
local function pipe(cmd) local h = io.popen(cmd); local s = h:read("a"); h:close(); return s end
local function tmpdir() return (pipe("mktemp -d"):gsub("\n$", "")) end
local function write(path, text) local f = assert(io.open(path, "wb")); f:write(text); f:close() end

local SH = pipe("pwd"):gsub("\n$", "") .. "/build/rules/dep_env.sh"

-- sources dep_env.sh in sh under a clean environment of `env` (a list of NAME=value) with `cwd` as the working directory
local function run(env, cwd)
  local script = '. %s; printf \'%%s\\n\' "PATH=$PATH" "PCP=$PKG_CONFIG_PATH" "CMP=${CMAKE_PREFIX_PATH:-}" "CPP=$CPPFLAGS" "LD=$LDFLAGS" "LLP=${LD_LIBRARY_PATH:-}" "DRD=$DEP_ROOT_DIRS"'
  local cmd = "cd " .. sh(cwd) .. " && env -i " .. table.concat(env, " ") .. " sh -c " .. sh(script:format(sh(SH)))
  local out = {}
  for line in pipe(cmd):gmatch("[^\n]+") do
    local k, v = line:match("^(%u+)=(.*)$")
    if k then out[k] = v end
  end
  return out
end

local function starts(s, p) return s:sub(1, #p) == p end

do  -- roots: pkg-config copy with rewritten prefix, flags appended, tool roots first on PATH
  local t = tmpdir()
  for _, r in ipairs({"a", "b"}) do os.execute("mkdir -p " .. sh(t .. "/" .. r .. "/usr/lib/pkgconfig") .. " " .. sh(t .. "/" .. r .. "/usr/bin")) end
  write(t .. "/a/usr/lib/pkgconfig/foo.pc",
        "prefix=/usr\nlibdir=${prefix}/lib\nincludedir=${prefix}/include\nName: foo\nVersion: 1\nLibs: -L${libdir} -lfoo\nCflags: -I${includedir}\n")
  local e = run({"PATH=/usr/bin:/bin", "TMPDIR=" .. t, "DEP_ROOTS=a:b", "TOOL_ROOTS=b", "PREFIX=usr", "CPPFLAGS=-DX"}, t)
  check(e.CMP == t .. "/a/usr:" .. t .. "/b/usr", "CMAKE_PREFIX_PATH: " .. tostring(e.CMP))
  check(e.CPP and e.CPP:find("-I" .. t .. "/a/usr/include", 1, true), "-I of the root")
  check(e.CPP and starts(e.CPP, "-DX"), "CPPFLAGS appended, not replaced")
  check(e.LD and e.LD:find("-L" .. t .. "/b/usr/lib", 1, true), "-L of the root")
  check(e.PATH and starts(e.PATH, t .. "/b/usr/bin:"), "tool root first on PATH")
  check(e.LLP and starts(e.LLP, t .. "/a/usr/lib"), "LD_LIBRARY_PATH")
  local f = io.open(e.PCP .. "/foo.pc", "rb")
  local pc = f and f:read("a") or ""
  if f then f:close() end
  check(pc:find("prefix=" .. t .. "/a/usr", 1, true), "pkg-config prefix rewritten")
  check(pc:find("libdir=" .. t .. "/a/usr/lib", 1, true), "pkg-config libdir rewritten")
  local all = ""
  for _, v in pairs(e) do all = all .. v end
  check(not all:find("/usr/local", 1, true), "nothing names /usr/local")
  os.execute("rm -rf " .. sh(t))
end

do  -- empty roots change nothing
  local t = tmpdir()
  local e = run({"PATH=/usr/bin:/bin", "TMPDIR=" .. t}, t)
  check(e.PATH == "/usr/bin:/bin", "PATH unchanged")
  check(e.CMP == nil or e.CMP == "", "no CMAKE_PREFIX_PATH")
  check(e.CPP == nil or e.CPP == "", "no CPPFLAGS")
  check(e.DRD == nil or e.DRD == "", "no DEP_ROOT_DIRS")
  os.execute("rm -rf " .. sh(t))
end

do  -- PC_ROOTS: the dependencies' own dependencies contribute .pc files only, and never override a direct dependency's
  local t = tmpdir()
  for _, r in ipairs({"a", "z"}) do os.execute("mkdir -p " .. sh(t .. "/" .. r .. "/usr/lib/pkgconfig") .. " " .. sh(t .. "/" .. r .. "/usr/include")) end
  write(t .. "/a/usr/lib/pkgconfig/foo.pc", "prefix=/usr\nRequires: zlib\n")
  write(t .. "/a/usr/lib/pkgconfig/zlib.pc", "prefix=/direct\n")
  write(t .. "/z/usr/lib/pkgconfig/zlib.pc", "prefix=/transitive\n")
  write(t .. "/z/usr/lib/pkgconfig/other.pc", "prefix=/usr\n")
  local e = run({"PATH=/usr/bin:/bin", "TMPDIR=" .. t, "DEP_ROOTS=a", "PC_ROOTS=z"}, t)
  local dir = e.PCP
  check(dir and pipe("cat " .. sh(dir .. "/other.pc")):find("prefix=" .. t .. "/z/usr", 1, true), "transitive .pc present, prefix rewritten")
  check(dir and pipe("cat " .. sh(dir .. "/zlib.pc")):find("prefix=" .. t .. "/a/usr", 1, true), "direct .pc wins")
  check(not (e.CPP or ""):find("/z/", 1, true), "transitive roots add no -I")
  os.execute("rm -rf " .. sh(t))
end

if failures > 0 then os.exit(1) end
print("ok")
