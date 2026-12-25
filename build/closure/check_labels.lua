#!/usr/bin/env lua5.4
-- Static check that the package labels in pkgs/**/BUILD.bazel resolve (MONO-001): //pkgs/... and //third_party/... must name a
-- package that has a BUILD file, and a `:pkg` target (the converted-port target) must be defined in it. It is the cheap stand-in for
-- `bazel build --nobuild //pkgs/...`, which reports the same breakage after a long analysis, so CI can run this one first.
--
--     lua5.4 build/closure/check_labels.lua [--tree .] [--fix] [--closure]
--
-- --fix rewrites a label whose package moved (the one other directory with the same name); labels it cannot place are listed and
-- exit status 1 is returned either way while any remain. --closure prints the packages that depend, directly or not, on an
-- unresolved label (for .bazelignore). Build-time maintainer tool: nothing shipped uses it. Lua 5.4, no libraries.

local function sh(s) return "'" .. (s:gsub("'", "'\\''")) .. "'" end

local function read_file(p)
  local f = io.open(p, "rb")
  if not f then return nil end
  local s = f:read("a")
  f:close()
  return s
end

local function exists(p)
  local f = io.open(p, "rb")
  if f then f:close() return true end
  return false
end

local function lines_of(cmd)
  local out = {}
  local h = io.popen(cmd)
  for l in h:lines() do out[#out + 1] = l end
  h:close()
  return out
end

-- Directories .bazelignore keeps out of the build (their BUILD files are not loaded, so not checked and not a valid target).
local function ignored(tree)
  local out = {}
  local text = read_file(tree .. "/.bazelignore")
  if text then
    for line in text:gmatch("[^\n]*") do
      line = line:match("^%s*(.-)%s*$")
      if line ~= "" and line:sub(1, 1) ~= "#" then out[(line:gsub("/+$", ""))] = true end
    end
  end
  return out
end

-- {package dir (relative to the tree) = BUILD.bazel text} for every directory under pkgs and third_party that has one.
local function scan(tree)
  local pk, ign = {}, ignored(tree)
  local cmd = "cd " .. sh(tree) .. " 2>/dev/null && find pkgs third_party -name BUILD.bazel \\( -type f -o -type l \\) 2>/dev/null"
  for _, f in ipairs(lines_of(cmd)) do
    local dir = f:match("^(.*)/BUILD%.bazel$")
    if dir and not ign[dir] then pk[dir] = read_file(tree .. "/" .. f) or "" end
  end
  return pk
end

-- Calls fn(start, finish, package, target) for every "//pkgs/..." or "//third_party/..." label in text, in order. target may be nil.
local function each_label(text, fn)
  local i = 1
  while true do
    local s = text:find('"//', i, true)
    if not s then return end
    local _, e, path = text:find('^"//(pkgs/[^":%%]+)', s)
    if not e then _, e, path = text:find('^"//(third_party/[^":%%]+)', s) end
    local advance = s + 1
    if e then
      local c = text:sub(e + 1, e + 1)
      if c == '"' then
        fn(s, e + 1, path, nil)
        advance = e + 2
      elseif c == ":" then
        local _, e2, n = text:find('^([^"]+)"', e + 2)
        if e2 then
          fn(s, e2, path, n)
          advance = e2 + 1
        end
      end
    end
    i = advance
  end
end

-- True when a line of text is `<whitespace>name = "NAME"`, where the whitespace may include the line breaks before it.
local function defines(text, name)
  local needle = 'name = "' .. name .. '"'
  local init = 1
  while true do
    local i = text:find(needle, init, true)
    if not i then return false end
    local j = i
    while j > 1 and text:sub(j - 1, j - 1):match("%s") do j = j - 1 end
    for k = j, i - 1 do
      if k == 1 or text:sub(k - 1, k - 1) == "\n" then return true end
    end
    init = i + 1
  end
end

local function main(argv)
  local tree, fix, closure = ".", false, false
  local i = 1
  while i <= #argv do
    local a = argv[i]
    if a == "--tree" then i = i + 1; tree = argv[i]
    elseif a == "--fix" then fix = true
    elseif a == "--closure" then closure = true
    else io.stderr:write("usage: check_labels.lua [--tree DIR] [--fix] [--closure]\n"); return 2 end
    i = i + 1
  end
  local pk = scan(tree)
  local keys = {}
  for p in pairs(pk) do keys[#keys + 1] = p end
  table.sort(keys)
  local byname = {}
  for _, p in ipairs(keys) do
    local base = p:match("([^/]*)$")
    byname[base] = byname[base] or {}
    table.insert(byname[base], p)
  end
  local function def(p, n) return defines(pk[p], n) end
  local unresolved = {}
  local function bad(own, lab) unresolved[#unresolved + 1] = {own, lab} end
  for _, own in ipairs(keys) do
    local text = pk[own]
    local out, last, changed = {}, 1, false
    each_label(text, function(s, e, p, n)
      local whole = text:sub(s, e)
      if pk[p] then
        if n and n:sub(1, 6) == "files/" and not exists(tree .. "/" .. p .. "/" .. n) and not def(p, n) then
          bad(own, whole)
        elseif n == "pkg" and not def(p, "pkg") then
          -- a converted port (port_build) needs PortInfo, which a native component does not provide: not rewritten
          bad(own, whole)
        end
        return
      end
      local cands = byname[p:match("([^/]*)$")] or {}
      if #cands == 1 and fix then
        out[#out + 1] = text:sub(last, s - 1)
        out[#out + 1] = '"//' .. cands[1] .. (n and (":" .. n) or "") .. '"'
        last = e + 1
        changed = true
      else
        bad(own, whole)
      end
    end)
    if fix and changed then
      out[#out + 1] = text:sub(last)
      local f = assert(io.open(tree .. "/" .. own .. "/BUILD.bazel", "wb"))
      f:write(table.concat(out))
      f:close()
    end
  end
  -- The legacy port machinery names tool packages in .bzl files (build/ports/toolchain.bzl: //pkgs/devel/gmake:pkg for every
  -- make-based port). Converting such a package to a native one removes its :pkg target and breaks every wrapper that uses it.
  for _, f in ipairs(lines_of("cd " .. sh(tree) .. " 2>/dev/null && find build -name '*.bzl' -type f 2>/dev/null | sort")) do
    each_label(read_file(tree .. "/" .. f) or "", function(_, _, p, n)
      if pk[p] and n == "pkg" and not def(p, "pkg") then bad(f, '"//' .. p .. ':' .. n .. '"') end
    end)
  end
  if fix then -- report what is left after the rewrite
    pk = scan(tree)
    keys = {}
    for p in pairs(pk) do keys[#keys + 1] = p end
    table.sort(keys)
    unresolved = {}
    for _, own in ipairs(keys) do
      each_label(pk[own], function(s, e, p, n)
        if not pk[p] or (n == "pkg" and not def(p, "pkg"))
            or (n and n:sub(1, 6) == "files/" and not exists(tree .. "/" .. p .. "/" .. n) and not def(p, n)) then
          bad(own, pk[own]:sub(s, e))
        end
      end)
    end
  end
  if closure then
    local broken = {}
    for _, u in ipairs(unresolved) do broken[u[1]] = true end
    repeat
      local more = false
      for _, o in ipairs(keys) do
        if not broken[o] then
          local hit = false
          each_label(pk[o], function(_, _, p) if broken[p] then hit = true end end)
          if hit then broken[o] = true; more = true end
        end
      end
    until not more
    local names = {}
    for o in pairs(broken) do names[#names + 1] = o end
    table.sort(names)
    if #names > 0 then print(table.concat(names, "\n")) else print("") end
    return 0
  end
  for _, u in ipairs(unresolved) do print(string.format("%s: unresolved %s", u[1], u[2])) end
  print(string.format("%d unresolved label(s)", #unresolved))
  return #unresolved > 0 and 1 or 0
end

-- Run as a script, or load it (dofile) to call its functions: the tests do.
local M = {main = main, lines = nil}
if arg and arg[0] and arg[0]:match("([^/]*)$") == "check_labels.lua" then os.exit(main(arg)) end
return M
