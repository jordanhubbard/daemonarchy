# boot/

Freestanding C pieces of the 1.7 EFI boot path (BOOT-001, stage 1a): the boot-entry parser (`entry.c`: one entry per Nix
system generation on the ESP), the kernel ELF description (`elf64.c`) and the preload metadata builder (`modulep.c`). They
need no firmware, so they are tested on the host. The EFI application that uses them is a later stage; design and stages:
[boot-path-replacement](../docs/roadmap/boot-path-replacement.md), [boot-001-stages](../docs/roadmap/boot-001-stages.md).

    bazel test //boot/...
