# Draft Bazel retained profile (1.7): provenance and unknowns

DRAFT, unqualified. Nothing here asserts a build, test, signing, acceptance or release result. It replaces the
poudriere path in [PROVENANCE.md](PROVENANCE.md) for 1.7: the operator ruled out poudriere, `pkg` and `make`
(2026-12-17), so the 1.5.0 `build-iso.sh` draft does not carry over. No signing key is read, named or copied and
the `authority-reviewed` marker and every `--authorize-*` flag belong to the operator.

## What exists

- `closure-spec.bazel.json`: the tools a Bazel test run needs (62 names: shell utilities, `python3.12`, `lua54`,
  `luac54`, `bazel`, `java`), the Python 3.12 stdlib subset and the OpenJDK 21 tree, and two ambient inputs
  (the dynamic linker and `/bin/sh`).
- `closure-inventory.bazel.json`: that spec observed read-only on `msibsd.local` (FreeBSD 16.0-CURRENT amd64) on
  2026-12-17: 60 distinct tools, 74 shared libraries, owners, sizes, modes and SHA-256. It ran no project code.
- `run-bazel-tests.sh`: the retained-run wrapper. It points `JAVA_HOME` at the captured JDK, uses a private
  Bazel output root under the run's `TMPDIR`, runs `bazel test --config=freebsd` on `//tests:all` and writes the
  build event log to `OUTDIR/bep.json`. It needs no root.

## What does not exist

- **No profile and no manifest.** `draft-retained-inputs.py` still generates the 1.5.0 poudriere profile. It must be
  parameterized for this spec, wrapper and test list before `profile.bazel.draft.json`, a test policy or a retained
  manifest can be produced, and none was.
- **No retained plan.** `litai build --retained-project-plan` was not run, so there is no plan identity to authorize.
- **Nothing was staged or relocated.** The captured tools were hashed, not executed from a staged `closure/` tree.
  Whether `bazel`, which unpacks itself and starts a JVM server, runs from a relocated prefix is untested.

## Unknowns

- 27 inventory problems, all "libjvm.so not found" for JDK libraries. The JDK resolves `libjvm.so` from its own
  `lib/server` at run time, so these are expected, but the claim is untested here.
- **Network.** Bazel resolves modules from the Bazel Central Registry on a first run. Those bytes have no retained
  identity here. `MODULE.bazel.lock` pins them for a later offline check, which is not done.
- **Exclusions.** `installer_progress_py` times out natively (undiagnosed) and `qemu_worker_py` needs QEMU. Both are
  excluded in the wrapper, in plain view. Native result before this draft: 90 of 92 targets pass.
- **Acceptance.** The Bazel run is a test run. It produces no image, so it is not an acceptance of an image and no
  acceptance policy is drafted. What the 1.7 retained build should finally wrap (a Nix package set and image
  built by Bazel on the distributed workers) is not built yet.
- **Workers.** The inventory binds one host's bytes. Distributed parallel workers each need their own inventory, or
  a captured closure that is the same on all of them.
