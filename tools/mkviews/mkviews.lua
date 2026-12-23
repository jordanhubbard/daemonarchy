-- SPDX-License-Identifier: BSD-2-Clause
-- mkviews: compute the /usr/src or /usr/ports view of the monorepo from the import provenance (old path -> current path).
--
--   lua mkviews.lua ROOT src|ports   >manifest
--
-- Prints one shell script on stdout: `mkdir -p` and `ln -s` lines relative to the view directory it is run in. An old directory whose
-- files all map into ONE new directory (same relative layout) becomes a single directory symlink; anything else becomes a real directory
-- of links. The provenance is the only input, so a taxonomy rename that updates it (rename_taxonomy.py) flows into the views unchanged.
local root, which = arg[1], arg[2]
if not root or (which ~= "src" and which ~= "ports") then io.stderr:write("usage: mkviews.lua ROOT src|ports\n") os.exit(2) end
root = root:gsub("/+$", "")

local function lines(path) local f = io.open(path) if not f then return function() end end return f:lines() end
local function split(p) local t = {} for c in p:gmatch("[^/]+") do t[#t + 1] = c end return t end
local function dirname(p) return p:match("^(.*)/[^/]*$") or "" end
local function basename(p) return p:match("([^/]*)$") end
local function exists(p) local f = io.open(p) if f then f:close() return true end return false end
local function q(s) return "'" .. s:gsub("'", "'\\''") .. "'" end

-- the provenance files of this view
local ls = io.popen("ls " .. q(root .. "/build/fetch/provenance/daemonarchy-" .. which) .. "/*.tsv 2>/dev/null")
local files = {}
for f in ls:lines() do files[#files + 1] = f end
ls:close()
if #files == 0 then io.stderr:write("mkviews: no provenance for " .. which .. " under " .. root .. "\n") os.exit(1) end

-- trie of old paths; a leaf carries the new path
local tree = { kids = {} }
local nfiles = 0
for _, f in ipairs(files) do
  for l in lines(f) do
    if l:sub(1, 1) ~= "#" and l ~= "" then
      local new, old = l:match("^([^\t]*)\t([^\t]*)")
      if new and old and new ~= "" and old ~= "" and not exists(root .. "/" .. new) then nmissing = (nmissing or 0) + 1
      elseif new and old and new ~= "" and old ~= "" then
        local node, parts = tree, split(old)
        for i, c in ipairs(parts) do
          node.kids[c] = node.kids[c] or { kids = {} }
          node = node.kids[c]
        end
        if node.new == nil then nfiles = nfiles + 1 end
        node.new = new
      end
    end
  end
end

-- Ports imported natively have no provenance. They name their origin themselves: "origin" in SOURCE.json, or `origin = "..."` in the
-- BUILD file (SOURCE.json wins). The taxonomy map covers the earlier renames. Provenance wins over all of them on a clash.
if which == "ports" then
  local function claim(origin, new)
    if not (origin and new and origin:match("^[%w%._+%-]+/[%w%._+%-]+$")) then return end
    local node, parts, taken = tree, split(origin), false
    for i, c in ipairs(parts) do
      if node.kids[c] == nil then node.kids[c] = { kids = {} } elseif i == #parts then taken = true end
      node = node.kids[c]
    end
    if not taken then node.dirnew, node.fromdir, nmapped = new, true, (nmapped or 0) + 1 end
  end
  local function scan(cmd, pat)
    local p = io.popen("cd " .. q(root) .. " && " .. cmd .. " 2>/dev/null")
    for l in p:lines() do
      local file, origin = l:match(pat)
      if file then claim(origin, dirname(file)) end
    end
    p:close()
  end
  scan([[grep -H -o -m1 '"origin": *"[^"]*"' pkgs/*/*/SOURCE.json pkgs/*/*/*/SOURCE.json]], '^([^:]+):"origin": *"([^"]*)"')
  scan([[grep -H -o -m1 '^ *origin *= *"[^"]*"' pkgs/*/*/BUILD.bazel]], '^([^:]+):%s*origin%s*=%s*"([^"]*)"')
  local first = true
  for l in lines(root .. "/build/fetch/taxonomy-map.tsv") do
    if first then first = false else
      local _, new, _, kind, origin = l:match("^([^\t]*)\t([^\t]*)\t([^\t]*)\t([^\t]*)\t([^\t]*)")
      if new and kind ~= "pruned" and kind ~= "port-pending" and exists(root .. "/" .. new .. "/BUILD.bazel") then claim(origin, new) end
    end
  end
end

-- resolve(node, name): the new path this old entry maps to wholesale, or nil when its parts go to different places.
local function resolve(node, name)
  if node.fromdir then node.m = node.dirnew; return node.m end
  if node.new then node.m = (basename(node.new) == name) and node.new or nil; node.leaf = true; return node.m end
  local common
  for cname, c in pairs(node.kids) do
    local mc = resolve(c, cname)
    if not mc or basename(mc) ~= cname then common = false break end
    local d = dirname(mc)
    if common == nil then common = d elseif common ~= d then common = false break end
  end
  -- Only a component directory (pkgs/<category>/<name>, three levels or more) can stand for a whole old directory: collapsing into a
  -- category, or into a top-level directory like build/, would show the user everything that happens to live beside it.
  if common and select(2, common:gsub("/", "")) < 2 then common = false end
  if common == false or common == nil or common == "" then
    -- Not wholesale. Still resolve the children so each of them can be emitted on its own.
    for cname, c in pairs(node.kids) do if c.m == nil and not c.leaf then resolve(c, cname) end end
    node.m = nil
    node.dirnew = nil
    return nil
  end
  node.dirnew = common            -- the new directory the whole old directory maps to
  node.m = common
  return common
end

local out, dirs, nlinks = {}, {}, 0
local function emit(node, oldpath)
  for cname, c in pairs(node.kids) do
    local p = oldpath == "" and cname or (oldpath .. "/" .. cname)
    if c.new and c.leaf then
      -- a file (or a renamed file): link it unless its parent directory is a wholesale link, handled by the caller
      dirs[dirname(p)] = true
      out[#out + 1] = "ln -s " .. q(root .. "/" .. c.new) .. " " .. q(p)
      nlinks = nlinks + 1
    elseif c.dirnew then
      dirs[dirname(p)] = true
      out[#out + 1] = "ln -s " .. q(root .. "/" .. c.dirnew) .. " " .. q(p)
      nlinks = nlinks + 1
    else
      dirs[p] = true
      emit(c, p)
    end
  end
end
for cname, c in pairs(tree.kids) do resolve(c, cname) end
emit(tree, "")

local dl = {}
for d in pairs(dirs) do if d ~= "" then dl[#dl + 1] = d end end
table.sort(dl)
table.sort(out)
io.write("#!/bin/sh\n# mkviews ", which, ": ", nfiles, " files, ", nlinks, " links, ", nmissing or 0, " provenance entries no longer in the tree, ", nmapped or 0, " directories from native imports and the taxonomy map\nset -e\n")
for _, d in ipairs(dl) do io.write("mkdir -p ", q(d), "\n") end
for _, l in ipairs(out) do io.write(l, "\n") end
