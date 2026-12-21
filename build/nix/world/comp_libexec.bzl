"""Install layouts of the libexec/ components, drafted by nix/gen-components.py from their Makefiles and settled by hand."""
COMPONENTS = [
    # review: includes ${RTLD_ELF_DIR}/${RTLD_ARCH}/Makefile.inc
    # review: PROG ['ld-elf.so.1'] has no member
    {
        "dir": "libexec/rtld-elf",
        "man": [
            "//pkgs/libc/rtld-elf:rtld.1",
        ],
        "mlinks": [
            "rtld.1 ld-elf.so.1.1",
            "rtld.1 ld.so.1",
        ],
        "symlinks": [
            "usr/libexec/ld-elf.so.1:../../libexec/ld-elf.so.1",
        ],
    },
]
