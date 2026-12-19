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


## Retained-project plan on `msibsd.local` (2026-12-18)

`litai rebuild . --target freebsd --retained-project MANIFEST --retained-project-profile tools/retained-draft/profile.bazel.draft.json
--retained-project-plan` returned `ok: true`, `admitted: false` on `msibsd.local` (FreeBSD 16.0-CURRENT amd64) with `litai` 1.5.2 in a
virtual environment holding the exact pinned dependencies (`cryptography` 50.0.1 and `rpds-py` built from source with the `rust` package).
Plan authorization identity `sha256:be50ea45ec32cc345576c21d171744de5c146e9115a232006d1d9e0a81a0cb0c`; manifest
`sha256:fa7ca340f6f497251ac74a61c59d08af1b88ca91ad85bd36cec157e72483d521` (2599 members, 306 directories), profile
`sha256:326e9f903836cb34acd7a8670cb15aeaa835e070027d2ab843b7a1e07e53d197`. A plan grants no admission and is not evidence of a build or a test.

What it took, in order: the closure inventory now treats a library the JDK tree carries itself (`libjvm.so`) as resolved (no problems); the profile needs
an independent acceptance stage; acceptance cases must run an executable the build action exports (`bazel/bazel-verify`, installed by
`run-bazel-tests.sh`); `--target freebsd` is required, because the plan refuses a profile that names another target or worker; and the manifest must be
generated on the worker that plans (a manifest generated on Linux differed by 83 bytes in tree contents and was refused: "Retained input inventory changed").

