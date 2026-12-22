-- farmctl fleet registry (Lua; the same table as JSON works too). Copy to ~/.config/farmctl/fleet.lua or the untracked
-- fleet/farmd-fleet.local.lua, or point at it with --registry FILE or FARMD_REGISTRY.
-- Every farmd listens on 127.0.0.1:7391 on its worker; endpoints here are local ends of ssh tunnels you keep open:
--   ssh -N -L 17391:127.0.0.1:7391 WORKER-SSH-ARGS     (jump host, port and key path as in your untracked farm.local.json)
-- No tokens here: an open farm needs none; otherwise name a token_file (mode 0600) that holds it.
local workers = {}
local function add(name, port) workers[#workers + 1] = { name = name, endpoint = "http://127.0.0.1:" .. port } end

add("amd64-a",     17391)   -- x86 builders
add("amd64-b",     17392)
add("amd64-c",     17393)
add("arm64-a",     17394)   -- aarch64 VMs behind a jump host
add("arm64-b",     17395)
add("arm64-c",     17396)
add("arm64-d",     17397)

return { workers = workers }
