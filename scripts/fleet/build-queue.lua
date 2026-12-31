#!/usr/bin/env lua5.4
-- build-queue.lua: reconcile docs/roadmap/build-queue.md with the farm.
--
--   build-queue.lua status    [--ledger FILE] [--endpoint URL]...
--   build-queue.lua reconcile [--ledger FILE] [--endpoint URL]... [--dry-run]
--
-- The ledger holds the durable intent: one row per build or check, with a stable ID, the exact commit, the ABI and the command.
-- The farm holds the live state: every open row is a mesh job whose key is the row ID (`farmctl mesh submit --key ID --retries N`),
-- so the job record is replicated across the mesh, survives the loss of the submitting host, and moves to another worker of the
-- right ABI when its worker is lost. Reconcile is idempotent: a row whose key the mesh already knows is never submitted again.
--
-- Reconcile never edits the ledger and never invents a receipt. A row that has succeeded is reported "finished: record the receipt";
-- a row that failed is reported and NOT resubmitted (a real failure is for a person to read; only a lost worker is retried).
--
-- Environment: FARMCTL (default farmctl), FARM_ENDPOINTS (space separated, tried in order), FARM_RETRIES (default 3), FARM_WALL (seconds, default 28800), FARM_MEM_MIB (default 6144).

local farmctl = os.getenv("FARMCTL") or "farmctl"
local retries = tonumber(os.getenv("FARM_RETRIES") or "3")
local mem = os.getenv("FARM_MEM_MIB") or "6144"   -- MiB a job may use: the node default (2 GiB) killed the linsysfs module build (memory limit exceeded, 2026-12-31); 6144 is within every worker's ceiling
local wall = os.getenv("FARM_WALL") or "28800"   -- seconds a job may run: the node default (4 h) killed the 2026-12-30 linsysfs build (a request above the node maximum is refused)
local ledger = "docs/roadmap/build-queue.md"
local endpoints, dry, verb = {}, false, nil

local function sq(s) return "'" .. tostring(s):gsub("'", "'\\''") .. "'" end

