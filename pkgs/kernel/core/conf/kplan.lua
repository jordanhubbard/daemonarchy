-- kplan.lua: turn the build directory that config(8) wrote for a kernel into the compile plan Bazel uses.
--
-- usage: lua kplan.lua CONFIG_BUILD_DIR SYSROOT OUT.bzl
--
-- Daemonarchy 1.7 (BAZEL-001), sys/.  No make is run.  config(8) already expanded sys/conf/files*, options*
-- and the kernel configuration file into the generated Makefile; that file is plain data (variables OBJS,
-- CFILES, SFILES, MFILES, BEFORE_DEPEND and one rule per object).  This tool reads it as text, evaluates the
-- few make macros the rules use (NORMAL_C, NORMAL_S, NORMAL_M, OFED_C, ZSTD_C, ... as defined in
-- sys/conf/kern.pre.mk and kern.mk, read by hand) and writes a Starlark file with
--
--   KPLAN["flagsets"]   the distinct compiler argument lists (with $S, $GEN placeholders),
--   KPLAN["objs"]       (object, source relative to sys/, kind, flagset index) in link order,
--   KPLAN["mfiles"]     the kobj interface files (.m) whose _if.c/_if.h are generated,
--   KPLAN["before_depend"], KPLAN["cfiles_gen"] ... the generated sources and headers.
--
-- The output is checked in; //pkgs/kernel/core:kplan_check_<arch> regenerates it from config's output and fails when it
-- differs.  It replaces kplan.py (same output, byte for byte): the language of this tree's tools is C++ and Lua.

local CLANG_VERSION = 210108 -- clang 21.1.8: the kern.mk conditionals the plan depends on

local function die(msg)
  io.stderr:write(msg .. "\n")
  os.exit(1)
end

local function strip(s) return (s:match("^%s*(.-)%s*$")) end

