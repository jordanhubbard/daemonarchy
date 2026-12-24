# build/platforms

One Bazel platform per CPU architecture of the FreeBSD workers: `//build/platforms:freebsd_amd64` and
`//build/platforms:freebsd_aarch64`. Rules that run host tools have no CPU in their action key, so without this an
arm64 and an amd64 build of the same package would share one shared-cache entry and one architecture would be served
the other's binaries. The platform's `exec_properties` (`daemonarchy.cpu`) separate the entries.

Select it with the configs in the root `.bazelrc`:

    bazel build --config=freebsd-amd64 //pkgs/archivers/lz4/...      # or --config=freebsd-aarch64

`scripts/fleet/farm.py` and `fanout.py` pick the config from each worker's `abi`. See [shared-caches](../../docs/roadmap/shared-caches.md).
