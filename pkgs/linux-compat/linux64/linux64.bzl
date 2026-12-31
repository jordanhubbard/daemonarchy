"""Source lists and generated-file rules of the linux64 module (sys/modules/linux64/Makefile)."""

def md(m):
    return [
        "s:%s/linux/linux_dummy_machdep.c" % m,
        "s:%s/linux/linux_machdep.c" % m,
        "s:%s/linux/linux_syscalls.c" % m,
        "s:%s/linux/linux_sysent.c" % m,
        "s:%s/linux/linux_sysvec.c" % m,
        "s:%s/linux/linux_support.S" % m,
    ]

# linux_assym.h (genassym of linux_genassym.c) and the VDSO object, as the Makefile makes them. The headers limits.h, time.h and
# stdbool.h stand in for the userland ones the Makefile finds through -I${SRCTOP}/include.
def gen(m, kflags, vdsoflags, emul):
    kc = "cc -c -O2 -pipe -D_KERNEL -DKLD_MODULE -DKLD_TIED -nostdinc -DHAVE_KERNEL_OPTION_HEADERS -include $K/opt_global.h -I$W -I$S -I$S/contrib/ck/include -I$K " + kflags + " -ffreestanding -fwrapv -std=gnu17 -fcommon"
    vf = "-fPIC -pipe -O2 -Werror " + vdsoflags + " -nostdinc -fasynchronous-unwind-tables -fno-omit-frame-pointer -foptimize-sibling-calls -fno-stack-protector -I$W -I$S"
    return {
        "linux_assym.h": kc + " -o linux_genassym.o $S/%s/linux/linux_genassym.c\nsh $S/kern/genassym.sh linux_genassym.o > linux_assym.h" % m,
        "limits.h": "echo '#include <sys/limits.h>' > limits.h",
        "time.h": "printf '#include <sys/_types.h>\\n#include <sys/timespec.h>\\nstruct sigevent;\\n' > time.h",
        "stdbool.h": "printf '#define bool _Bool\\n#define true 1\\n#define false 0\\n#define __bool_true_false_are_defined 1\\n' > stdbool.h",
        "linux_vdso.so.o": ("cc -c -x assembler-with-cpp -DLOCORE %s $S/%s/linux/linux_locore.asm -o linux_locore.o\n" % (vf, m) +
                            "cc -c %s $S/%s/linux/linux_vdso_gtod.c -o linux_vdso_gtod.o\n" % (vf, m) +
                            "ld -m %s --shared --eh-frame-hdr -soname=linux-vdso.so.1 --no-undefined --hash-style=both -warn-common -nostdlib --strip-debug -s --build-id=sha1 -Bsymbolic -T $S/%s/linux/linux_vdso.lds.s -o linux_vdso.so.o linux_locore.o linux_vdso_gtod.o" % (emul, m)),
    }