local function split_ws(s)
  local t = {}
  for w in s:gmatch("%S+") do t[#t + 1] = w end
  return t
end

local function append(dst, src)
  for _, x in ipairs(src) do dst[#dst + 1] = x end
  return dst
end

local function concat_lists(...)
  local r = {}
  for _, l in ipairs({ ... }) do append(r, l) end
  return r
end

local function copy(l) return append({}, l) end

local function read_file(path)
  local f = io.open(path, "rb")
  if not f then return nil end
  local s = f:read("a")
  f:close()
  return s
end

local function starts_with(s, p) return s:sub(1, #p) == p end

local function ends_with(s, p) return p == "" or s:sub(-#p) == p end

local function plain_find(s, p) return s:find(p, 1, true) ~= nil end

-- The Makefile as logical lines: a trailing backslash joins the next line (with one space).
local function read_make(path)
  local s = read_file(path)
  if not s then die("cannot read " .. path) end
  local joined, cur = {}, ""
  for l in (s .. "\n"):gmatch("(.-)\n") do
    if ends_with(l, "\\") then
      cur = cur .. l:sub(1, -2) .. " "
    else
      joined[#joined + 1] = cur .. l
      cur = ""
    end
  end
  -- python's split("\n") on a text ending in a newline yields a final empty line, which is joined as well
  return joined
end

local function parse(path)
  local vars, rules, order = {}, {}, {}
  local last = nil
  for _, l in ipairs(read_make(path)) do
    if starts_with(l, "\t") then
      if last ~= nil then
        local r = rules[last][2]
        r[#r + 1] = strip(l)
      end
    elseif starts_with(l, "#") or strip(l) == "" or starts_with(l, ".") then
      last = nil
    else
      local name, op, val = l:match("^([A-Za-z_][A-Za-z_0-9.]*)%s*([?+!:]?)=%s*(.*)$")
      if name then
        vars[name] = { val, op .. "=" }
        last = nil
      else
        local tgt, rest = l:match("^([^%s:=][^:=]*):(.*)$")
        if tgt and rest:sub(1, 1) ~= "=" then
          tgt = strip(tgt)
          rules[tgt] = { split_ws(rest), {} }
          order[#order + 1] = tgt
          last = tgt
        end
      end
    end
  end
  return vars, rules, order
end

local function has(cfg, hdr, word)
  local s = read_file(cfg .. "/" .. hdr)
  return s ~= nil and plain_find(s, word)
end

local function base_cflags(cfg, vars, sysroot)
  local machine = vars["MACHINE"][1]
  local cpuarch = ({ amd64 = "amd64", arm64 = "aarch64" })[machine]
  local f = {}
  append(f, { "-O2", "-pipe", "-fno-strict-aliasing" })
  if vars["DEBUG"] then append(f, { vars["DEBUG"][1] }) end
  append(f, { "-nostdinc", "-I$GEN", "-I$S", "-I$S/contrib/ck/include" })
  append(f, { "-D_KERNEL", "-DHAVE_KERNEL_OPTION_HEADERS", "-include", "opt_global.h", "-fno-common" })
  append(f, { "-I$S/contrib/libfdt" })
  if machine == "arm64" then
    append(f, { "-I$S/contrib/device-tree/include" })
    local dts = read_file(sysroot .. "/dts/freebsd-compatible.dts")
    local a = dts:find("freebsd,dts-version", 1, true)
    local semi = dts:find(";", a, true)
    local ver = dts:sub(a, semi - 1):match("(%S+)$")
    append(f, { '-DLINUX_DTS_VERSION=\\"' .. ver .. '\\"' })
    if has(cfg, "opt_global.h", "PERTHREAD_SSP") then
      append(f, { "-mstack-protector-guard=sysreg", "-mstack-protector-guard-reg=sp_el0", "-mstack-protector-guard-offset=0" })
    end
  end
  if has(cfg, "opt_ddb.h", "DDB") or has(cfg, "opt_kdtrace.h", "KDTRACE_FRAME") or has(cfg, "opt_hwpmc_hooks.h", "HWPMC") then
    append(f, { "-fno-omit-frame-pointer", "-mno-omit-leaf-frame-pointer" })
  end
  -- kern.post.mk: reproducible paths, so __FILE__ and debug info name /usr/src/sys
  append(f, { "-ffile-prefix-map=$S=/usr/src/sys",
    "-ffile-prefix-map=$GEN=/usr/obj/usr/src/" .. machine .. "." .. cpuarch .. "/sys/" .. vars["KERN_IDENT"][1] })
  append(f, { "-fdebug-prefix-map=./machine=/usr/src/sys/" .. machine .. "/include" })
  if machine == "amd64" then
    append(f, { "-fdebug-prefix-map=./x86=/usr/src/sys/x86/include", "-fdebug-prefix-map=./i386=/usr/src/sys/i386/include" })
  end
  -- kern.mk
  if cpuarch == "aarch64" then
    append(f, { "-mgeneral-regs-only", "-ffixed-x18", "-mbranch-protection=standard", "-mno-outline-atomics" })
  end
  if cpuarch == "amd64" then
    append(f, { "-mcmodel=kernel", "-mno-red-zone", "-mno-mmx", "-mno-sse", "-msoft-float", "-fno-asynchronous-unwind-tables" })
  end
  append(f, { "-ffreestanding", "-fwrapv", "-fstack-protector-strong" })
  append(f, { "-gdwarf-4" })
  -- CWARNFLAGS (FORMAT_EXTENSIONS yes, clang)
  append(f, { "-Wall", "-Wstrict-prototypes", "-Wmissing-prototypes", "-Wpointer-arith", "-Wcast-qual", "-Wundef",
    "-Wno-pointer-sign", "-D__printf__=__freebsd_kprintf__", "-Wmissing-include-dirs",
    "-fdiagnostics-show-option", "-Wno-unknown-pragmas", "-Wswitch",
    "-Wno-error=tautological-compare", "-Wno-error=empty-body", "-Wno-error=parentheses-equality",
    "-Wno-error=unused-function", "-Wno-error=pointer-sign", "-Wno-error=shift-negative-value",
    "-Wno-address-of-packed-member" })
  if CLANG_VERSION >= 230000 then append(f, { "-Wno-error=unused-but-set-global" }) end
  append(f, { "-Wno-format-zero-length" })
  if cpuarch == "amd64" then append(f, { "-mno-aes", "-mno-avx" }) end -- CFLAGS.clang
  append(f, { "-std=gnu17" })
  return f
end

local NOW = {
  NO_WCONSTANT_CONVERSION = { "-Wno-error=constant-conversion" },
  NO_WSHIFT_COUNT_NEGATIVE = { "-Wno-shift-count-negative" },
  NO_WSHIFT_COUNT_OVERFLOW = { "-Wno-shift-count-overflow" },
  NO_WSELF_ASSIGN = { "-Wno-self-assign" },
  NO_WUNNEEDED_INTERNAL_DECL = { "-Wno-error=unneeded-internal-declaration" },
  NO_WSOMETIMES_UNINITIALIZED = { "-Wno-error=sometimes-uninitialized" },
  NO_WCAST_QUAL = { "-Wno-error=cast-qual" },
  NO_WTAUTOLOGICAL_POINTER_COMPARE = { "-Wno-tautological-pointer-compare" },
  NO_WMISLEADING_INDENTATION = { "-Wno-misleading-indentation" },
  NO_WUNUSED_BUT_SET_VARIABLE = { "-Wno-unused-but-set-variable" },
  NO_WBITWISE_INSTEAD_OF_LOGICAL = { "-Wno-bitwise-instead-of-logical" },
  NO_WSTRICT_PROTOTYPES = { "-Wno-strict-prototypes" },
  NO_WDEPRECATED_NON_PROTOTYPE = { "-Wno-deprecated-non-prototype" },
  NO_WDEFAULT_CONST_INIT_FIELD_UNSAFE = { "-Wno-default-const-init-field-unsafe" },
  WERROR = { "-Werror" },
}

local LINUXKPI_INCLUDES = { "-I$S/compat/linuxkpi/common/include", "-I$S/compat/linuxkpi/dummy/include",
  "-include", "$S/compat/linuxkpi/common/include/linux/kconfig.h" }

-- make's glob: * matches anything, every other character itself.
local function glob_match(pat, s)
  local lp = pat:gsub("[%^%$%(%)%%%.%[%]%+%-%?]", "%%%0"):gsub("%*", ".*")
  return s:match("^" .. lp .. "$") ~= nil
end

local function filter(words, keep)
  local r = {}
  for _, w in ipairs(words) do if keep(w) then r[#r + 1] = w end end
  return r
end

-- Apply make :M :N :C :S modifiers (the forms kern.pre.mk and the config output use).
local function modifiers(words, mods)
  for _, m in ipairs(mods) do
    local c = m:sub(1, 1)
    if c == "M" then
      local pat = m:sub(2)
      words = filter(words, function(w) return glob_match(pat, w) end)
    elseif c == "N" then
      local pat = m:sub(2)
      words = filter(words, function(w) return not glob_match(pat, w) end)
    elseif starts_with(m, "C/") or starts_with(m, "S/") then
      local pat, rep = m:match("^[CS]/([^/]*)/([^/]*)")
      if #words == 0 and pat == "^$" then
        words = { rep }
      else
        local nw = {}
        for _, w in ipairs(words) do
          if c == "C" then
            if pat:find("[%(%)%[%]%*%+%?%.\\|{}]") then die("unhandled modifier regular expression :" .. m) end
            local lp = pat:gsub("[%%%-]", "%%%0")
            nw[#nw + 1] = (w:gsub(lp, (rep:gsub("%%", "%%%%"))))
          else
            local lp = pat:gsub("[%^%$%(%)%%%.%[%]%*%+%-%?]", "%%%0")
            nw[#nw + 1] = (w:gsub(lp, (rep:gsub("%%", "%%%%"))))
          end
        end
        words = nw
      end
    else
      die("unhandled modifier :" .. m)
    end
  end
  return words
end

-- ${NAME:mod:mod} -> NAME, {mods}
local function split_colon(name)
  local parts = {}
  for p in (name .. ":"):gmatch("(.-):") do parts[#parts + 1] = p end
  local n = table.remove(parts, 1)
  return n, parts
end

local function var(cflags, name)
  local n, mods = split_colon(name)
  if n == "CFLAGS" then return modifiers(copy(cflags), mods) end
  if n == "ZSTD_DECOMPRESS_BLOCK_FLAGS" then return {} end -- gcc only (-fno-tree-vectorize)
  if NOW[n] then return copy(NOW[n]) end
  if n == "LINUXKPI_INCLUDES" then return copy(LINUXKPI_INCLUDES) end
  if n == "NORMAL_C" then return modifiers(concat_lists({ "-c" }, cflags, { "-Werror" }), mods) end
  if n == "NOSAN_C" then return concat_lists({ "-c" }, cflags, { "-Werror" }) end
  return nil
end

-- Split on spaces, keeping ${...} intact.
local function tokens(s)
  local out, cur, depth = {}, "", 0
  for i = 1, #s do
    local ch = s:sub(i, i)
    if ch == "{" then
      depth = depth + 1
    elseif ch == "}" then
      depth = depth - 1
    end
    if ch == " " and depth == 0 then
      if cur ~= "" then out[#out + 1] = cur end
      cur = ""
    else
      cur = cur .. ch
    end
  end
  if cur ~= "" then out[#out + 1] = cur end
  return out
end

local function expand_tok(t, cflags)
  local name, tail = t:match("^%${([^}]*)}(.*)$")
  if not name then return { t } end
  if starts_with(name, "CFLAGS:M-march=*:S/^$/-march=armv8-a/") then
    local mm = filter(cflags, function(w) return starts_with(w, "-march=") end)
    return { (mm[1] or "-march=armv8-a") .. tail }
  end
  local r = var(cflags, name)
  if r == nil then die("unknown make variable ${" .. name .. "}") end
  if tail ~= "" then r[#r] = r[#r] .. tail end
  return r
end

-- recipe: one rule line after the macro text. Returns kind, flags.
local function classify(recipe, cflags)
  local toks = tokens(recipe)
  local head = toks[1]
  local rest = { table.unpack(toks, 2) }
  local ex = {}
  if head ~= "${CC}" then
    for _, t in ipairs(rest) do append(ex, expand_tok(t, cflags)) end
  end
  local cf = cflags
  if head == "${NORMAL_C}" or head == "${NOSAN_C}" then
    return "c", concat_lists({ "-c" }, cf, { "-Werror" }, ex)
  end
  if head == "${NORMAL_C:N-fstack-protector*}" then
    return "c", concat_lists({ "-c" }, modifiers(cf, { "N-fstack-protector*" }), { "-Werror" }, ex)
  end
  if head == "${NORMAL_C:N-mbranch-protection*}" then
    return "c", concat_lists({ "-c" }, modifiers(cf, { "N-mbranch-protection*" }), { "-Werror" }, ex)
  end
  if head == "${NORMAL_M}" then
    return "m", concat_lists({ "-c" }, cf, { "-Werror" }, ex)
  end
  if head == "${NORMAL_S}" then
    return "s", concat_lists({ "-c", "-x", "assembler-with-cpp", "-DLOCORE" }, cf, { "-Werror" }, ex)
  end
  if head == "${ATH_C}" then
    return "c", concat_lists({ "-c" }, cf, { "-Werror", "-I$S/dev/ath", "-Wno-unused-but-set-variable" }, ex)
  end
  if head == "${LINUXKPI_C}" then
    return "c", concat_lists({ "-c" }, cf, { "-Werror" }, LINUXKPI_INCLUDES, ex)
  end
  if head == "${ZSTD_C}" then
    return "c", concat_lists({ "-c", "-DZSTD_HEAPMODE=1", "-I$S/contrib/zstd/lib/freebsd" }, cf,
      { "-I$S/contrib/zstd/lib", "-I$S/contrib/zstd/lib/common", "-Werror",
        "-Wno-missing-prototypes", "-U__BMI__", "-DZSTD_NO_INTRINSICS", "-DZSTD_DISABLE_ASM" }, ex)
  end
  if head == "${ZLIB_C}" then
    return "c", concat_lists({ "-c" }, cf, { "-Werror", "-Wno-cast-qual", "-Wno-deprecated-non-prototype",
      "-Wno-strict-prototypes" }, ex)
  end
  if head == "${OFED_C}" or head == "${MLXFW_C}" then
    local noi = filter(cf, function(w) return not starts_with(w, "-I") end)
    local onlyi = filter(cf, function(w) return starts_with(w, "-I") end)
    local ofed = concat_lists(noi, { "-DCONFIG_INFINIBAND_USER_MEM", "-I$S/ofed/include", "-I$S/ofed/include/uapi" },
      LINUXKPI_INCLUDES, onlyi, { "-Wno-cast-qual", "-Wno-pointer-arith", "-Wno-unused-but-set-variable" })
    local r = concat_lists({ "-c" }, ofed, { "-Werror" })
    if head == "${MLXFW_C}" then
      append(r, { "-I$S/contrib/xz-embedded/freebsd", "-I$S/contrib/xz-embedded/linux/lib/xz" })
    end
    return "c", concat_lists(r, ex)
  end
  if head == "${CC}" then
    -- a spelled-out command line: ${CC} -c [-o ${.TARGET}] <flags> ${.IMPSRC}
    local out = {}
    local skip = 0
    for _, t in ipairs(rest) do
      if skip > 0 then
        skip = skip - 1
      elseif t == "-o" then
        skip = 1
      elseif t ~= "${.IMPSRC}" then
        append(out, expand_tok(t, cflags))
      end
    end
    return "c", out
  end
  die("unhandled recipe: " .. recipe)
end

local function q(x)
  return '"' .. x:gsub("\\", "\\\\"):gsub('"', '\\"') .. '"'
end

local function in_list(l, x)
  for _, y in ipairs(l) do if y == x then return true end end
  return false
end

local function py_list(l)
  local t = {}
  for _, x in ipairs(l) do t[#t + 1] = '"' .. x .. '"' end
  return "[" .. table.concat(t, ", ") .. "]"
end

local function main(cfg, sysroot, outp)
  local vars, rules = parse(cfg .. "/Makefile")
  local machine = vars["MACHINE"][1]
  local cflags = base_cflags(cfg, vars, sysroot)
  local objs = split_ws(vars["OBJS"][1])
  local flagsets, fsidx = {}, {}
  local plan = {}
  local function addfs(fl)
    local k = table.concat(fl, "\0")
    if fsidx[k] == nil then
      flagsets[#flagsets + 1] = copy(fl)
      fsidx[k] = #flagsets - 1
    end
    return fsidx[k]
  end
  for _, o in ipairs(objs) do
    if rules[o] == nil then
      -- generated C source (rpcgen output) compiled by the default .c.o rule: no -Werror
      local gsrc = o:sub(1, -3) .. ".c"
      if rules[gsrc] == nil then die("no rule for " .. o) end
      plan[#plan + 1] = { o, "$GEN/" .. gsrc, "c", addfs(concat_lists({ "-c" }, cflags)) }
    else
      local deps, recipe = rules[o][1], rules[o][2]
      local src = filter(deps, function(d) return starts_with(d, "$S/") end)
      local gen = filter(deps, function(d) return not starts_with(d, "$S/") end)
      local rr = filter(recipe, function(r) return not plain_find(r, "NORMAL_CTFCONVERT") end)
      if o == "elf-vdso.so.o" or o == "elf-vdso32.so.o" or o == "tegra210_xusb.fwo" or #rr == 0
          or starts_with(rr[1], "env ") or starts_with(rr[1], "sh ") or starts_with(rr[1], "uudecode")
          or plain_find(rr[1], "NORMAL_FWO") then
        plan[#plan + 1] = { o, src[1] and src[1]:sub(4) or "", "special", -1 }
      else
        -- the .m rules put the interface file first; the compile is of the generated .c
        local kind, flags = classify(rr[1], cflags)
        if #rr > 1 then die("multi-line recipe for " .. o .. ": " .. table.concat(rr, " | ")) end
        local srcrel
        if kind == "m" then
          srcrel = src[1]:sub(4)
        else
          srcrel = src[1] and src[1]:sub(4) or ""
        end
        -- a source that is itself generated (not under $S) lives in the build directory
        if #src == 0 then srcrel = "$GEN/" .. gen[1] end
        plan[#plan + 1] = { o, srcrel, kind, addfs(flags) }
      end
    end
  end
  -- SYSTEM_OBJS = locore.o ${MDOBJS} ${OBJS} config.o env.o hints.o vnode_if.o force-dynamic-hack.pico, then vers.o
  -- (kern.pre.mk, kern.post.mk).  config.o env.o hints.o vers.o vnode_if.o are `${NORMAL_C}` (kern.post.mk).
  local kind, flags = classify(rules["locore.o"][2][1], cflags)
  local pre = { { "locore.o", rules["locore.o"][1][1]:sub(4), kind, addfs(flags) } }
  local nc = addfs(concat_lists({ "-c" }, cflags, { "-Werror" }))
  local post = {}
  for _, x in ipairs({ "config", "env", "hints", "vnode_if" }) do
    post[#post + 1] = { x .. ".o", "$GEN/" .. x .. ".c", "c", nc }
  end
  local vers = { "vers.o", "$GEN/vers.c", "c", nc }
  -- objects the make rules do not run ${NORMAL_CTFCONVERT} on (locore.o: the assembler entry; vdso: special)
  local noctf = { "locore.o" }
  for _, o in ipairs(objs) do
    if rules[o] ~= nil then
      local any = false
      for _, l in ipairs(rules[o][2]) do
        if plain_find(l, "NORMAL_CTFCONVERT") then any = true end
      end
      if not any then noctf[#noctf + 1] = o end
    end
  end
  local mfiles = {}
  if vars["MFILES"] then
    for _, m in ipairs(split_ws(vars["MFILES"][1])) do mfiles[#mfiles + 1] = m:sub(4) end
  end
  local sfiles = {}
  if vars["SFILES"] then
    for _, s in ipairs(split_ws(vars["SFILES"][1])) do sfiles[#sfiles + 1] = s:sub(4) end
  end
  local out = {}
  local function w(s) out[#out + 1] = s end
  w("# Generated by sys/conf/kplan.lua from config(8)'s output for " .. machine .. "/" .. vars["KERN_IDENT"][1] ..
    ". Do not edit; //sys:kplan_check_" .. machine)
  w("# regenerates it from config(8) and fails when it differs (lua sys/conf/kplan.lua DIR sys OUT.bzl).")
  w("KPLAN_" .. machine:upper() .. " = {")
  w("    \"ident\": '" .. vars["KERN_IDENT"][1] .. "',")
  w("    \"machine\": '" .. machine .. "',")
  w("    \"machine_arch\": '" .. vars["MACHINE_ARCH"][1] .. "',")
  w('    "base_cflags": [')
  for _, x in ipairs(cflags) do w("        " .. q(x) .. ",") end
  w("    ],")
  w('    "flagsets": [')
  for _, fs in ipairs(flagsets) do
    w("        [")
    for _, x in ipairs(fs) do w("            " .. q(x) .. ",") end
    w("        ],")
  end
  w("    ],")
  w('    "objs": [')
  for _, e in ipairs(plan) do w(string.format('        ("%s", "%s", "%s", %d),', e[1], e[2], e[3], e[4])) end
  w("    ],")
  w('    "pre_objs": [')
  for _, e in ipairs(pre) do w(string.format('        ("%s", "%s", "%s", %d),', e[1], e[2], e[3], e[4])) end
  w("    ],")
  w('    "post_objs": [')
  for _, e in ipairs(post) do w(string.format('        ("%s", "%s", "%s", %d),', e[1], e[2], e[3], e[4])) end
  w("    ],")
  w(string.format('    "vers_obj": ("%s", "%s", "%s", %d),', vers[1], vers[2], vers[3], vers[4]))
  w('    "noctf": ' .. py_list(noctf) .. ",")
  w('    "mfiles": [')
  for _, m in ipairs(mfiles) do w('        "' .. m .. '",') end
  w("    ],")
  w('    "before_depend": ' .. py_list(split_ws(vars["BEFORE_DEPEND"][1])) .. ",")
  w('    "sfiles": ' .. py_list(sfiles) .. ",")
  w("}")
  local f = assert(io.open(outp, "wb"))
  f:write(table.concat(out, "\n") .. "\n")
  f:close()
  io.stderr:write(string.format("%d objects, %d flagsets\n", #plan, #flagsets))
end

main(arg[1], arg[2], arg[3])
