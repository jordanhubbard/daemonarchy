# Pinned package dependency graphs

Status: 1.6.x-era record. The scripts and tests named below were removed from `main` by the monorepo transition (commit 69aef5f1d2, "retire the 1.6-only trees from main") and exist only on the 1.6 release branches (for example `origin/release/1.6.2`). The text is unchanged and describes the 1.6.x pre-monorepo system; the unreleased 1.7 (in development on `main`) builds with Bazel, Nix packages (`dnix`) and the farm instead (see the [1.7 user guides](README.md#unreleased-17-user-guides)).

`scripts/package-dag.py` collects complete name/origin dependency closures from
reviewed, SHA-256-pinned `packagesite.yaml` JSON-lines catalogues. It records
separate graphs for installation selections, sharing transitive dependencies
once within each graph. Official and Daemonarchy repositories use the same
format. Root selections must explicitly include their GPU and optional packages.
This is the first PKG-001 implementation step; actual release catalogue captures,
native solver validation and transaction execution remain unfinished.

The [development checkpoint](../verification/package-dag-development.json) binds
23 passing controller and native FreeBSD fixture checks. An existing native
development catalogue produces identical controller/native graphs: 1,469 packages
and 5,099 dependency edges in its complete closure; the desktop and NVIDIA
selections contain 952 and 960 packages respectively. One dependency-version
difference remains explicit. This capture uses a synthetic transport URL solely
for collector smoke and does not authenticate a repository, admit final release
inputs or authorize installation. The first real-catalogue refusal and its
checksum-format correction are retained.

## Inputs and use

Capture catalogues through the existing trusted native repository workflow.
Retain its repository-signature verification evidence separately. Extract the
JSON-lines file from each exact retained repository archive without refreshing
the feed in place. A SHA-256 pin detects changed input bytes; it does not verify
a repository signature or authenticate its publisher.

Create a selection file beside the captured catalogues:

```json
{
  "schema": "daemonarchy/package-selection@1",
  "abi": "FreeBSD:16:amd64",
  "osversion": 1600028,
  "catalogues": [
    {
      "id": "Daemonarchy",
      "path": "daemonarchy-packagesite.yaml",
      "sha256": "<reviewed SHA-256 of those exact catalogue bytes>",
      "url": "https://example.invalid/versioned-daemonarchy-repository"
    },
    {
      "id": "FreeBSD",
      "path": "freebsd-packagesite.yaml",
      "sha256": "<reviewed SHA-256 of those exact catalogue bytes>",
      "url": "https://example.invalid/pinned-freebsd-repository"
    }
  ],
  "repositories": {"daemonarchy": "Daemonarchy"},
  "selections": {
    "desktop": ["daemonarchy"],
    "desktop-nvidia": ["daemonarchy", "nvidia-driver"]
  }
}
```

Replace the example roots, ABI, OSVERSION and repository URLs with the exact
release selection. Use `repositories` to bind every overlapping package name
explicitly; no repository priority or candidate version is guessed. There may
be only one record per package name in a given catalogue. Catalogue paths are
relative to the selection file, or absolute. Repository URLs must use HTTPS
without credentials. Retain source catalogue archives and their identity and
signature evidence with the native release inputs.

Pin the completed selection file itself, then collect to a fresh output:

```sh
python3.12 scripts/package-dag.py /absolute/selection.json \
  --sha256 <reviewed-selection-file-sha256> \
  --output /absolute/new-package-graph.json
python3.12 tests/package-dag.py -v
```

The collector performs no network requests or package operations. Existing
outputs refuse. Invalid input refuses before opening an output; a later output
I/O failure remains a failed attempt whose partial file must be preserved.
Catalogues are bounded to 256 MiB each, records to 2 MiB, combined packages to
100,000 and repositories to sixteen. Graph traversal is iterative and includes
deep transitive dependencies without a Python recursion-depth limit.

The native plan verifier accepts the display-only `(required by package, other)`
annotations emitted by pkg 2.9.4, including rows with an explicit repository.
It still requires the exact complete package/version/repository map, an empty
private database and cache, and matching imported catalogue identities and
dependency edges. Unknown trailing text and malformed annotations refuse. This
format support does not qualify signatures, installation or a release image.

## Retained evidence and boundaries

The `daemonarchy/package-dag@1` result binds selection/catalogue hashes,
repository provenance, archive paths and hashes, exact package versions,
origins, ABI, flavour annotations, canonical manifest hashes, native constraints,
download bytes and installed-byte estimates. Each selection records roots,
edges and deterministic dependency-first order. Shared dependencies count once;
totals are metadata estimates, not measurements of actual peak disk use.

`archive_checksum` distinguishes legacy SHA-256 hexadecimal values from pkg's
tagged native checksum strings. The complete native string is preserved without
relabeling it as SHA-256 or decoding its historical base32 representation. Native
pkg must validate its algorithm and the actual archive bytes before installation.
This field follows the upstream
[pkg checksum implementation](https://github.com/freebsd/pkg/blob/main/libpkg/pkg_checksum.c).

Missing dependencies, origin conflicts, cycles, ambiguous repository bindings,
duplicate JSON keys/records, unsafe archive paths, wrong ABI, newer OSVERSION
requirements, missing native OSVERSION annotations and changed pins refuse.
Architecture-independent packages may omit OSVERSION annotations. The native
kernel and external-module compatibility closure needs separate qualification.

Recorded dependency versions may differ from the selected catalogue versions.
These edges remain in `version_resolution_required` with both versions; a
newer version is not silently treated as compatible. Original native solver
constraints (including dependency formulas, shared-library requirements and
conflicts) remain visible. The collector does not implement pkg's solver, test
file/script side effects or grant transaction permission: every result retains
`native_solver_qualified: false` and `installation_authorized: false`.

The [native resolution checker](native-package-plan.md) now compares actual
pkg dry-run proposals and imported package/dependency identities with a pinned
graph in a fresh private database. Its development observations remain distinct
from signed repository, payload and installation acceptance.

Next qualify signed catalogue acquisition and native resolution for final inputs,
capture every real release selection, and qualify hash/installed-file evidence.
Then implement the shared transaction coordinator and progress events, with safe
parallel installation, failure/retry/recovery and measured native performance.
Graph independence alone does not authorize concurrent package commits.

The field mapping follows the upstream
[pkg manifest implementation](https://github.com/freebsd/pkg/blob/main/libpkg/pkg_manifest.c).
The collector preserves FreeBSD version strings without replacing
[pkg's native version comparison](https://github.com/freebsd/pkg/blob/main/docs/pkg-version.8)
with lexical or semantic-version ordering.
