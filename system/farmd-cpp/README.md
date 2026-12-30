# farmd-cpp: the farm service

`farmd` runs on every 1.7 host and accepts tasks (Bazel builds, copies, installs) from agents, services and the `make`
shim, with a bounded queue, back-pressure from the node's own CPU, memory and disk measurements, and re-adoption of
running tasks after a restart. `farmctl` is its client. `make` (from `make_shim.cpp`) is the thin `/usr/bin/make`
shim that turns a conventional target into one Bazel job on the local farmd. Everything is C++17 and the standard
library; configuration is JSON or Lua. Full design and the agent quick start: [farm-service](../../docs/roadmap/farm-service.md);
the mesh: [farm-mesh](../../docs/roadmap/farm-mesh.md); shims: [make-pkg-shims](../../docs/make-pkg-shims.md);
manual page: `man/farmd.8` (its `farmctl` command list is shorter than `farmctl --help`, which is authoritative).

The build farm drivers are part of `farmctl`: `farmctl farm sync|targets|plan|run|stop` (static partition, `farm_driver.cpp`), `farmctl fanout` (1:n submit and collect, `fanout.cpp`) and `farmctl scrape` (metrics recorder, `scrape.cpp`); `farm_exec.cpp` runs ssh and git; `srcsync.cpp` (shards: publish, fetch, gc, gzip and tar over zlib), `srcsync_service.cpp` (the worker endpoints `/v1/srcsync/*`) and `farm_shards.cpp` (the driver side, `farmctl srcsync`) replaced `scripts/fleet/srcsync.py`; nothing in the farm calls Python. The sources link zlib (the in-tree `//pkgs/devel/libz:z` on FreeBSD, `-lz` elsewhere). They are tested without a farm by `fanout_test`, `farm_driver_test` and `scrape_test` (a scripted `Env`, `farm_fake_env.hpp`) and against real processes, a loopback farmd and a git repository by `farm_env_test`. Usage: [farm-usage](../../docs/farm-usage.md).

## Build and test

    bazel build //system/farmd-cpp:farmd //system/farmd-cpp:farmctl //system/farmd-cpp:make
    bazel test  //system/farmd-cpp/...

(On the Linux dev hosts add the startup option and cache flag from [HACKING.md](../../HACKING.md#developing-daemonarchy-17).)

## Run

    farmd serve --config CONFIG            # also: farmd config check FILE, farmd token create, farmd bundle
    farmctl status
    farmctl task run bazel /path/to/tree --output_user_root=/path/to/out build //pkgs/archivers/gzip/...
    farmctl fleet status --registry fleet/farmd-fleet.local.lua

`farmctl --help` lists every command and exit code (3 means the node refused: back-pressure; 4 unreachable; 7 detached).
Task kinds are in `etc/kinds.d/` (`bazel`, `bazel-big` (48 GiB disk limit, for large builds: install the file on a worker that has the disk), `cp`, `dinst-install`, `dinst-pkg`).

## Layout of etc/

| File | Use |
|---|---|
| `farmd.example.json`, `farmd.example.lua`, `farmd.base.json`, `farmd.worker.json`, `farmd.system.json`, `farmd.linux.json` | Example and base configurations for the node roles. |
| `farmd-local-setup.sh` | Make this host a farm of one: install farmd as a service on a local unix socket with the shim kinds (also run by the image build). |
| `farmd-run` | Fixed launcher: starts the installed version and rolls back a version that never reported healthy. |
| `rc.d/farmd`, `farmd.service`, `farmd-system.service`, `farmd.sysusers.conf` | FreeBSD rc.d and systemd service files. Both run `farmd supervise` (`supervisor.hpp`): it starts farmd-run and restarts farmd on exit, on a hang, and when the config, the network addresses or the disk space changed. |

Deploying and tuning workers from a controller is done by the scripts in [scripts/fleet](../../scripts/fleet/README.md).
