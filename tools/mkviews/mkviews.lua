-- SPDX-License-Identifier: BSD-2-Clause
-- mkviews: compute the /usr/src or /usr/ports view of the monorepo from the import provenance (old path -> current path).
--
--   lua mkviews.lua ROOT src|ports [LINKROOT]   >manifest
--
-- Prints one shell script on stdout: `mkdir -p`, `ln -s` and Makefile lines relative to the view directory it is run in. An old directory
-- whose files all map into ONE new directory (same relative layout) is a COMPONENT directory: a real directory holding a link to each entry
-- of the new directory and a generated shim Makefile (the Makefiles exist only in the view, so the monorepo carries no compatibility files).
-- Anything else becomes a real directory of links. The provenance is the only input, so a taxonomy rename that updates it
-- (rename_taxonomy.py) flows into the views unchanged. ROOT is read; the links point into LINKROOT (default ROOT), which is where the
-- monorepo will be when the view is used (an installer builds the view in a target root but links to the installed path).
local root, which, linkroot = arg[1], arg[2], arg[3]
if not root or (which ~= "src" and which ~= "ports") then io.stderr:write("usage: mkviews.lua ROOT src|ports [LINKROOT]\n") os.exit(2) end
root = root:gsub("/+$", "")
linkroot = (linkroot or root):gsub("/+$", "")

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

-- ---- the shim Makefiles: the same targets as the `make` shim (docs/make-pkg-shims.md), as plain make syntax any make can read
local function flat(path) return (path:gsub("/", "_")) end
local HEAD = "# Generated by mkviews (tools/mkviews) for %s. It lives in this view and not in the monorepo; the build is Bazel.\n" ..
             "# The same targets as the make shim (docs/make-pkg-shims.md). Regenerate the view to update it.\n" ..
             "MONOREPO?=\t%s\nBAZEL?=\tbazel\n" ..
             "# FreeBSD needs --config=freebsd (the JDK and the sysroot); set BAZELFLAGS to override.\n" ..
             "BAZELFLAGS?=\t$$(test \"$$(uname -s)\" = FreeBSD && echo --config=freebsd)\n"
local function component_makefile(new)
  local label = "//" .. new
  local t = {}
  t[#t + 1] = string.format(HEAD, label, linkroot)
  t[#t + 1] = "LABEL=\t" .. label .. "\n\n.PHONY: all check test clean cleandir obj depend cleandepend install package\n"
  t[#t + 1] = "all:\n\tcd ${MONOREPO} && ${BAZEL} build ${BAZELFLAGS} ${LABEL}:all\n"
  t[#t + 1] = "check test:\n\tcd ${MONOREPO} && ${BAZEL} test ${BAZELFLAGS} ${LABEL}:all\n"
  t[#t + 1] = "clean:\n\tcd ${MONOREPO} && ${BAZEL} clean\n"
  t[#t + 1] = "cleandir distclean:\n\tcd ${MONOREPO} && ${BAZEL} clean --expunge\n"
  t[#t + 1] = "obj depend cleandepend:\n\t@echo 'nothing to do under Bazel'\n"
  if which == "ports" then
    t[#t + 1] = "package:\n\tcd ${MONOREPO} && ${BAZEL} build ${BAZELFLAGS} ${LABEL}:pkg\n"
    t[#t + 1] = "install: package\n\tmkdir -p ${DESTDIR}/ && cp -R ${MONOREPO}/bazel-bin/" .. new .. "/pkg.root/. ${DESTDIR}/\n"
  else
    t[#t + 1] = "install:\n\tcd ${MONOREPO} && ${BAZEL} build ${BAZELFLAGS} //nix:" .. flat(new) .. " && mkdir -p ${DESTDIR}/ && cp -R ${MONOREPO}/bazel-bin/nix/" ..
                flat(new) .. "/files/. ${DESTDIR}/\n"
  end
  return table.concat(t, "\n")
end
local function root_makefile()
  if which == "ports" then
    return string.format(HEAD, "/usr/ports", linkroot) .. "\n.PHONY: all\nall:\n\t@echo 'Build a port from its directory: make -C <category>/<port>'\n"
  end
  return string.format(HEAD, "/usr/src", linkroot) .. [[

.PHONY: all buildworld world installworld buildkernel installkernel clean cleandir obj depend cleandepend
all buildworld world:
	cd ${MONOREPO} && ${BAZEL} build ${BAZELFLAGS} //:world
installworld:
	mkdir -p ${DESTDIR}/ && cp -R ${MONOREPO}/bazel-bin/world/. ${DESTDIR}/
buildkernel:
	cd ${MONOREPO} && ${BAZEL} query ${BAZELFLAGS} //sys:kernel >/dev/null && ${BAZEL} build ${BAZELFLAGS} //sys:kernel
installkernel:
	cd ${MONOREPO} && ${BAZEL} query ${BAZELFLAGS} //sys:kernel >/dev/null && mkdir -p ${DESTDIR}/boot/kernel && cp -R bazel-bin/sys/kernel/. ${DESTDIR}/boot/kernel/
clean:
	cd ${MONOREPO} && ${BAZEL} clean
cleandir distclean:
	cd ${MONOREPO} && ${BAZEL} clean --expunge
obj depend cleandepend:
	@echo 'nothing to do under Bazel'
]]
end

local out, dirs, nlinks, nshims = {}, {}, 0, 0
local function entries(dir)
  local r = {}
  local p = io.popen("ls -A " .. q(root .. "/" .. dir) .. " 2>/dev/null")
  for e in p:lines() do r[#r + 1] = e end
  p:close()
  table.sort(r)
  return r
end
local function emit_component(p, new)
  dirs[p] = true
  for _, e in ipairs(entries(new)) do
    if e ~= "Makefile" then   -- the shim takes that name
      out[#out + 1] = "ln -s " .. q(linkroot .. "/" .. new .. "/" .. e) .. " " .. q(p .. "/" .. e)
      nlinks = nlinks + 1
    end
  end
  out[#out + 1] = "cat > " .. q(p .. "/Makefile") .. " <<'MKVIEWS_EOF'\n" .. component_makefile(new) .. "MKVIEWS_EOF"
  nshims = nshims + 1
end
local function emit(node, oldpath)
  for cname, c in pairs(node.kids) do
    local p = oldpath == "" and cname or (oldpath .. "/" .. cname)
    if c.new and c.leaf then
      -- a file (or a renamed file): link it unless its parent directory is a wholesale link, handled by the caller
      dirs[dirname(p)] = true
      out[#out + 1] = "ln -s " .. q(linkroot .. "/" .. c.new) .. " " .. q(p)
      nlinks = nlinks + 1
    elseif c.dirnew then
      dirs[dirname(p)] = true
      emit_component(p, c.dirnew)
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
out[#out + 1] = "cat > Makefile <<'MKVIEWS_EOF'\n" .. root_makefile() .. "MKVIEWS_EOF"
nshims = nshims + 1
io.write("#!/bin/sh\n# mkviews ", which, ": ", nfiles, " files, ", nlinks, " links, ", nmissing or 0, " provenance entries no longer in the tree, ", nmapped or 0, " directories from native imports and the taxonomy map\nset -e\n")
for _, d in ipairs(dl) do io.write("mkdir -p ", q(d), "\n") end
for _, l in ipairs(out) do io.write(l, "\n") end
