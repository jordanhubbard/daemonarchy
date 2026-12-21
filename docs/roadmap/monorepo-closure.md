# The 1.7 required closure

- **Status:** defined by decision; the closure tool and the status table are in progress.
- **Decision (operator, 2026-12-20):** the required closure for 1.7 is the union of the `base` and `desktop` manifests (`profiles/base.manifest.json`, `profiles/desktop.manifest.json`); `desktop` includes `base`. All distribution closures are manifest driven ([distribution manifests](distribution-manifests.md)). The `worker`, `docker-host`, `rescue` and hardware-overlay profiles are optional manifests and add nothing to the required closure or to the priorities. Anything a build worker needs (Bazel, the JDK, toolchains) is a build dependency, listed apart from the runtime closure.
