# dnix: the Nix/DIST-001 package client (C++)

- **Status:** active
- **Owning queue item:** [INSTALL-001](active-work.md#install-001-the-daemonarchy-17-installer-install-nix-package-sets-onto-a-new-system)
- **Completion / archival evidence:** pending; stages A to E are implemented and tested (see "Order")
- **Operator decisions (2026-12-21):** everything gets a Nix back-end: `daemonarchy-pkg` (CLI and window) replaces its pkg(8) path with this client and the installer shares the code; no separate user-facing installer verb. Built-in software is C or C++ (Lua first-class for dynamic behaviour); Python must not be required at install time or run time on a default install; set-building tools were builder-side Python (`build/dist/dist.py`, `mkdist`, `mkset`); the build-time ones (`dist.py`, `mkindex.py`, `measure.py`, `mkdist.py`) are C++ since the operator decision of 2026-12-24 (`build/tools`: `disttool`, `nixtool`), which reuse the dnix library and produce the same bytes (see [python-removal](python-removal.md)); the client format is unchanged.
- **Files:** `pkgs/sysutils/daemonarchy-pkg/dnix/` (`hash`, `ed25519`, `json`, `dist`, `http`, `apps`, `repo`, `plan`, `pkgcmd`, `pkgmain`, `pkgui`, `generation`, `layout`, `main`, `main_pkg`, `main_helper`, `gui/window.cc`, the `*_test.cc` files, `testdata/`; listing verified 2026-12-24)
- **Verification (2026-12-24):** the C++ targets and tests named below exist. In the "Python reference" column, `dist.*` is `pkgs/sysutils/daemonarchy-install/daemonarchy_install/distlib.py`, `verify.py` and `ed25519.py` still exist there as builder and test-host tools; `pkglayout.py` and the Python installer engine and `daemonarchy_pkg` modules are removed (#912), so the "Python-made generation" fixtures come from `dnix/testdata/gen_fixture.py`. The "Not yet" section is superseded: the installer engine is C++ (`pkgs/sysutils/daemonarchy-install/cc/`) and `pkgs/x11-toolkits/gtk40` (not `gtk4`) exists. The 1.7 `pkg` shim is the `daemonarchy-pkg` binary run as `pkg` (`build/nix/world/comp_hand.bzl`); `overlay-1.7/usr/sbin/pkg` and `tools/worker` were removed in #1157. `nix/var/nix/profiles/system`, `usr/bin/...`, `etc/daemonarchy/repos.json` and `nix-support/*` are installed-system paths, not repository paths; `daemonarchy-apps/1` and `daemonarchy-repos/1` are format names.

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

## http(s) sources

A source is a directory or an `http://` / `https://` base URL (`dnix ... --from https://host/prefix`; `--cafile F` names the trust anchors, default the system's). `http.cc` is a small HTTP/1.1 GET client: `Connection: close`, `Content-Length` or chunked bodies, a size limit per object, a 30 s timeout, up to three redirects (never from https to http), no credentials in URLs. A missing object (404, 410) is `NotFound` and the next source is tried; anything else counts as a strike against that source, as before. Every object is still checked by digest and every manifest by signature, so TLS is transport only.

TLS is built in on FreeBSD against the in-tree OpenSSL (`//pkgs/security/openssl-src` headers, `libssl.so.35` and `libcrypto.so.35` linked by path, `-DDNIX_TLS`): TLS 1.2 or later, the peer certificate is always verified, and so is the host name (or IP address). The Linux development build has no TLS: it reads `http://` and refuses `https://` with a message. The client is not shared with `system/farmd-cpp`: that one serves as well as fetches, has unix-socket endpoints and no TLS, and sharing it would make this client depend on the farm daemon.

`http_test` serves the signed test set from a loopback server (and, when built with TLS, from a TLS server whose certificate the test makes at run time, so no key is stored): fetch, chunked bodies, redirects and their limit, 404, 500, a short body, an oversized object, a dead server skipped for the directory behind it, verify and unpack over http, and over https: a trusted certificate, an untrusted one, a name mismatch, a missing trust file.

## Applications: the optional components (PR C)

What the manifests list as `optional` (and the components nobody selects by default) is installed later, one set per entry, through the same verified fetch, unpack, layout and generations. A source offers them in `apps.json` at its root (`daemonarchy-apps/1`: `name`, `title`, `comment`, `category`, `kind` `optional` or `component`, `version`, `set`, `note`, sizes, `requires` by app name). Its digest is the SHA-256 of its canonical JSON without `signatures`; a signature is Nix-style Ed25519 over `daemonarchy-dist-apps/1 <digest>` (provisional, with SIGN-001). A catalog without a valid trusted signature is refused (`--allow-unsigned-dev` for development), one for another architecture is refused, and so is one whose `requires` name an app it does not list. The catalog only points at sets: each set is still fetched by digest and must carry a valid signature of its own, so a forged catalog can offer a signed set and nothing else.

`dnix apps list|search WORDS|info NAME|install NAME...|remove NAME...|upgrade [NAME...]` (library: `apps.h`). An app is the set of that name added to the current generation, so install, remove, upgrade and rollback are the generation operations of PR B: installing an app and its requirements, requirements first, makes one generation per set; removing returns to the generation that had exactly the remaining sets; rollback brings an app back at its earlier version. Each generation records the name and version of its sets (`nix-support/set-names`), which is how `installed` is known without a separate database. An app already installed is left alone; one installed at another version is refused with "upgrade it"; removing an app another installed app requires is refused; a set that claims a file the system owns, or installs below `boot/`, is refused as before and leaves everything as it was. Search scores the exact name, a prefix, a substring and then the comment and category, as the old catalogue did.

The builder side is `//build/tools:disttool apps NAME... --arch A --index FILE --out DIR --abi ABI --catalog apps.json`: one set per optional entry (named by the last component of its ref) and per user component of the named manifests, packed into the chunk store, plus the catalog. An entry the index does not know yet is reported and left out. Unsigned: the release step signs sets and catalog. `profiles/base.manifest.json` now lists Kerberos (`bazel://pkgs/security/krb5`) next to the MTA (`dma`, `mailwrapper`) and the desktop manifest's editors, utilities and viewers as optional; `share/mk` joins them when its package exists (the tree has only `version_gen.awk` of it).

`apps_test` (Linux aarch64; 61 checks): the catalog (signed, unsigned, wrong key, edited after signing, wrong architecture, missing requirement, duplicate, bad name or digest, a second source), search, install with requirements, already installed, refusals leaving the generation as it was, upgrade through a newer catalog, rollback, remove and its refusal, the same generation again after a reinstall. `build/tests/test_manifest.py` covers `mkdist apps`.

## The package manager: daemonarchy-pkg, the pkg shim and the helper (PR D)

`daemonarchy-pkg` (C++, `pkgcmd.cc`, `pkgmain.cc`) is the command line over the library: `search`, `list [--installed]`, `info`, `plan ACTION NAME...` (the dry run, with its identity), `install`, `remove`, `upgrade` (`-y` runs, `-n` only shows, a terminal is asked), `rollback [--to N]`, `generations`, `verify`, `gc`, `repos`, `gui` (the window, stage E). Everything has `--json`. Changing the system needs root (`doas daemonarchy-pkg ...`), or another `--root`.

**Repository configuration** is `/etc/daemonarchy/repos.json` (`daemonarchy-repos/1`: `sources`, `keys`, `allow_unsigned_dev`, `cafile`; public keys only, no private key is read or written anywhere). Without the file the keys default to the installer's own record, `trusted-public-keys` of `/etc/nix/nix.conf`, and there are no sources; `--from` and `--key` on the command line replace the sources and add keys. A source of `discover` (the installer's peer discovery) is reported and not read. The privileged side reads the file only when root owns it and others cannot write it or its directory.

**A plan** is what a run would do, computed without changing anything: items (install, upgrade or remove, requirements first), sizes from the catalog, the generation and catalog digest it was made for, and an identity (SHA-256 of that description). The window shows a plan and the user approves it by identity; `daemonarchy-pkg-helper ACTION --identity ID NAME...` (root) recomputes the plan from the current state and runs it only when the identity is the same, so what runs is what was shown; names must match `[A-Za-z0-9][A-Za-z0-9_.+,~-]*` (never an option). Output is the installer's event vocabulary: `@@phase install`, `@@plan` (`daemonarchy/install-plan@1`), the log lines, and always one last `@@result` (`daemonarchy/gui-result@1`). Exit status: 0 done, 1 failed, 3 refused (the plan changed, or nothing to do), 4 a signature is missing, 5 the sources could not be read; for 3, 4 and 5 nothing has changed. As root the helper accepts no `--root`, `--config` or `--arch`: root never loads what a user names. `daemonarchy-pkg-helper refresh` has nothing to do (the catalog is read from the sources on every run) and says so.

**The pkg(8) shim**: the same binary run as `pkg` answers `install`, `delete`/`remove`, `upgrade`, `search`, `update` (nothing to refresh), `version`, `info` (`-e NAME` by exit status, without a name the installed list, `NAME` one entry) and `query FORMAT NAME` with `%n`, `%v` and `%n-%v` for an installed app; `-r ROOT`, `-y`, `-n` and the options that mean nothing here (`-o X=Y`, `-q`, `-f`, ...) are accepted. Every other verb or format fails with a message naming daemonarchy-pkg, not silently: `repo`, `fetch`, `rquery`, `query -F` and the other formats are the builder and 1.6 installer's uses of pkg(8) that the Nix distribution replaces (see [pkg-shim-contract.md](pkg-shim-contract.md)).

**Install layout** (`build/nix/world/comp_hand.bzl`): `usr/bin/daemonarchy-pkg`, `usr/bin/pkg` (a link), `usr/bin/dnix_cli` with the link `usr/bin/dnix`, and `usr/libexec/daemonarchy-pkg-helper`. The three programs are `//:world` members, so `dnix_cli` is out of `build/world_exclusions.txt`. The Python `daemonarchy_pkg` modules, its launchers and its pkg(8)-based helper stay until the window is replaced (stage E), since the window uses them.

`pkg_test` (68 checks): the configuration (read, write, the installer's keys, refusals, `discover`, a privileged reader refusing a file root does not own), search, list, info, repos and generations, plans and their identity (the same plan gives the same identity; another does not), the command line asking first, `-n`, the helper's contract (a wrong identity runs nothing, malformed names and options are refused, events and result, the result last, run again gives nothing to do), the shim verbs and its refusals, remove with its requirement refusal, upgrade through a newer catalog, rollback, gc.

## The window (PR E)

`pkgui.{h,cc}`: `Browser` (views Browse, Installed, Updates, Queue, Repositories; search; detail; the queue and one plan per
action), `helper_argv`/`default_elevate`, `Progress` (the helper's `@@phase`, `@@plan`, `@@result` lines), `Child` (non-blocking
process reader), `theme_css`. `gui/window.cc` is the GTK 4 shell; `daemonarchy-pkg gui` runs `daemonarchy-pkg-gui`. Python
`daemonarchy_pkg`, its launchers and `tests/gui-package-*.py` are removed. Target `daemonarchy-pkg-gui` is incompatible (excluded from
//:world with a reason) until `pkgs/x11-toolkits/gtk40` was imported (it exists now; the exclusion was not re-checked); the desktop entry is installed with it. Not yet run on a display.

## Not yet (superseded, see the verification note above)

- The window, then the installer engine in C++ on this library. The Python installer stays until the C++ one passes the same QEMU end-to-end on both CPUs.

## Order

A: library and CLI (merged #800). B: generations, rollback, remove, upgrade, list, info, gc (merged #815). http(s) sources (#853). C (applications, optional components; merged #864). D: `daemonarchy-pkg` CLI, the `pkg` shim, `/etc` repository configuration, plans and the C++ root helper. E: the window (GTK4 in C++; check that GTK4 is a default desktop dependency), then the registration step once `sysutils/nix` is converted. F: the installer engine in C++.

## Modes and owners (`o` rows)

`dnix::lay_out` reads `o <owner> <group> <dest>` rows (format fixed by the package manifest, `docs/roadmap/nix-installer.md`) and, as root, applies them after the file is placed: `fchown` to `root:<group>` and then the real mode again, because chown clears setuid. The same code serves the installer engine and `dnix`/`daemonarchy-pkg`. Refused: an owner other than root, an `o` row for a file the same package does not install, a world-writable setuid or setgid file. The intended owner is recorded in `var/db/daemonarchy/nix-install/owners` (the `files` records are unchanged), so generation switches keep it for packages that stay, a package that arrives or comes back is laid out again with it, and `verify` compares owners when run as root. Run as another user, the owner is recorded but not applied. Tested in `dnix_test` (the owner checks run only as root; the test passes under `unshare -r`).
