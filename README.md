# Daemonarchy

Daemonarchy is an operating system and desktop built from one source tree.
Release status: this is unreleased Daemonarchy 1.7; there is no published monorepo-system image yet. The published release is the one named in `release/current.json`, and these documents describe the finished system.

Daemonarchy 1.7 develops the kernel, base utilities, drivers, desktop and
third-party packages in one Bazel workspace on `main`. Bazel builds the
components and emits Nix packages; `farmd` and `farmctl` run builds locally or
across a farm; `dnix` and `daemonarchy-pkg` provide the signed distribution and
generation-based installation machinery.

**The monorepo is the source of truth.** Development happens in
[`jordanhubbard/daemonarchy`](https://github.com/jordanhubbard/daemonarchy) on
`main`. The former `daemonarchy-src`, `daemonarchy-ports`,
`daemonarchy-desktop` and `omarchy-freebsd` repositories keep the historical
source and the `release/1.6.x` maintenance lines. The upstream
`jordanhubbard/omarchy` mirror is outside the monorepo.

Published release identity is recorded in
[`release/current.json`](release/current.json). Build and runtime acceptance
for an image are described in [PROJECT.md](PROJECT.md).

## Start here

| Task | Guide |
| --- | --- |
| Clone, build, test or contribute | [HACKING.md](HACKING.md#developing-daemonarchy-17) |
| Learn the system: building, the farm, packages | [Daemonarchy Handbook](docs/handbook/README.md) |
| Understand the goals and acceptance boundaries | [PROJECT.md](PROJECT.md) |
| Find remaining work and release gates | [ROADMAP.md](ROADMAP.md) |
| Build the base, packages or release manifests on a farm | [Release builds](docs/release-builds.md) and [farm usage](docs/farm-usage.md) |
| Build one component directly | [Building with Bazel](docs/build-with-bazel.md) |
| Understand Nix packages, generations and the compatibility commands | [Package engine](docs/roadmap/dnix.md) and [`make` / `pkg` shims](docs/make-pkg-shims.md) |
| Install and use Daemonarchy | [Getting started](docs/getting-started.md) |
| Find user guides, designs and retained evidence | [Documentation index](docs/README.md) |

## The source tree

| Path | Contents |
| --- | --- |
| [`pkgs/`](pkgs/README.md) | Base utilities, libraries, kernel, drivers, desktop and third-party packages under `pkgs/<category>/<name>`; generated catalogue in `pkgs/INDEX` |
| [`build/`](build/README.md) | Bazel rules, toolchains, sysroot, platforms, provenance, Nix packaging and distribution tooling |
| [`system/`](system/README.md) | Native services and interfaces, including `farmd`, `farmctl`, installer UI and the visual SDK |
| [`profiles/`](docs/roadmap/distribution-manifests.md) | `base`, `desktop` and `everything` distribution manifests |
| [`boot/`](boot/README.md) | Boot-entry and EFI-loader development |
| [`tools/`](tools/README.md) | Package generation, source views and developer tools |
| [`fleet/`](fleet/README.md) | Farm configuration templates and worker setup |
| [`docs/`](docs/README.md) | Current guides, design work and versioned evidence |

## Build a component

```sh
git clone https://github.com/jordanhubbard/daemonarchy.git
cd daemonarchy
# Use the Bazel version pinned in .bazelversion (for example through Bazelisk).
bazel build //pkgs/archivers/lz4/...
```

That example builds one library. For native FreeBSD packages, choose a matching
worker and `--config=freebsd-amd64` or `--config=freebsd-aarch64`.
`farmctl build world`, `farmctl build ports` and `farmctl build release` select
distribution manifests, schedule their targets and retain reports. A local
`farmd` is a farm of one. See [the contributor guide](HACKING.md) for
prerequisites and tests.

## Derivation and compatibility

Daemonarchy derives its kernel and base system from FreeBSD. The kernel keeps
the FreeBSD facilities it uses and is modified for the system's security model
and Linux compatibility. The build, package and distribution model is Daemonarchy's
own. FreeBSD ABI, ports and `pkg(8)` compatibility are not promised; `make` and
`pkg` are command shims over the Daemonarchy tools. Optional `/usr/src` and
`/usr/ports` trees are views of the monorepo at `/opt/daemonarchy`, not
independent source forks.

Linux application, container and device-driver compatibility are goals with
their own acceptance gates; see [PROJECT.md](PROJECT.md).

The older published system uses FreeBSD snapshot sets, FreeBSD packages and
the former repository split. Its instructions apply to the `release/1.6.x`
branches. The [release plan](docs/roadmap/release-1.7.0.md) records the 1.7
scope.

## Release engineering

`VERSION` and `literate.project.json` identify the development version.
`release/current.json` records published artifact identity, separately from
the architecture of `main`. An image is published only after exact-artifact
build and runtime acceptance; see [the release plan](docs/roadmap/release-1.7.0.md)
and [manifest builds](docs/release-builds.md).

Maintenance of the 1.6.x system is on `release/1.6.x`; use that branch's own
documentation. Its multi-repository procedures do not apply to `main`.

## Project and licenses

Daemonarchy is independent of Omarchy and is not affiliated with it. The name
combines Omarchy's *-archy* with the BSD daemon. Component licenses and source
provenance are retained; see [LICENSE](LICENSE) and
[licenses/README.md](licenses/README.md). Release history is in
[CHANGELOG.md](CHANGELOG.md).
