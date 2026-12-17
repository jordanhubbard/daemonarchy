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

## literate-ai 1.5.2 does not install cleanly on FreeBSD (2026-12-17)

The generator imports `literate_ai`, so it must run where the wheel is installed. On `msibsd.local` (FreeBSD
16.0-CURRENT amd64, Python 3.12), a plain `pip install` of the 1.5.2 wheel (SHA-256 `63f713c5…`, the recorded
release hash) fails: its pinned dependency `cryptography==50.0.1` has no FreeBSD wheel and pip tries to build it with
a Rust toolchain that the host does not have. `jsonschema` is expected to need a native Rust package too
(`rpds-py`); that was not reached.

What was done in a private venv (`~/bz/litai-venv`, `--system-site-packages`): installed the wheel with `--no-deps`.
`import literate_ai` and the retained-project profile contract import succeed. The CLI was not run, five required
pure-Python dependencies are not installed (a pip batch install failed, cause not examined), and the system
packages that stand in for pinned ones differ from the pins (`cryptography` 51.0.1 against 50.0.1, `certifi`
2026.10.23 against 2026.7.22, `PyYAML` 6.0.3 against 6.0.4). A run in that state is not the pinned
runtime, so it cannot produce a plan that counts as evidence.

Side effects on that host: `pkg install py312-cryptography` upgraded the installed 50.0.2 to 51.0.1, which broke
`py312-pyopenssl`'s constraint (`cryptography<51`); `py312-pyopenssl` was then upgraded from 26.4.0 to 26.5.1 to
restore it.

Options, not chosen: generate the manifest and profile on Linux (sparky, where the pinned venv exists) from a
FreeBSD-captured inventory, which fits because the generator only reads and hashes; or provide the pinned
dependencies for FreeBSD. This is another reason the 1.7 retained run needs a defined, reproducible worker
runtime and not a per-host install.

