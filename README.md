# Daemonarchy

Daemonarchy is an operating system and desktop built from a unified source tree.
The `main` branch develops **unreleased Daemonarchy 1.7**: a FreeBSD-derived
kernel, the Hyprland/Omarchy desktop, base utilities, drivers and third-party
packages in one Bazel workspace. Bazel builds the components and emits Nix
packages; `farmd` and `farmctl` run builds locally or across a farm; `dnix`
provides the signed distribution and generation-based installation machinery.

**The monorepo is the development source of truth.** New work belongs in
[`jordanhubbard/daemonarchy`](https://github.com/jordanhubbard/daemonarchy) on
`main`. The former `daemonarchy-src`, `daemonarchy-ports`,
`daemonarchy-desktop` and `omarchy-freebsd` repositories remain for historical
source and the separate `release/1.6.x` maintenance lines. The upstream
`jordanhubbard/omarchy` mirror is outside this consolidation.

There is no published monorepo-system image yet. Working build rules, tests and
farm runs establish their recorded scope; they do not establish a completed
installer, hardware support or release. For an existing installable release,
use the appropriate `release/1.6.x` branch and its release documentation.

## Start here

| Task | Guide |
| --- | --- |
| Clone, build, test or contribute to `main` | [HACKING.md](HACKING.md#developing-daemonarchy-17) |
| Understand the product goals and acceptance boundaries | [PROJECT.md](PROJECT.md) |
| Find current priorities and remaining release work | [ROADMAP.md](ROADMAP.md) |
| Build the base, packages or release manifests on a farm | [Release builds](docs/release-builds.md) and [farm usage](docs/farm-usage.md) |
| Build one component directly | [Building with Bazel](docs/build-with-bazel.md) |
| Understand Nix packages, generations and the compatibility commands | [Package engine](docs/roadmap/dnix.md) and [`make` / `pkg` shims](docs/make-pkg-shims.md) |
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

That example builds one library; it does not build an operating-system image.
For native FreeBSD packages choose a matching worker and
`--config=freebsd-amd64` or `--config=freebsd-aarch64`.
For a configured farm, `farmctl build world`, `farmctl build ports` and
`farmctl build release` select distribution manifests, schedule their targets
and retain reports. A local `farmd` can be a farm of one.
See [the contributor guide](HACKING.md) for prerequisites and tests.

## Relationship to FreeBSD

The unreleased monorepo system keeps the FreeBSD-derived kernel and selected
kernel facilities. It changes the build, package and distribution model;
FreeBSD ABI, ports and `pkg` compatibility are not release promises for this
line. `make` and `pkg` are compatibility command shims over the new tools,
and optional `/usr/src` and `/usr/ports` trees are views of the monorepo at
`/opt/daemonarchy`, not independent source forks.
Linux application, container and device-driver compatibility are development
goals with separate acceptance gates, not blanket support claims.

The older published system uses FreeBSD snapshot sets, FreeBSD packages and
the former repository split. Its installation instructions, hardware results
and upgrade limits apply to that release, not automatically to `main`.
The [release plan](docs/roadmap/release-1.7.0.md) records the development scope.

## Release engineering

`VERSION` and `literate.project.json` identify the development version.
The branch is pre-release: build and runtime acceptance are still required
before an image can be published. `release/current.json` records published
artifact identity separately; it does not select the architecture of `main`.
See [the release plan](docs/roadmap/release-1.7.0.md) and
[manifest builds](docs/release-builds.md).

Maintenance of the older system stays on `release/1.6.x`; use that branch's
own documentation. Do not apply its multi-repository procedures to `main`.

## Project and licenses

Daemonarchy is independent of Omarchy and is not affiliated with it. The name
combines Omarchy's *-archy* with the BSD daemon. Component licenses and source
provenance are retained; see [LICENSE](LICENSE) and
[licenses/README.md](licenses/README.md). Release history remains in
[CHANGELOG.md](CHANGELOG.md).

## Release Engineers

- `jordanhubbard`
