# Boot path replacement: scoping `stand/` for 1.7 (amd64 and aarch64 UEFI)

- **Status:** active
- **Scope / notes:** scoping document for BOOT-001; stage 1a of the loader (parsers, host-tested) exists, see [boot-001-stages.md](boot-001-stages.md); no loader has booted yet
- **Owning queue item:** [BOOT-001](active-work.md#boot-001-replace-stand-with-a-minimal-efi-loader-that-boots-nix-generations-amd64-and-arm64)
- **Completion / archival evidence:** pending. Evidence is marked **read** (source or doc read), **run** (a command run) or **assumed** (knowledge, not checked here).
- **Method (2026-12-20):** read the roadmap documents named below and the 1.6 boot material in `daemonarchy` (`secureboot/`, `docs/boottrace.md`, `docs/secure-boot.md`); read and measured `stand/`, `lib/libsecureboot` and the kernel's preload parsing in a prepared, read-only `/usr/src` copy of daemonarchy-src on a FreeBSD amd64 worker (line counts by `wc -l` over `*.c *.h *.S *.s *.lua *.4th *.fth`). The 2.9 GB repository was not cloned. That worker has no QEMU and no third-party loader was tried. Third-party facts are from knowledge (a web fetch attempt returned only redirects), so they are **assumed**.

Path note (verified 2026-12-24): paths in this document that start with `common/`, `efi/`, `libsa/`, `i386/`, `lib/libsecureboot`, `stand/` or `daemonarchy-src/stand` are in the `stand/` tree of the pre-monorepo `daemonarchy-src`, which is not imported (decision 2). `sys/amd64/amd64/machdep.c` and `sys/arm64/arm64/machdep.c` are `pkgs/kernel/core/amd64/amd64/machdep.c` and `pkgs/kernel/core/arm64/arm64/machdep.c` in the monorepo (the `sys/` prefix is dropped). `stand/BUILD.bazel` and `efi/loader/loader.bzl` (the "existing Bazel rules for `stand/`") are `daemonarchy-src` files and are not in this repository; the EFI variable tools' `efi/libefi` pieces are `pkgs/boot/efi/{include,libefi}` and `lib/libsecureboot` is `pkgs/boot/libsecureboot` (imported for the 1.6-compatible userland tools). The loader that exists today is the minimal C loader in `boot/` (stage 1a). `EFI/BOOT` is an ESP path, not a repository path. The plan's `//boot` root exists as `boot/`; `//profiles/rescue` does not exist (`profiles/` holds `base.manifest.json` and `desktop.manifest.json`).

## Operator context (2026-12-20)

1.7 is a new, 100% Nix system. `stand/` and `rescue/` are legacy: replace them by tools that follow their intent, not their implementation. `stand/` is not imported into the monorepo. ZFS boot environments are supported today and that intent stays. Netboot recovery is hypothetical. The kernel is FreeBSD-derived and heavily modified (Linux ABI, Linux driver loader). Targets are amd64 and aarch64 UEFI. Keys stay off build hosts (SIGN-001): builders assemble unsigned bundles and signing happens at the release step. Distribution is Nix store closures as content-addressed chunks ([distribution format](distribution-format.md)).

**Conflict to resolve:** [the unification plan](monorepo-unification-plan.md) (Phase 2) says to snapshot-import `daemonarchy-src/stand` into `//boot/`. The operator direction says `stand/` is not imported. This document follows the operator; the plan must be corrected (decision 2). Also, `daemonarchy-src` main already carries a hand-written native Bazel build of `stand/` (`stand/BUILD.bazel`, `stand.bzl`, `libsa.bzl`, `ficl.bzl`, `liblua.bzl`, `efi/loader/loader.bzl`; **read**, not built here), so option A is largely already done in the old repository.

## 1. Requirements

R = required, W = wanted, D = dropped. "Verified" means read in source or docs; "assumed" is flagged.

| # | Requirement | Class | Basis |
|---|---|---|---|
| 1 | Run as a UEFI application on amd64 (`BOOTX64.EFI`) and arm64 (`BOOTAA64.EFI`) | R | operator; the 1.6 hwtrace image already uses both names (read) |
| 2 | Load the kernel ELF and preload modules, build the preload metadata chain (`modulep`) | R | `common/metadata.c`, `bootinfo.c`; kernel `native_parse_preload_data` reads `MODINFOMD_HOWTO/ENVP/KERNEND/SSYM/ESYM/FW_HANDLE` (read) |
| 3 | Pass the EFI memory map and exit boot services; pass `MODINFOMD_EFI_MAP`, the EFI system table (`FW_HANDLE`) and the framebuffer (`MODINFOMD_EFI_FB`) | R | `bootinfo.c` 185-340; kernel `getmemsize`, `efifb` (read) |
| 4 | Hand over hardware description: ACPI (kernel finds RSDP through the EFI system table) on amd64; on arm64 ACPI or an FDT (`MODINFOMD_DTBP`, copied from the EFI config table) | R | `bootinfo.c` 467-490; arm64 `machdep.c` 617-690 (read) |
| 5 | Kernel environment (`envp`) from an entry: tunables, `vfs.root.mountfrom`, serial and console settings, `debug.*` | R | `common/boot.c` 314-390; `native_parse_preload_data` (read) |
| 6 | Boot entries, one per Nix system generation, with a default, a one-shot next-boot choice and a previous-generation fallback | R | operator (Nix profiles); generation links in `nix-installer.md` (read) |
| 7 | Keep ZFS boot environments: the entry selects the root dataset (`vfs.root.mountfrom=zfs:pool/ROOT/be`) | R | operator; 1.6 `loader-rootpool.patch` selects the pool's active BE (read) |
| 8 | Boot the kernel and its modules from the ESP, so the loader needs no ZFS reader | W | design choice of option B; needs `zfs.ko` and `opensolaris.ko` preloaded or built in (on a built 1.6 system `zfs.ko` is 7.9 MB, kernel 31.5 MB; run) |
| 9 | Load the Linux driver loader modules and any boot-critical Linux drivers through the same preload list | R | [linux-driver-loader-spec](linux-driver-loader-spec.md) (read); which drivers must be preloaded is **unknown** |
| 10 | Secure Boot: be signable as a PE, and verify kernel, modules and the runtime manifest before handoff (`veriexec` manifest digest passed to `mac_veriexec`) | R | 1.6 `secure-boot.md`, `secureboot/README.md` (read) |
| 11 | Unsigned bundles assembled on builders, signed only at the release step; a marked development trust mode for unsigned boots; no key, signer or signed input in any build or test | R | SIGN-001, `remote-signing-design.md` (read) |
| 12 | Serial console and text console, and a framebuffer console for the early path | R | `bi_getboothowto` serial handling (read) |
| 13 | Hardware bring-up loop for LLM-assisted work: a queue of experiment entries, reset-surviving state, trace recorded in NVRAM, raw-block writes that survive firmware FAT-driver caching, stop-on-success | R | operator; `docs/boottrace.md` (read); existing `efi/loader/boottrace*.c` is about 3,100 lines (run: wc) |
| 14 | Selection must work with no function keys (MacBook): arrow keys, Enter, number or letter keys, a timeout and a one-shot default; never Alt+Fn | R | operator note (not tested here) |
| 15 | Network debug console in early boot | W | 1.6 `netconsole*.c` about 1,450 lines (run: wc); early-kernel network debugging is listed open in `secureboot/README.md` |
| 16 | Interactive prompt, `set`, `boot -v`, one-off kernel arguments | W | needed for bring-up; a small line editor over the same key=value names |
| 17 | Recovery: boot an older generation, or a recovery entry from the ESP | R | intent of `rescue/` and BE rollback |
| 18 | Netboot recovery (TFTP, HTTP) | D until the operator needs it | operator: hypothetical. `efihttp.c`/`efinet.c` show it is possible later |
| 19 | BIOS/legacy boot (`i386/`, `boot0`, `gptboot`, `cdboot`), 32-bit, powerpc, riscv, arm32, `uboot`, `userboot`, `kboot`, `kshim`, `libofw` | D | operator: amd64 and aarch64 UEFI only |
| 20 | The Forth (FICL) and Lua interpreters | D | the intent (menu, config) is met by data files |
| 21 | UFS, ext2, cd9660, NFS, TFTP and GELI readers in the loader | D | entries and kernel live on the ESP; GELI is **open** (decision 5) |
| 22 | Pi-class arm64 boards: the loader runs under the board's firmware (UEFI via U-Boot or EDK2) | W | linux-driver-loader-spec targets Pi 4/5 (read); how that firmware supplies an FDT is **assumed** |
| 23 | The installer medium boots with the same loader and the same entry format | R | same product |

## 2. Inventory: what `stand/` provides and what the kernel needs

Line counts (run, whole tree, all architectures): `libsa` 30,135; `efi` 27,465; `i386` 18,596; `ficl` 17,471; `common` 17,050; `kboot` 6,450; `forth` 5,644; `lua` 4,578; `uboot` 3,710; `userboot` 2,892; `kshim` 2,507; `libofw` 2,198; `powerpc` 2,077; `fdt` 2,006; `liblua` 1,619; `usb` 1,415; `arm64` 182. Total about 145,000.

What the kernel requires of a loader (read in `sys/amd64/amd64/machdep.c` and `sys/arm64/arm64/machdep.c`):

1. The kernel ELF in memory and an entry call. amd64 enters through a trampoline that builds page tables and passes `modulep` and `kernend` (`elf64_freebsd.c` 248 lines, plus `amd64_tramp.S`, `start.S`, `exc.S`); arm64 jumps to `e_entry` with `modulep` after a D-cache clean and I-cache invalidate (`exec.c` 105 lines, `start.S` 189).
2. The preload metadata chain at `modulep`: for each file its name, type, address, size and args, and for the kernel `HOWTO`, `ENVP`, `KERNEND`, `SSYM/ESYM`, `FW_HANDLE`, `EFI_ARCH`, `EFI_MAP`, `EFI_FB`, `DTBP` (arm64) and `MODULEP`.
3. A kernel environment block (`envp`). Root device, console and tunables come from here.
4. Boot services exited with the EFI memory map recorded; runtime services remain (the 1.6 kernel writes the boottrace NVRAM variable through them).
5. Modules that root mount needs and that are not compiled in. With ZFS root the kernel needs `opensolaris.ko` and `zfs.ko` before the mount (**assumed** from the 1.6 `zfs_load` convention; not re-verified in this tree).

Protocol core (run: `wc -l`, EFI on amd64 and arm64 only):

| Part | Files | Lines |
|---|---|---|
| ELF loader and relocation | `common/load_elf.c`, `load_elf_obj.c`, `reloc_elf.c` | 1,336 + 575 + 224 |
| Module list and metadata | `common/module.c`, `metadata.c` | 1,810 + 227 |
| EFI handoff: boot info, memory map, framebuffer, copy staging | `efi/loader/bootinfo.c`, `framebuffer.c`, `copy.c`, `efi_main.c` | 545 + 1,021 + 540 + 198 |
| Architecture entry | amd64 `elf64_freebsd.c` and `.S`; arm64 `exec.c`, `start.S` | about 560; about 294 |
| EFI support library (console, devpath, partitions, serial, time, env) | `efi/libefi` without net, http, zfs, tpm | about 6,500 of 9,249 |
| **Total, rough** | | **about 10,000 to 12,000** |

Not the protocol:

| Part | Lines |
|---|---|
| ZFS reader (`libsa/zfs` 8,352) and GELI (1,179) | about 9,500 |
| Other filesystems and net (`ufs.c` 976, `dosfs.c` 1,036, `cd9660.c` 729, `nfs.c` 850, `tftp.c` 968 and the rest of `libsa`) | the rest of 30,135 |
| Interpreters: FICL 17,471, Forth scripts 5,644, Lua glue (`lua` 4,578, `liblua` 1,619; the contrib Lua itself not counted) | about 29,300 |
| `common/gfx_fb.c` (3,340), `commands.c`, `interp*.c`, `console.c`, `bcache.c` | about 6,000 |
| BIOS, `i386/`, `userboot`, `kboot`, `uboot`, `powerpc`, `libofw`, `kshim` | about 38,000 |
| Daemonarchy 1.6 additions in `efi/loader`: `boottrace*.c` about 3,100, `netconsole*.c` about 1,450 | about 4,550 |
| `libsecureboot` (`lib/libsecureboot` 6,081 plus `openpgp` 1,486; the contrib BearSSL it links is not counted) | about 7,600 |

What `stand/` does for the intent: finds the pool and the active boot environment (`zfs_be_active`, `bootenvs`, `zfs_bootonce`, `core.lua` `bootenvList`), draws a menu (`menu.lua`, `drawer.lua`), reads `/boot/loader.conf` and `/boot/defaults`, loads the kernel and `*_load="YES"` modules, sets `vfs.root.mountfrom` (`core.lua` line 605, `boot.c` 314-390), verifies files (`libsecureboot`, `veriexec`), and in 1.6 adds the hardware trace loop and a network console. 1.6 also patches it: `loader-rootpool.patch` (pick the pool's active BE), `module-policy.patch` (kernel option), `local.lua` (verified-profile hook), `efi-optional-verification.patch`, `cd9660-verification.patch` (all **read**).

Sizes on a built 1.6 system (run): `loader.efi` 1.2 MB, `kernel` 31.5 MB, `zfs.ko` 7.9 MB, `/boot/kernel` 90 MB.

## 3. Options

### A. Vendor a native Bazel build of the current EFI loader as `//boot`

The `daemonarchy-src` Bazel rules for `stand/` already exist (**read**). The cost is importing about 100,000 relevant lines (EFI, libsa, common, lua, ficl, libsecureboot, plus contrib Lua, FICL and BearSSL) and keeping them.

- Effort: low (mostly done). Risk: low for booting; high for the direction (legacy code stays).
- Secure Boot: the existing `libsecureboot` path, proven in 1.6 only to the limits in `secure-boot.md`. Signing stays a release step. The loader has a large pre-verification attack surface (ZFS, UFS, Lua, FICL parse data before anything is verified).
- ZFS BE: full, unchanged (the loader reads ZFS).
- Bring-up: the 1.6 hwtrace and netconsole code works and is tested; changes are in C, FICL or Lua.
- Bazel and Nix: fine; a PE `loader.efi` per architecture in a Nix package. It reads `/boot/loader.conf` in the pool, so a generation switch must rewrite files inside the pool, which a Nix-immutable store output cannot be.
- Update path: the loader reads the BE in the pool, so generations and the loader must agree on a FreeBSD-shaped `/boot` layout.
- Cons: contradicts the operator direction; keeps BIOS, i386, Forth and Lua in the tree unless pruned (a sizeable refactor); several times more code than the protocol needs.

### B. A new minimal EFI loader that follows the intent

Reads boot entries from the ESP, one per Nix profile generation (as systemd-boot or NixOS entries do): kernel path, module paths, kernel environment, root dataset, optional DTB and extra arguments. It implements only the FreeBSD kernel boot protocol (section 2, items 1 to 5). No ZFS reader: the generation tool places the kernel and modules on the ESP as content-addressed files, and `zfs.ko` is preloaded or built in.

- Language and toolchain: **freestanding C with the hermetic clang** (`//build/toolchain`), PE/COFF output through `lld` for `x86_64` and `aarch64` UEFI targets. The strata plan refuses external ecosystems (`cargo`) in `kernel`, `core` and `bootstrap`; `//boot` is stratum 1. Rust with `uefi-rs` would give memory safety for the parsers but needs crates, or an audited in-tree `no_std` subset (the plan allows that only under `//pkgs/kernel/linuxdrv` and `//drivers/linux`; extending it to `//boot` needs a plan change, decision 4). Recommended: C first, with the entry and preload parsers small and fuzzed.
- Size estimate (**assumed**, from reading the parts in section 2): about 4,000 to 7,000 lines for the protocol (ELF loading about 1,500, metadata about 500, EFI handoff about 1,200, entries and menu about 800, arch entry about 500, console and serial about 600), plus the bring-up loop (the logic of about 3,100 lines of `boottrace*`, rewritten against the entry format) and an optional network console. `stand/` is a reference to read for each piece, not to import.
- Secure Boot: one signed PE loader (signed at the release step). The loader checks kernel, modules and runtime manifest against SHA-256 digests in a signed boot manifest, which needs one small audited signature verifier (decision 6), far less than `libsecureboot`. The T2 MacBook firmware may refuse custom db keys (`secure-boot.md`, read); no option changes that.
- ZFS BE: the entry names `vfs.root.mountfrom=zfs:pool/ROOT/<be>`; BE creation, activation and rollback become the generation tool's job (`bectl`-like, writing an entry and choosing the default). **Gaps:** the old loader reads the pool's `bootenv` and `bootonce` properties; in B the one-shot and fallback state lives in an ESP file or EFI variable. A BE booted without its ESP entry is not possible. ESP growth (31.5 MB kernel plus 7.9 MB `zfs.ko` per generation) needs a sized ESP and garbage collection (decision 5).
- Bring-up: the experiment queue becomes entries with a `once` flag; the trace and NVRAM use the same kernel-side `boottrace`. A smaller loader is easier for an LLM-assisted loop to change.
- Bazel and Nix: `cc_binary` with a PE link rule per architecture; an unsigned `boot_bundle` Nix package (loader, entry schema, digest manifest); a QEMU boot test with OVMF and AAVMF under `bazel test`. The entry writer is a small host tool in the generation switcher.
- Update path: install the new loader under a versioned path in `EFI/BOOT`, keep the previous one as a fallback entry.
- Effort: medium (a few engineer-months with hardware time). Risk: medium. The 1.6 firmware quirks (FAT cache, framebuffer, memory map) must be handled again in new code, though 1.6 documents them.

### C. A third-party bootloader (all **assumed**, none run here)

| Loader | amd64 | arm64 | FreeBSD kernel with this metadata | License | Secure Boot |
|---|---|---|---|---|---|
| systemd-boot | yes | yes | no; chainloads an EFI program (`loader.efi`) from an entry | LGPL-2.1+ | via shim or own keys |
| GRUB | yes | yes | its `bsd` loader targets legacy 32-bit BSD boot; EFI amd64 and arm64 FreeBSD kernel boot not supported (believed); chainload works | GPLv3 | via shim |
| Limine | yes | yes | Linux, multiboot, its own protocol and EFI chainload; no FreeBSD protocol (believed) | BSD-2-Clause | own signing |
| rEFInd | yes | limited | menu only, chainloads | GPLv3 (parts BSD) | via shim |
| U-Boot (EFI) | no | yes | provides UEFI services and runs `loader.efi`; does not replace the FreeBSD loader | GPL-2.0+ | FIT signatures, separate |

Conclusion (assumed): none supplies the `modulep` metadata, EFI map and environment this kernel needs, so each is a menu in front of option A, or needs a new protocol implementation in someone else's tree and licence, which is more work than B. U-Boot is useful as firmware on Pi-class boards, not as the loader. GPL components in the boot path may conflict with the BSD-licensed distribution aim (decision 7); Limine is the compatible one.

### D. Boot the kernel straight from firmware (EFI stub in the kernel)

The kernel becomes a PE/COFF with an EFI entry, builds its own `modulep` and environment, exits boot services itself and reads entries and modules from the ESP through firmware file services.

- Effort: high (a new PE link for the kernel, early C before the kernel has any facility, modules without a loader). Linux does this; FreeBSD does not (assumed).
- Secure Boot: the simplest chain (one signed PE per generation), but a 31 MB signed object per generation at the release step.
- ZFS BE: works only if ZFS is compiled in (decision 5).
- Bring-up: hardest; a hang in the stub is before any console; no prompt or experiment menu (a firmware boot manager or an entry-writing tool replaces them).
- Bazel and Nix: changes `kernel_image` to produce a PE.
- Update path: EFI `Boot####` variables or a UKI-style single file.
- Verdict: a possible end state after B, reusing B's code. Not now.

### Summary

| | Effort | Risk | Secure Boot | ZFS BE | Bring-up | Bazel and Nix | Update | Follows intent |
|---|---|---|---|---|---|---|---|---|
| A | low | low | `libsecureboot`, large surface | full | existing tools | good, legacy tree | files in pool `/boot` | no |
| B | medium | medium | one PE plus digest manifest | by name, entries on ESP | simplest to change | native C, entries as Nix output | entry per generation | yes |
| C | low to wire | high (no protocol) | extra stage | n/a | n/a | external builds | extra | no |
| D | high | high | simplest chain | ZFS built in | hardest | kernel link change | UKI-like | partly |

## 4. Recommendation and phased plan

**Recommend B**, with A kept only as a time-boxed fallback in the old repository. Reasons: it follows the operator's direction and keeps `stand/` out of the monorepo; the protocol the kernel needs is about a tenth of `stand/`; an ESP entry per Nix generation fits the generation model; a minimal loader is the smallest signed surface and the easiest to change in LLM-assisted bring-up; its costs (rediscovering firmware quirks, BE semantics moving into the generation tool) are bounded and testable in QEMU.

Phases and exit gates:

1. **P0, decisions and spec.** Gate: operator answers decisions 1 to 4; entry format and kernel handoff checklist (section 2) written as a test list.
2. **P1, QEMU amd64.** A loader boots the current kernel from an ESP entry on OVMF, serial console, ZFS root by `vfs.root.mountfrom`, under `bazel test`. Gate: reaches init and mounts a ZFS BE; unsigned development mode marked.
3. **P2, QEMU arm64.** The same on AAVMF with ACPI and with an FDT. Gate: reaches init under both.
4. **P3, entries and BEs.** The generation switch writes entries, default, one-shot and rollback. Gate: switch, reboot, roll back, and failed-boot fallback in QEMU, both architectures.
5. **P4, verified boot.** Manifest verification, unsigned bundle output, release-step signing with a test key held off the build host. Gate: a tampered kernel is refused under enforced Secure Boot variables in QEMU; no key on any build host.
6. **P5, lab hardware.** MSI Raider (amd64), MacBookPro16,1 (no function keys), Pi 4/5 (arm64), using the bring-up queue. Gate: each boots to init with the new loader and the old loader still bootable.
7. **P6, bring-up loop and network console** (wanted), and retirement of the 1.6 loader on 1.7 media.

Spike evidence: sizes in section 2 (run) and the existing Bazel rules for `stand/` (read). No QEMU test of a third-party loader was run; it is not needed to decide, since none supplies the protocol (assumed).

## 5. Decisions for the operator

1. Create goal BOOT-001 under MONO-001 (this document uses the name).
2. Confirm `stand/` is not imported and correct the unification plan Phase 2 text.
3. Choose option B (recommended), with A only as an emergency fallback in the old repository.
4. Loader language: C with hermetic clang (recommended) or Rust (needs a plan change for `//boot`).
5. Kernel and modules on the ESP: ESP size per generation and garbage collection; ZFS compiled in or preloaded; is GELI (encrypted root) required in 1.7?
6. Signature scheme for the boot manifest, which small verifier is audited, and whether firmware Secure Boot enforcement on the T2 MacBook is a release requirement (it may be impossible).
7. Licence policy: is any GPL component allowed in the boot path?
8. Is netboot recovery a firm non-goal for 1.7?
9. Which Linux drivers must be preloaded at boot (framebuffer, Pi display)?

## 6. Risks and unknowns

- Firmware quirks found in 1.6 (a FAT driver that acknowledged writes it did not persist; the MSI early reset) apply to any new loader; arm64 board quirks are unknown (**assumed**).
- Pi-class firmware may provide only an FDT or non-conformant UEFI; not read or tested.
- The preload contract was read for amd64 and arm64 `machdep.c`; the modified 1.7 kernel may change it, so each kernel change needs the handoff test.
- BE semantics (`bootonce`, `bectl activate`) move outside the loader; `bectl` users would see differences.
- Without a ZFS reader the loader cannot recover a system whose ESP entries are lost; a recovery entry on the install medium covers that.
- Signature scheme and key custody are undecided (`remote-signing-design.md` leaves remote Authenticode signing open).
- The 1.6 hwtrace logic and its test records exist only against the old loader; the port must keep the raw-block write and NVRAM behaviour.
- Line counts include comments and blanks; the protocol-core range is an estimate.
