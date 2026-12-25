-- VERSION is the one release version; every copy of it must agree (scripts/version.lua).
local failures = 0
local function check(ok, what) if not ok then failures = failures + 1; io.stderr:write("FAIL: ", what, "\n") end end
local function sh(cmd) local ok = os.execute(cmd .. " >/dev/null 2>&1"); return ok == true end
local function out(cmd) local p = io.popen(cmd); local t = p:read("a"); p:close(); return t end
local function slurp(path) local f = assert(io.open(path, "rb")); local t = f:read("a"); f:close(); return t end

local TOOL = "lua5.4 scripts/version.lua"
check(sh(TOOL .. " check"), "the repository agrees")
local shown = out(TOOL .. " show --json"):match('"version": "([^"]*)"')
check(shown == slurp("VERSION"):gsub("%s+$", ""), "show --json matches VERSION")

local tmp = out("mktemp -d"):gsub("%s+$", "")
local f = assert(io.open(tmp .. "/VERSION", "wb")); f:write("1.0.0\n"); f:close()
f = assert(io.open(tmp .. "/literate.project.json", "wb")); f:write('{\n  "version": "1.0.0",\n  "profile": "x"\n}\n'); f:close()
local scratch = "DAEMONARCHY_ROOT=" .. tmp .. " " .. TOOL
check(sh(scratch .. " set 2.3.4"), "set succeeds")
check(slurp(tmp .. "/VERSION") == "2.3.4\n", "set writes VERSION")
check(slurp(tmp .. "/literate.project.json") == '{\n  "version": "2.3.4",\n  "profile": "x"\n}\n', "set edits the project file in place")
f = assert(io.open(tmp .. "/VERSION", "wb")); f:write("2.3.5\n"); f:close()
check(not sh(scratch .. " check"), "check catches drift")
check(not sh(scratch .. " set 2.3"), "set refuses a non X.Y.Z version")
os.execute("rm -rf " .. tmp)
if failures > 0 then os.exit(1) end
print("version-sync: all passed")
