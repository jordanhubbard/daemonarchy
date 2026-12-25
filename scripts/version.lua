#!/usr/bin/env lua5.4
-- Read, write and check the one Daemonarchy release version.
--
--   version.lua show               print the version (what the installer displays)
--   version.lua set X.Y.Z          write VERSION and literate.project.json
--   version.lua check              fail unless every place that records it agrees
--   version.lua show --json        {"version": "X.Y.Z"}
--
-- VERSION at the repository root is the single source; literate.project.json carries a copy that `set` keeps in step.
-- Which release is published is a different fact, kept in release/current.json. Run from anywhere; the root is the
-- parent of this script's directory, or DAEMONARCHY_ROOT when set (the test uses a scratch copy).
local here = (arg[0]:match("^(.*)/[^/]*$") or ".")
local root = os.getenv("DAEMONARCHY_ROOT") or (here .. "/..")
local VERSION, PROJECT = root .. "/VERSION", root .. "/literate.project.json"

local function die(msg) io.stderr:write(msg, "\n"); os.exit(1) end
local function semver(s) return s:match("^%d+%.%d+%.%d+$") ~= nil end
local function slurp(path)
  local f = io.open(path, "rb"); if not f then die(path .. ": cannot read") end
  local t = f:read("a"); f:close(); return t
end
local function spit(path, text)
  local f = assert(io.open(path, "wb")); f:write(text); f:close()
end

local function read()
  local text = slurp(VERSION):gsub("^%s+", ""):gsub("%s+$", "")
  if not semver(text) then die(string.format("%s: %q is not X.Y.Z", VERSION, text)) end
  return text
end

local function project_version()
  return slurp(PROJECT):match('"version"%s*:%s*"([^"]*)"')
end

local function write_project(version)
  -- Edit in place so the file's layout and key order stay as they are.
  local text = slurp(PROJECT)
  local new, count = text:gsub('("version"%s*:%s*")[^"]*(")', "%1" .. version .. "%2", 1)
  if count ~= 1 then die(PROJECT .. ": no version field") end
  spit(PROJECT, new)
end

local cmd = arg[1]
if cmd == "show" then
  if arg[2] == "--json" then print('{"version": "' .. read() .. '"}') else print(read()) end
elseif cmd == "set" and arg[2] then
  if not semver(arg[2]) then die(string.format("%q is not X.Y.Z", arg[2])) end
  spit(VERSION, arg[2] .. "\n")
  write_project(arg[2])
  print(arg[2])
elseif cmd == "check" then
  local version, other = read(), project_version()
  if other ~= version then
    die(string.format("literate.project.json says %s, VERSION says %s", tostring(other), version))
  end
  print("version " .. version .. ": consistent")
else
  io.stderr:write("usage: version.lua show [--json] | set X.Y.Z | check\n")
  os.exit(2)
end
