# 5BSD evaluation for 1.7 (5BSD-001)

- **Status:** completed
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd), goal 5BSD-001
- **Completion / archival evidence:** the operator accepted the recommendation below as written on 2026-12-17 (recorded in the [queue item](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd)), with the kernel-scope caveat recorded under Decision. Nothing was built or run; the deferred items still need the tests listed under "What would change this" before any module ships.
- **Method:** desk review of the public [5BSD](https://github.com/5BSD) organization on 2026-12-16: repository
  lists, READMEs, layouts, licences and commit dates, read through the GitHub API. **Nothing was built, loaded
  or run, and the source code was not audited.** Every statement below about behaviour is the project's own claim.

**Status (2026-12-24):** unchanged; a desk review only. The Linux ABI and kernel-modification work it feeds is tracked in [the Linux ABI spec](linux-abi-spec.md).

## What 5BSD is

| Repository | What it is | Licence | Last push |
| --- | --- | --- | --- |
| `5BSD` | A publish-only mirror of the FreeBSD src tree. `main` is upstream FreeBSD (newest commits are 2026-05-14 upstream commits such as nfsd and cloud-release changes); extra branches hold a few fixes (`arm64/fasttrap`, locale and timezone fixes). | FreeBSD (the API reports `NOASSERTION`) | 2026-12-16 |
| `5BSD-ports` | The matching ports tree. | FreeBSD | 2026-12-16 |
| `FreeBSDKit` | The **SDK**: Swift 6.2 (also C and C++) interfaces to Capsicum, Casper, jails, process descriptors, rctl, cpuset, ACLs, DTrace, netmap, audit and OpenCrypto, using move-only types for descriptor ownership. | BSD-2-Clause | 2026-05-17 |
| `mac_abac` | MAC Framework module: label-based access control on extended attributes (UFS, ZFS), a rule language, a policy daemon and `mac_abac_ctl`. | BSD-2-Clause | 2026-03-18 |
| `Keyvault` | Kernel module that generates and holds keys in the kernel; userland gets opaque IDs and uses ioctls (AES-GCM, ChaCha20-Poly1305, Ed25519, X25519, HKDF, HMAC, SHA-2); capabilities can be narrowed before a descriptor is passed on. | BSD-2-Clause | 2026-03-15 |
| `SecurityCoalitions` | `vbsd_coalition`: a descriptor that groups processes, jails, files and sockets so closing it revokes them together. | BSD-2-Clause | 2026-03-29 |
| `CapabilityAccessControlList` | `cacl`: per-descriptor access lists keyed on process identity, so a passed or exec'd descriptor stops working. | BSD-2-Clause | 2026-03-29 |
| `OpenEndpointSecurity` | An implementation of Apple's Endpoint Security events for the 5BSD kernel. Monitoring-first; its own `PRODUCTION.md` lists fail-open AUTH defaults, best-effort paths (no `vn_fullpath()` under VFS locks) and droppable NOTIFY-only events. | BSD-2-Clause | 2026-05-31 |
| `ObservableBSD` | `bsdinstruments` (171 DTrace profiles with text, JSON and OpenTelemetry output), `hwtlm` (hardware telemetry), `bsdtrace` (in progress). Swift. | not declared | 2026-05-01 |
| `BSDGhidra` | A Ghidra fork. | Apache-2.0 | 2026-05-17 |

## Findings

1. **5BSD is FreeBSD plus out-of-tree modules, not a different kernel.** The source repository tracks FreeBSD,
   and the security work lives in separate repositories that build against a FreeBSD `SYSDIR` and use FreeBSD
   interfaces (MAC Framework, `vnode_if`, DTrace, Capsicum). All except `ObservableBSD` carry BSD-2-Clause.
2. **The 1.7 decision removes the reason to adopt 5BSD's source tree.** The 1.7 plan says 1.7 need not stay
   FreeBSD-compatible. A FreeBSD mirror with a few extra branches adds nothing Daemonarchy's own
   `daemonarchy-src` fork does not already give, and the 1.6 series keeps tracking FreeBSD.
3. **The modules only make sense while the 1.7 kernel keeps those FreeBSD kernel interfaces.** That is the open
   identity question in the 1.7 plan. If 1.7's kernel keeps MAC Framework, `vnode_if`, DTrace and Capsicum, the
   modules are candidates. If not, they are not portable without a rewrite.
4. **Maturity differs a lot.** `OpenEndpointSecurity` documents its own limits. `Keyvault`, `SecurityCoalitions`
   and `cacl` are small single-purpose modules with a few stars each; I found no release tags, no CI results and
   no architecture-specific testing statements (nothing on aarch64, which Daemonarchy ships for Pi 4 and Pi 5).
5. **The SDK is the most reusable part.** `FreeBSDKit` needs Swift 6.2 on FreeBSD 13 or later. That fits the
   1.7 goals (everything a Nix package, Bazel-built) only if Swift toolchains are packaged for the 1.7 target.
6. **Overlap with Daemonarchy's existing security design is small.** Daemonarchy's boot trust rests on the
   signed boot bundle and `mac_veriexec`; the release signing key stays operator-held. `Keyvault` does not
   replace that and must not hold release keys.

## Recommendation

| Item | Recommendation | Why |
| --- | --- | --- |
| `5BSD` source and ports trees | **Do not adopt.** | Mirrors of FreeBSD; the 1.7 base is chosen by the identity decision, not by this mirror. |
| `FreeBSDKit` (SDK) | **Evaluate as an optional Nix package** once the 1.7 kernel interface is decided and a Swift 6.2 toolchain can be packaged. | Useful for capability-aware tools; costs a Swift toolchain. |
| `mac_abac`, `cacl`, `vbsd_coalition` | **Defer** until the kernel decision; then build each as an optional, off-by-default Nix package and test on aarch64 and amd64 before any default. | Small and BSD-2-Clause, but they depend on FreeBSD kernel interfaces and have no published test evidence for our platforms. |
| `Keyvault` | **Defer; never for release or signing keys.** Consider for runtime secrets after review. | Operator-held signing keys stay outside the system (SIGN-001). |
| `OpenEndpointSecurity` | **Do not ship by default.** | Its own documentation says it fails open by default and reports best-effort paths. |
| `ObservableBSD` | **Candidate for the build and cache observability goals** (BUILD-002, CACHE-001), subject to a licence statement. | Output is OpenTelemetry; no licence is declared. |

## Decision (operator, 2026-12-17)

The operator accepted the recommendation above as written, with one caveat: "keep the FreeBSD kernel" does
not mean unmodified. Substantial kernel modifications are expected for security and for Linux-driver
interoperability (VideoCore and other driver-layer Linux compatibility), and 1.7 aims at full Linux ABI
compatibility, including running popular Linux container images and loading Linux kernel drivers. That raises
the weight of the "defer until the kernel decision" items: the kernel interfaces they depend on may change, so
each module still has to be rebuilt and tested against the modified kernel before it is considered.

## What would change this

- The 1.7 identity decision (kernel interfaces kept or replaced).
- A licence statement for `ObservableBSD`.
- A build and load test of each module on our aarch64 and amd64 kernels, and a read of the code. That has not
  been done and is needed before any module is shipped.
