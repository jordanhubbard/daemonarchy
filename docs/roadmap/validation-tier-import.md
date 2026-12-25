# Validation tier import: conventions for the test-only components (MONO-001)

- **Status:** active
- **Scope / notes:** the 500 `validation`-tier members of `build/closure/closure.py` that are not landed: `tests/sys` (270), `tools/tools` (93), `tools/regression` (83), `tools/test` (39) and a few small directories. Two agents share it, so both follow this page
- **Owning queue item:** [MONO-001](active-work.md#mono-001-merge-src-and-ports-into-a-unified-modular-monorepo-in-daemonarchy)
- **Completion / archival evidence:** pending; `closure.py` reads `validation ... slice-not-landed=0`

> **Tooling retired (2026-12-24, [python-removal](python-removal.md)):** `monoimport.py`, `closure.py` and the slice commands below were deleted (the validation tiers B1 to B5 landed and the import is finished); they remain in git history, last at `611080faad`. The procedure below is how the tiers were imported.

## Batches

Status as of 2026-12-24 (verified from `build/fetch/slices/` and `build/fetch/provenance/daemonarchy-src/`): slices exist for B1 and B2 (`tests-sys-b1.json`, `tests-sys-b2.json`), B3 (`val-b3-tools-tools.json`), B4 (`val-b4-tools-regression.json`) and B5 (`val-b5-validation-rest.json`); the imported files are under `tests/freebsd/` and `tests/freebsd-tools/` (`tools/` of the source tree maps to `tests/freebsd-tools/`). The directory names in the table are paths in the `daemonarchy-src` tree (`tests/sys` becomes `tests/freebsd/sys`). Run `build/closure/closure.py` for the current validation-tier count; the batch member counts below are those of 2026-12-21.

| Batch | Directories | Members | Agent |
|---|---|---|---|
| B1 | `tests/sys` kern, pmc, netinet, cddl (plus `tests/sys/BUILD.bazel`) | 139 | ports agent |
| B2 | the rest of `tests/sys` | 131 | ports agent |
| B3 | `tools/tools` | 93 | second agent |
| B4 | `tools/regression` | 83 | second agent |
| B5 | `tools/test` and the small directories (`tests/include`, `tests/oclo`, `share/examples`, `tools/diag`, `tools/bus_space`) | 54 | second agent |

One pull request per batch, to `main` only.

## Where the sources come from

The pinned `daemonarchy-src` commit (13cef3b, the one the provenance TSVs record) already has hand-written `BUILD.bazel` files for these directories (`atf_tests(...)` from `//build:atf_test.bzl`, read by hand from each Makefile). The import is mechanical, not authored:

1. Make a checkout of that commit with only the batch's directories (`git clone --filter=blob:none --no-checkout`, `git sparse-checkout set tests/sys`, `git checkout 13cef3b`). Never touch `/home/jkh/Src/daemonarchy-src`.
2. Add `build/fetch/slices/<batch>.json` (`select` lists the directories, `drop_calls` `nix_package` and `fs_image`, `prune_excluded_labels` true). Example: `tests-sys-b1.json`.
3. `build/fetch/monoimport.py import --repo daemonarchy-src --source CHECKOUT --commit 13cef3b59364324b34bcc7911f1516cf907898df --slice SLICE --dest MONOROOT`. It writes the files where the path map says (`tests/sys` to `tests/freebsd/sys`, `tools/` to `tests/freebsd-tools/`), rewrites labels, and writes `build/fetch/provenance/daemonarchy-src/<batch>.tsv`. That provenance row makes `closure.py` read the member as imported.
4. Check every `//pkgs/...` label and `-Ipkgs/...` flag the import wrote against the tree. The path map puts some `lib/` packages where the taxonomy later moved them (`lib/libnetbsd` mapped to `pkgs/core/libnetbsd`, the package is `pkgs/libc/libnetbsd`). Fix that with `replace_text` in the slice (not by hand editing), so a re-import gives the same files.
5. Do not otherwise edit imported files. If a source needs a change, say why in the pull request and keep the change as small as the failure needs.

## BUILD layout and naming

- One `BUILD.bazel` per source directory, at the mapped path (`tests/freebsd/sys/aio/BUILD.bazel`). Target names are the installed test names (`aio_test`), with `:install`, `:Kyuafile` and `<name>_run` as `atf_tests` defines them. Do not rename.
- `testsdir` is the installed path under `/usr/tests/...`; the macro generates the Kyuafile.
- Header and data dependencies use `//tests:test_headers` and labels the importer rewrote. The importer reports `label-dangling-not-yet-imported` for labels into packages that are not imported (they are `//build` labels such as helper bzl files, check what it reports); say the count in the pull request.

## Tags

- `atf_tests(all_manual = True)` is the convention for every directory whose tests need root, jails, devices, a kernel module (`required_kmods`), a network, ZFS, or an architecture other than the builder's. Those targets carry the `manual` tag: `bazel build` of a named pattern builds them, `bazel test //...` does not run them.
- Tests that run unprivileged and need nothing from the host are not `manual` and may run in the gate.
- `metadata` carries the Kyuafile words (`required_kmods=`, `timeout=`, `is_exclusive=`). Keep them as imported: the 1.7 test runner (kyua in a VM or jail) reads them.

## What the amd64 gate runs

A fresh output root on an amd64 builder the coordinator names (currently macdaemon, `--jobs` up to 8, own directory and output root, cleaned up afterwards; not msibsd while Chromium holds it, not amd64-freebsd at load 28) and `bazel build --config=freebsd --keep_going` of the batch's directories (`//tests/freebsd/sys/kern/...` and so on). The gate is a successful build of every target, plus GitGuardian SUCCESS or NEUTRAL, per the operator rule (x86-first). It does not run the tests that need root or a kernel module: a builder cannot run them and running them would change the host. Run the non-`manual` tests with `bazel test` and quote the result. Never run what mounts, loads modules or writes to devices.

Ask the farmd agent for an idle slot before each batch, and keep jobs short-lived.

aarch64 pending: add one line per batch to `docs/roadmap/aarch64-followups.md`.

## Failures

- A target that does not compile against the imported headers is not fixed by guesswork. Name the cause; either fix the include in the slice (`replace_text`) or record the one test in `build/world_exclusions.txt` style (one line, cause named), and say which in the pull request.
- A test whose component is not yet in the monorepo stays `manual`; do not import that component to make a test build.
- Large data (the `tests/sys/cddl` trees, `tests/freebsd-tools` locale maps) is imported as it is.
