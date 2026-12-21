# dnix: the Nix/DIST-001 package client (C++)

- **Status:** active (A and B implemented; see "Order")
- **Owning queue item:** [INSTALL-001](active-work.md#install-001--the-daemonarchy-17-installer-install-nix-package-sets-onto-a-new-system)
- **Operator decisions (2026-12-21):** everything gets a Nix back-end: `daemonarchy-pkg` (CLI and window) replaces its pkg(8) path with this client and the installer shares the code; no separate user-facing installer verb. Built-in software is C or C++ (Lua first-class for dynamic behaviour); Python must not be required at install time or run time on a default install; set-building tools (`build/dist/dist.py`, `mkdist`, `mkset`) are builder-side and stay Python for now, with the client format kept stable.
- **Files:** `pkgs/sysutils/daemonarchy-pkg/dnix/` (`hash`, `ed25519`, `json`, `dist`, `layout`, `main`, `dnix_test.cc`, `testdata/`)

## What exists

A C++20 library `//pkgs/sysutils/daemonarchy-pkg/dnix:dnix` and a CLI `dnix_cli`. No dependency except the vendored zstd decoder (`pkgs/kernel/core/contrib/zstd`, compiled without assembly or threads). It does exactly what the Python client path does, with the same format and the same refusals:

| Part | Python reference | C++ |
|---|---|---|
| SHA-256, SHA-512, Nix base32, base64 | `hashlib`, `dist.nix32` | `hash.cc` |
| Ed25519 verify (public keys only) | `daemonarchy_install/ed25519.py` | `ed25519.cc`, 256-bit limbs, RFC 8032 algorithm |
| Canonical JSON (integers only, sorted keys, UTF-8) | `dist.canonical` | `json.cc` |
| Sources, manifests by digest, chunks (zstd, SHA-256), several sources in order with strikes | `dist.Sources` | `dist.cc` (directory sources) |
| NAR restore (sorted entries, safe names, modes 0444/0555, directories 0555 last), narHash/narSize check, atomic rename | `dist.restore_nar`, `dist.unpack` | `dist.cc` |
| Signature policy: set signed over `daemonarchy-dist-set/1 <digest>`, every path over the Nix fingerprint, trusted keys by name, `unsigned-dev` | `verify.py` | `dist.cc` |
| Layout from `nix-support/install-manifest` (f/h/s/d), records, `verify` | `pkglayout.py` | `layout.cc` |

CLI: `dnix verify|unpack SET --from DIR... --key NAME:B64... [--store DIR] [--allow-unsigned-dev]`, `dnix check --root DIR`, and the generation verbs below. Keys are public; nothing reads or holds a private key.

## Generations (PR B)

The installer's model, unchanged on disk (`generation.h` has the details): `nix/var/nix/profiles/system` -> `system-N-link` -> `/nix/store/<hash>-daemonarchy-system-<profile>`, a read-only store directory with `nix-support/set-digest` (the first set: the installer's boot entry names it), `profile`, `paths` (one `/nix/store/<base>` per line), and, added here, `sets` (one line per set: its digest and the packages it brought). A generation the Python installer made has no `sets` file and is read as one set; a generation of one set gets the same name as the installer's (checked against `h_generation`), so the C++ installer engine and the Python one read each other's records. `var/db/daemonarchy/nix-install/{closure,files}` follow the current generation (`# set` lines now repeat per set; older readers skip them).

| Verb | What it does |
|---|---|
| `install SET --root R --from SRC --key K [--profile P]` | verified unpack, new generation = current + SET (the packages already in the store are skipped), lay out the new packages, records, current |
| `remove SET --root R` | new generation without SET; files only it brought are removed; a package another set also brought stays |
| `upgrade OLD NEW --root R --from SRC --key K` | one new generation with NEW instead of OLD; a destination both claim goes to NEW |
| `rollback [--to N] --root R` | make an earlier generation current: files leave and arrive as the difference of the two generations says |
| `list`, `info [--gen N]` | generations and their sets, the packages of one generation |
| `gc [--keep N]` | drop all but the newest N generations (and the current one), then every store path no kept generation needs; refuses when the root has no generation |

The same sets and profile always give the same generation number (removing a set returns to the generation that had exactly the remaining sets). A failed activation removes the files it placed and the generation it made and leaves the current one alone. The first set of a system cannot be removed or upgraded through this client (the boot entry names it); a package that installs below `boot/` is refused unless `--allow-boot`, because boot entries stay the installer's. Rollback needs the packages in the store: after `gc` they come back by unpacking the set again.

## Tests and receipts (2026-12-21)

`//pkgs/sysutils/daemonarchy-pkg/dnix:dnix_test`: 68 checks and `:generation_test`: 61 checks (install, application set on top, upgrade, rollback in both directions, remove back to the same generation, the refusals above leaving everything as it was, gc, a Python-made generation; the five sets in `testdata` are made by `gen_fixture.py`). `dnix_test`: hash vectors, RFC 8032 vectors and refusals (another message, another key, flipped bit, `s >= q`, a non-point), canonical JSON against the Python output and its refusals (floats, duplicate keys, lone surrogates, depth), and the whole client against a set made and signed by the Python reference packer (`testdata/gen_fixture.py` regenerates it with the throwaway test key): verify, unpack, unpack again (all skipped), layout (setuid mode, hard link, symlink, directory mode, store modes), `verify` of the records, two packages claiming one file, a destination through a symlink, an untrusted key, a damaged chunk (nothing half-written, the next source still delivers), a missing chunk, a tampered path manifest. Cross-check on a 78 MB tree (231 chunks): the C++ client rebuilt it identically to the source in 1.9 s.

Linux aarch64 (Bazel 9.3.3 on sparky), FreeBSD amd64 (`--config=freebsd`, msibsd) and FreeBSD aarch64 (the arm VM, under its shared lock): all pass. The FreeBSD build needs `cxx_link` (the C++ runtime by path) and no `-Werror` (the hermetic libc++ headers trip it); the BUILD file selects `cxx_link` on FreeBSD only.

## Not yet

- **http(s) sources** (the Python client has them through `scripts/peer-fetch.py`): a source other than a directory is refused with a message. Needs a TLS decision.
- Search and the catalog, the repository configuration under `/etc` (catalog, source URLs, trusted public keys; no private keys), optional components, the `pkg` shim, the C++ root helper, the window, then the installer engine in C++ on this library. The Python installer stays until the C++ one passes the same QEMU end-to-end on both CPUs.

## Order

A: library and CLI (merged #800). B: generations, rollback, remove, upgrade, list, info, gc. C: optional components (Kerberos, MTA, `share/mk`, optional desktop entries) from the manifests' `optional` and component lists. D: `daemonarchy-pkg` CLI and the `pkg` shim on dnix, the C++ root helper. E: the window (GTK4 in C++; check that GTK4 is a default desktop dependency), then the registration step once `sysutils/nix` is converted. F: the installer engine in C++.
