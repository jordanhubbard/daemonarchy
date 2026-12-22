-- farmd config in Lua (the same keys as farmd.example.json). The chunk runs in a sandbox: no io, os or require;
-- env("NAME", "default") reads an environment variable. Check it with: farmd config check farmd.lua
local workers = tonumber(env("FARMD_WORKERS", "4"))

return {
  node = env("FARMD_NODE", "worker1"),
  listen = "0.0.0.0:7391",
  state_dir = "/var/db/farmd",
  max_running = workers,
  max_backlog = workers * 16,
  thresholds = { run = 0.80, reject = 0.95 },
  kinds = {
    bazel = { argv = { "/usr/bin/bazel" }, description = "bazel build or test", max_args = 32 },
  },
}
