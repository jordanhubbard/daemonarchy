#!/usr/bin/env lua5.4
-- Regenerate tests/inputs.bzl: the tracked files each //tests target reads.
--
-- Runs every test listed in tests/BUILD.bazel natively under strace and records the tracked files it opens or stats.
-- Run it from the repository root on a Linux host with strace after a test starts reading a new file, then check with
-- `bazel test //tests:all`. A directory that is only listed is not an input; a test that needs a file it does not open
-- (for example to count a directory) fails under Bazel and takes `extra_data`.
local INTERPRETERS = { py = "python3", sh = "bash", lua = "lua5.4" }

local function popen_all(cmd)
  local p = assert(io.popen(cmd)); local t = p:read("a"); p:close(); return t
end
local function quote(s) return "'" .. s:gsub("'", "'\\''") .. "'" end

local function realpath(path)
  return (popen_all("realpath -m -- " .. quote(path) .. " 2>/dev/null"):gsub("\n$", ""))
end

-- {name, explicit source or nil} for each repo_test in tests/BUILD.bazel.
local function targets(root)
  local f = assert(io.open(root .. "/tests/BUILD.bazel", "rb")); local text = f:read("a"); f:close()
  local out = {}
  for line in text:gmatch("[^\n]+") do
    local name = line:match('^repo_test%("([a-z0-9_]+)"')
    if name then out[#out + 1] = { name, line:match('src = "([^"]+)"') } end
  end
  return out
end

local function source(name, explicit)
  local ext = name:match("_([^_]+)$")
  return explicit or (name:sub(1, #name - #ext - 1):gsub("_", "-") .. "." .. ext), ext
end

local function trace(root, tracked, name, explicit)
  local src, ext = source(name, explicit)
  local log = os.tmpname()
  os.execute(string.format(
    "cd %s && strace -f -qq -e trace=file,read -s 0 -o %s timeout 300 %s tests/%s </dev/null >/dev/null 2>&1",
    quote(root), quote(log), INTERPRETERS[ext], quote(src)))
  local seen, cache = {}, {}
  for line in io.lines(log) do
    if not (line:find("ENOENT", 1, true) or line:find("ENOTDIR", 1, true)) then
      local path = line:match('%w+%(AT_FDCWD, "([^"]*)"') or line:match('%w+%("([^"]*)"')
      if path then
        local full = path:sub(1, 1) == "/" and path or (root .. "/" .. path)
        if cache[full] == nil then cache[full] = realpath(full) end
        local real = cache[full]
        local rel = real:sub(1, #root + 1) == root .. "/" and real:sub(#root + 2) or ""
        if tracked[rel] then seen[rel] = true end
      end
    end
  end
  os.remove(log)
  local skip = { ["tests/BUILD.bazel"] = 1, ["tests/defs.bzl"] = 1, ["tests/inputs.bzl"] = 1, ["tests/run-test.sh"] = 1,
                 ["tests/" .. src] = 1, ["BUILD.bazel"] = 1, ["WORKSPACE"] = 1 }
  local files = {}
  for rel in pairs(seen) do if not skip[rel] then files[#files + 1] = rel end end
  table.sort(files)
  return files
end

local function label(path)
  if path:sub(1, 6) == "tests/" then return ":" .. path:sub(7) end
  return "//:" .. path
end

local root = realpath(popen_all("pwd"):gsub("\n$", ""))
local tracked = {}
for file in popen_all("cd " .. quote(root) .. " && git ls-files"):gmatch("[^\n]+") do tracked[file] = true end
local list = targets(root)
table.sort(list, function(a, b) return a[1] < b[1] end)
local out = { '"""Files each test reads, traced with strace on sparky (scripts/bazel-test-inputs.lua); regenerate when a test changes."""',
              "", "TEST_INPUTS = {" }
for _, t in ipairs(list) do
  local files = trace(root, tracked, t[1], t[2])
  io.stderr:write(string.format("%s: %d files\n", t[1], #files))
  out[#out + 1] = string.format('    "%s": [', t[1])
  for _, f in ipairs(files) do out[#out + 1] = string.format('        "%s",', label(f)) end
  out[#out + 1] = "    ],"
end
out[#out + 1] = "}"
local handle = assert(io.open(root .. "/tests/inputs.bzl", "wb"))
handle:write(table.concat(out, "\n"), "\n"); handle:close()