local i = 1
while i <= #arg do
  local a = arg[i]
  if a == "--ledger" then ledger = arg[i + 1]; i = i + 1
  elseif a == "--endpoint" then endpoints[#endpoints + 1] = arg[i + 1]; i = i + 1
  elseif a == "--dry-run" then dry = true
  elseif not verb then verb = a
  else io.stderr:write("build-queue: unexpected argument " .. a .. "\n"); os.exit(2) end
  i = i + 1
end
if verb ~= "status" and verb ~= "reconcile" then
  io.stderr:write("usage: build-queue.lua status|reconcile [--ledger FILE] [--endpoint URL]... [--dry-run]\n"); os.exit(2)
end
if #endpoints == 0 then
  for e in (os.getenv("FARM_ENDPOINTS") or "http://freebsd.local:7391"):gmatch("%S+") do endpoints[#endpoints + 1] = e end
end

local function run(cmd)
  local p = io.popen(cmd .. " 2>&1", "r")
  local out = p:read("a"); local ok, _, code = p:close()
  return (ok and true or false), code or 0, out
end

-- Rows: | ID | Covers | ABI | Ref | Command | Status |   (no '|' inside a cell; the command is in backticks)
local function parse(path)
  local f, err = io.open(path, "r")
  if not f then io.stderr:write("build-queue: " .. tostring(err) .. "\n"); os.exit(2) end
  local rows, seen = {}, {}
  for line in f:lines() do
    if line:match("^|") then
      local cells = {}
      for c in line:gsub("^|", ""):gsub("|%s*$", ""):gmatch("([^|]*)|?") do cells[#cells + 1] = (c:gsub("^%s+", ""):gsub("%s+$", "")) end
      local id = cells[1]
      if id and id:match("^[A-Z][A-Z0-9]*%-[A-Za-z0-9._-]+$") then
        if #cells < 6 then io.stderr:write("build-queue: row " .. id .. " has " .. #cells .. " cells, need 6\n"); os.exit(2) end
        if seen[id] then io.stderr:write("build-queue: duplicate ID " .. id .. "\n"); os.exit(2) end
        seen[id] = true
        local cmd = cells[5]:match("^`(.*)`$")
        if not cmd then io.stderr:write("build-queue: row " .. id .. ": the command must be in backticks\n"); os.exit(2) end
        if not cells[4]:match("^%x+$") or #cells[4] ~= 40 then
          io.stderr:write("build-queue: row " .. id .. ": Ref must be a full 40-hex commit\n"); os.exit(2) end
        if cells[3] ~= "amd64" and cells[3] ~= "aarch64" then
          io.stderr:write("build-queue: row " .. id .. ": ABI must be amd64 or aarch64\n"); os.exit(2) end
        rows[#rows + 1] = { id = id, covers = cells[2], abi = cells[3], ref = cells[4], cmd = cmd, status = cells[6] }
      end
    end
  end
  f:close()
  return rows
end

-- The job as run on whichever worker takes it: fetch the exact commit if this worker has not got it, then run the command in it.
local function script(r)
  return table.concat({
    "set -e", "R=$HOME/bz/farm/" .. r.ref, "M=$HOME/bz/mirror.git",
    'if [ ! -d "$R" ]; then',
    '  [ -d "$M" ] || git init --bare -q "$M"',
    '  git -C "$M" cat-file -e ' .. r.ref .. '^{commit} 2>/dev/null || git -C "$M" fetch -q --depth 1 https://github.com/jordanhubbard/daemonarchy ' .. r.ref,
    '  rm -rf "$R.part" && mkdir -p "$R.part"',
    '  git -C "$M" -c core.packedGitWindowSize=16m -c core.packedGitLimit=64m -c core.deltaBaseCacheLimit=16m archive ' .. r.ref .. ' | tar -x -C "$R.part" && mv "$R.part" "$R"',
    "fi", 'cd "$R"', "export PATH=$HOME/bz/bin:$PATH LANG=C.UTF-8 LC_ALL=C.UTF-8",
    "OUT=$HOME/bz/farm-out/" .. (r.id:gsub("%-r%d+$", "")):lower() .. "; export OUT", r.cmd,
  }, "\n")
end

-- The job record from the first endpoint that answers: nil when no endpoint answered, false when the mesh does not know the key.
local function job(key)
  local answered = false
  for _, e in ipairs(endpoints) do
    local ok, code, out = run(farmctl .. " --endpoint " .. sq(e) .. " --json mesh job " .. sq(key))
    if ok then
      -- keys are sorted, so the record's own state is the one right after its spec (the attempts carry states of their own)
      local state = out:match('"spec":%b{},"state":"([^"]*)"')
      return { state = state or "unknown", endpoint = e }
    end
    if out:find("not_found", 1, true) then answered = true end
  end
  if answered then return false end
  return nil
end

local rows = parse(ledger)
local counts, bad = {}, false
for _, r in ipairs(rows) do
  local state
  if r.status:match("^done") then state = "done"
  elseif r.status ~= "open" then state = "held (" .. r.status .. ")"
  else
    local j = job(r.id)
    if j == nil then state = "NO ENDPOINT ANSWERED"; bad = true
    elseif j == false then
      if verb == "reconcile" and not dry then
        local sent
        for _, e in ipairs(endpoints) do
          local ok, _, out = run(farmctl .. " --endpoint " .. sq(e) .. " mesh submit --key " .. sq(r.id) .. " --retries " .. retries .. " --wall " .. wall .. " --mem-mib " .. mem ..
                                 " --arch " .. r.abi .. " sh " .. sq(script(r)))
          if ok then sent = out:gsub("%s+$", ""); break end
          if out:find("conflict", 1, true) or out:find("exists", 1, true) then sent = "already known"; break end
        end
        state = sent and ("SUBMITTED " .. sent) or "SUBMIT FAILED"; bad = bad or not sent
      else state = (dry and "would submit" or "NOT SUBMITTED") end
    elseif j.state == "succeeded" then state = "finished: record the receipt, then mark the row done"
    elseif j.state == "failed" or j.state == "gave-up" or j.state == "cancelled" then state = j.state .. ": read the log; not resubmitted"; bad = true
    else state = j.state end
  end
  counts[state:match("^%S+")] = (counts[state:match("^%S+")] or 0) + 1
  print(string.format("%-16s %-8s %s", r.id, r.abi, state))
end
os.exit(bad and 1 or 0)