**Not done.** No `--authorize-retained-project` (the operator's step), no live run, no receipt, so `verification/current.json` is still missing.
The Nix half is not a profile action: a non-root `nix-build` against a private store (`--store local?root=...`, no sandbox) crashed with a segmentation
fault (exit 139) with the trial Nix 2.37, and a root-owned `/nix` needs root, which a sealed run does not have. Also open: the ambient inputs (dynamic
linker, `/bin/sh`) have no preflight action here, `daemonarchy-src` is not a retained input (so `//bin:bin_nix` is built by the wrapper, not by this profile),
and the two excluded tests stay excluded (`installer_progress_py` times out, `qemu_worker_py` needs QEMU).

### First live-run attempt (2026-12-18): what the observers refused

The plan above was authorized by the operator, and the live run started on `msibsd.local` stopped before any action ran, three times:

1. `Retained snapshot must be outside source root`: the run directory comes from `--obj-dir`, which defaults to `_build` inside the tree; pass `--build-dir` and `--obj-dir` outside it.
2. `retained.dependencies.observation-rejected: Conflicting library maps are not qualified`: the host's `/usr/local/etc/libmap.d/mesa.conf` and `nvidia.conf` map `libGLX_indirect.so.0` differently. The host's desktop graphics configuration is not part of a sealed build; for the run `nvidia.conf` was moved aside and restored afterwards by `trap`. A clean base-image worker has no such conflict.
3. `no architecture-compatible exact ELF image satisfies a required import`: the JDK libraries import `libjli`, `libjvm`, `libjava`, `libawt` and `libnet` from their own directories, which the profile did not list as library paths, and Python's `_sqlite3` imports `libsqlite3.so.0`, which was never captured because the closure inventory skipped symlinked `.so` files. Both are fixed (the profile lists `openjdk21/lib` and `openjdk21/lib/server`; the inventory scans a symlink to a regular file), which changed the manifest and profile, so the plan identity changed:
   plan `sha256:1f371460ba040a1cf925ce5874a1bec27560a97d7d762f7b7e16f5a4b0ad902a`, manifest `sha256:17bc954f0e58e66ac083823dc7a4bd37ff9c31b1efc4a4568f025a4397580bf4`,
   profile `sha256:218667795fae102d91cc7e0945f7952956b0cfc882dc3ed03d727324c3afad56`. The earlier plan identity `be50ea45…` is superseded and not reused.

### First live run (2026-12-18, plan `1f371460…`, authorized by the operator): not accepted

The run executed on `msibsd.local` and the `bazel-tests` action exited nonzero after 338 s (`TESTS_FAILED`). **66 of 95 tests passed, 28 failed and 1 timed out** (`remote_worker_sh`). No later
action ran, no receipt was produced and `verification/current.json` is still missing. The same suite passed 90 of 92 targets natively (outside the sealed environment), so the failures
come from the sealed PATH: the closure lacked tools that the tests and Bazel's `test-setup.sh` call by name. Counted in the test logs: `jq` (666 times), `whoami` (95), `sha256sum` (22),
`git` (18), `tty`, `install`, `ssh-keygen`, `sync`, `cmp`, `seq`, `truncate`, `timeout`, `setsid`, `od`, `cksum`, `shasum`, `luac`, `lua5.4`, and `cc` (one test). The raw build events and the
action's output are in the run directory on that host; nothing was edited to make a test pass.

Changes for the next plan: the closure now carries `jq`, `whoami`, `sha256sum`, `tty`, `install`, `ssh-keygen`, `sync`, `cmp`, `seq`, `truncate`, `timeout`, `setsid`, `od`, `cksum`, `git`, and the
names `luac` and `lua5.4`; `//tests:vt_console_colors_py` is excluded in plain view (it needs a C compiler and system headers, which the closure does not carry), beside `installer_progress_py` and
`qemu_worker_py`. `git` runs its helpers from the host's `/usr/local/libexec/git-core` (an ambient input the closure does not pin), and `shasum` (a Perl script) is not carried, so
`verified_artifact_cache_py` may still fail. New plan `sha256:2cb60bc67453e2f987caa30bdcd53da7b4d3062bdb7011afa897c3ce8ef8f044`, manifest `sha256:917ff60324264eabffe378e8a8fafd294784ffc72480191c569147ac732a8ba6`,
profile `sha256:4139cac2048615691c984fd136d523317afec2364eaf7e130e349d2ec83a0c10`; it needs its own authorization.

### Second live run (2026-12-18, plan `2cb60bc6…`, authorized by the operator): not accepted

**90 of 94 tests passed, 4 failed** (`installed_boot_network_sh`, `remote_debug_events_py`, `sdk_windows_py`, `verified_artifact_cache_py`); `bazel-tests` exited `TESTS_FAILED`, no later action ran, no
receipt. Causes, from the test logs: `flock` is not in the closure (`installed_boot_network_sh`); `AF_UNIX path too long` in two tests, because the run directory under the operator-chosen `--obj-dir`
(`~/bz/live-obj`) and Bazel's per-test directories exceed FreeBSD's 104-byte socket path limit; `shasum` is not in the closure (`verified_artifact_cache_py`).

Changes for the next plan: the closure carries `flock` and `shasum` (a Perl script: its `#!/usr/local/bin/perl` interpreter is recorded as an ambient input and is not pinned), and
`run-bazel-tests.sh` passes `--test_tmpdir="$TMPDIR/t"`. Use a short `--obj-dir` (for example `/tmp/lo`). New plan
`sha256:7fe0992c0aa92127e840819e20c3ce7c6f2379a1462e72f67cfcae403ae99f0e`, manifest `sha256:a72775ec4f5ceda25e73e5a215de1912305b48146294f545917f91703208f66a`,
profile `sha256:0a737452ed9d9844b0fff342bcb07026c081b64d55054678b88526d478cb5281`; it needs its own authorization.

### Live runs 3 to 10 (2026-12-18): accepted at plan `189b143a…`

The operator allowed the agent to authorize each new plan identity during the make-to-Bazel conversion (2026-12-18). Each row is one live run on `msibsd.local`, run under the identity it was planned with
(`~/bz/cycle.sh`: regenerate the inputs, plan, authorize that identity, run; `nvidia.conf` moved aside and restored by `trap`). Results are read from the raw build events and the stored action output.

| Run | Plan identity | Result | Cause of the stop, and the fix |
| --- | --- | --- | --- |
| 3 | `7fe0992c…` | 93 of 94 | `apple_firmware_offline_sh` exited 141 (SIGPIPE): `grep -n … \| head -1` inside `$(...)` under `pipefail`. Fixed in the test (`grep -m1`). |
| 5 | `c0fd46ae…` | 93 of 94 | `remote_debug_events_py`: `AF_UNIX path too long` (FreeBSD allows 103 bytes). |
| 6, 7, 8 | `5086c27c…`, `138269a0…`, `a6ce2951…` | 93 of 94 | The same test; a short `TMPDIR` or `--test_tmpdir` for the wrapper did not help (Bazel resolves symlinks; the test's temporary directory was still deep). The wrapper keeps a short scratch `--test_tmpdir`. |
| 9 | `ab491427…` | 94 of 94 tests passed, build `SUCCESS`; stopped at acceptance | The test now binds its socket in its own short directory. `bazel:report-matches-events` failed: the verifier counted event lines that only reference a test summary (no `overallStatus`), 188 entries for 94 tests. Verifier fixed and checked against these outputs. |
| 10 | `189b143a…` | **admitted, outcome `passed`; 94 passed, 0 failed, 0 skipped** | Receipt identity `sha256:0b67431b0f15e7cc93dc725d651524ffd5bbe253c049542877ecb058f561aeb4`. |

Run 10 reported `conversion_advanced: false`, `package_qualified: false`, `release_authority: original-source`, `release_authorized: false`, `verification_scope: local-runtime`. It is an accepted retained test run
(Bazel tests, docs tree, independent acceptance), not a package or a release. The raw custody of run 10 is kept on the worker outside the repository. The test policy lists 94 cases; `installer_progress_py`, `qemu_worker_py`
and `vt_console_colors_py` are excluded in plain view. Ambient inputs this run still depends on: the host's `/usr/local/libexec/git-core` and `/usr/local/bin/perl` (for `shasum`), and the dynamic linker and `/bin/sh`.

### Promotion evidence and the 300-second window (2026-12-18)

Runs 11 and 13 (`--retain-promotion-evidence`) stopped with `retained.promotion.capture-deadline`. The capture window is fixed at 300 seconds (`HistoricalReadPolicy.timeout_seconds`; the CLI only accepts tighter limits).
Profiling run 13 (a wrapper logged every `verify_retained_project_inputs` call) showed that one currentness check re-hashes the source tree three times and the snapshot four times, about 26 seconds for the
then 500 MB of inputs, and that the capture makes about seven such checks after the run. The inputs were a 235 MB full JDK, and a 344 MB core file left in the project root by an aborted profiling run.

| Change | Effect |
| --- | --- |
| `closure-spec.bazel.json`: the JDK tree is a `jlink` runtime of the modules Bazel loads (built by `closure-inventory.py`; Bazel starts and runs tests on it) | JDK 235 MB to 57 MB; one verification 1.9 s to 0.9 s |
| The core file removed | no longer an input |
| `literate.project.json`: `test_receipt_policy.runner_identity` names this run's runner (`promote-retained` refused with `retained_promotion.runner_mismatch` otherwise) | needed for promotion |

| Run | Plan identity | Result |
| --- | --- | --- |
| 14 | `af98a4aa…` | admitted, `passed`, 94 of 94; promotion evidence captured inside the window. Receipt identity `sha256:fdd7f432c986108171501225516577863a2a9de3a89b1f3d3638a2d6a24fb417`. Promotion refused: runner identity mismatch. |
| 15 | `59935d2e…` | passed the run but stopped again with `retained.promotion.capture-deadline`. Run 14 fit the window only narrowly; more reduction of per-check cost (or of the number of checks) is needed before promotion. Open. |
