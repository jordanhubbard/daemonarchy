# BOOT-001: stages of the minimal EFI loader (amd64 first)

- **Status:** active
- **Owning queue item:** [BOOT-001](active-work.md#boot-001-replace-stand-with-a-minimal-efi-loader-that-boots-nix-generations-amd64-and-arm64)
- **Scope / notes:** the stages of the BOOT-001 loader and what each has shown; stage 1a landed, 1b onward not started
- **Completion / archival evidence:** pending; stage 1d (a QEMU/OVMF boot of the product loader) is the completion gate
- **Owning document:** [boot-path-replacement.md](boot-path-replacement.md) (operator decision 2026-12-20: option B, a new minimal loader in C; `stand/` is not imported)
- **Verified 2026-12-24:** `boot/{entry,elf64,modulep}.{c,h}`, `boot/boot_test.c` and `//boot:boot_core_test` exist (`boot/BUILD.bazel`); `EFI/daemonarchy/default` and `daemonarchy-boot-entry/1` are on-disk names on the ESP and in the entry format, not repository paths. The installer that writes the entry is the C++ `pkgs/sysutils/daemonarchy-install`.
- **Evidence:** **run** = a command run on the date given; **read** = source read; **plan** = not built.

## What exists

| Stage | Content | State |
|---|---|---|
| 1a | `boot/`: entry parser (`entry.c`, the format the installer writes), kernel ELF64 description (`elf64.c`), preload metadata builder (`modulep.c`), freestanding C, host test `//boot:boot_core_test` | **run** 2026-12-23 on the host compiler |
| 1b | The EFI application: PE/COFF link with the hermetic clang for `x86_64-unknown-windows`, `efi_main`, console and file protocols, read `EFI/daemonarchy/default` and the entry from the ESP, read the kernel and modules into pages | plan |
| 1c | The kernel handoff on amd64: copy PT_LOAD segments, build `modulep` (kernel record, `ENVP`, `HOWTO`, `KERNEND`, `FW_HANDLE`, `EFI_MAP`, `EFI_ARCH`, modules), take the kernel environment from the entry, exit boot services with the memory map, build the page tables and jump (the `elf64_freebsd.c`/`amd64_tramp.S` behaviour, read from `stand/` of `daemonarchy-src`; `stand/` is not in this repository) | plan |
| 1d | QEMU/OVMF boot test under `bazel test`: ESP image with the loader and a generation entry, serial log, reaches `init` and mounts the ZFS root | plan |
| 2 | arm64 on AAVMF with ACPI and an FDT | plan |

Constants and the record layout are checked against `pkgs/kernel/core/sys/linker.h` (**read**). The `EFI_MAP`, `EFI_FB` and `EFI_ARCH` numbers are the amd64 values of `pkgs/kernel/core/amd64/include/metadata.h` (`sys/amd64/include/metadata.h` in the FreeBSD tree); stage 1c verifies them against the kernel the loader boots.

## Decisions for stage 1

- One ESP entry per generation, exactly the installer's `daemonarchy-boot-entry/1`; the loader refuses an unknown format and ignores unknown keys.
- Kernel and modules are read from the ESP (no ZFS reader); `zfs.ko` and `opensolaris.ko` are listed as `module` lines.
- The kernel environment is the entry's `env` lines; `vfs.root.mountfrom` is always set by the installer.
- Development trust mode: no signature check in stage 1 (verified boot is P4); an unsigned boot prints that on the console.
- Until stage 1d passes, the e2e harness boots with the host's own loader (`installer-e2e.py install --host-loader`), and its receipt is labelled as a host-loader boot, not a boot of the product.
