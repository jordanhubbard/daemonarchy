/*
 * CDDL HEADER START
 *
 * The contents of this file are subject to the terms of the
 * Common Development and Distribution License, Version 1.0 only
 * (the "License").  You may not use this file except in compliance
 * with the License.
 *
 * You can obtain a copy of the license at usr/src/OPENSOLARIS.LICENSE
 * or http://www.opensolaris.org/os/licensing.
 * See the License for the specific language governing permissions
 * and limitations under the License.
 *
 * When distributing Covered Code, include this CDDL HEADER in each
 * file and include the License file at usr/src/OPENSOLARIS.LICENSE.
 * If applicable, add the following below this CDDL HEADER, with the
 * fields enclosed by brackets "[]" replaced with your own identifying
 * information: Portions Copyright [yyyy] [name of copyright owner]
 *
 * CDDL HEADER END
 */
/*
 * Copyright 2005 Sun Microsystems, Inc.  All rights reserved.
 * Use is subject to license terms.
 * Copyright 2014 Howard Su
 * Copyright 2015 George V. Neville-Neil
 * Copyright 2015 Ruslan Bukin <br@bsdpad.com>
 */

#pragma ident	"%Z%%M%	%I%	%E% SMI"

#include <stdlib.h>
#include <assert.h>
#include <errno.h>
#include <string.h>
#include <libgen.h>

#include <dt_impl.h>
#include <dt_pid.h>

#if !defined(sun)
#include <libproc_compat.h>
#endif

/*ARGSUSED*/
int
dt_pid_create_entry_probe(struct ps_prochandle *P, dtrace_hdl_t *dtp,
    fasttrap_probe_spec_t *ftp, const GElf_Sym *symp)
{

	ftp->ftps_type = DTFTP_ENTRY;
	ftp->ftps_pc = (uintptr_t)symp->st_value;
	ftp->ftps_size = (size_t)symp->st_size;
	ftp->ftps_noffs = 1;
	ftp->ftps_offs[0] = 0;

	if (ioctl(dtp->dt_ftfd, FASTTRAPIOC_MAKEPROBE, ftp) != 0) {
		dt_dprintf("fasttrap probe creation ioctl failed: %s\n",
		    strerror(errno));
		return (dt_set_errno(dtp, errno));
	}

	return (1);
}

/*
 * Return probes. Every A64 instruction is four bytes and aligned, so the
 * function's text is read as an array of instructions. A return site is
 *	ret			any register, not the authenticated forms
 *	b <label>		a tail call, label outside the function
 *	b.cond, cbz, cbnz, tbz, tbnz <label>
 *				a conditional tail call, label outside
 * The kernel (fasttrap_return_common()) fires the probe for a branch only if
 * the program counter after it is outside the function, so a branch that the
 * scan takes for a tail call but that stays inside is harmless. Indirect
 * branches (br) are not instrumented: they are mostly switch tables.
 *
 * Compilers keep jump tables and literal pools in .rodata, so the text of a
 * function is instructions only; a function that has data in its text can show
 * a word that looks like a ret, and the probe would then overwrite data.
 */
#define	DT_OP_RET_MASK		0xfffffc1fU
#define	DT_OP_RET_REG		0xd65f0000U
#define	DT_OP_B_MASK		0xfc000000U
#define	DT_OP_B			0x14000000U
#define	DT_OP_BCOND_MASK	0xff000000U
#define	DT_OP_BCOND		0x54000000U
#define	DT_OP_CBZ_MASK		0x7e000000U
#define	DT_OP_CBZ		0x34000000U
#define	DT_OP_TBZ_MASK		0x7e000000U
#define	DT_OP_TBZ		0x36000000U

static int64_t
dt_sext(uint32_t val, int bits)
{

	return ((int64_t)((uint64_t)val << (64 - bits)) >> (64 - bits));
}

/*ARGSUSED*/
int
dt_pid_create_return_probe(struct ps_prochandle *P, dtrace_hdl_t *dtp,
    fasttrap_probe_spec_t *ftp, const GElf_Sym *symp, uint64_t *stret)
{
	uint32_t *text;
	size_t i, ninstr;
	int64_t target;
	uint32_t insn;
	int isbranch;

	if ((symp->st_size & 3) != 0 || (symp->st_value & 3) != 0)
		return (0);

	if ((text = calloc(1, symp->st_size + sizeof (uint32_t))) == NULL) {
		dt_dprintf("mr sparkle: malloc() failed\n");
		return (DT_PROC_ERR);
	}

	if (Pread(P, text, symp->st_size, symp->st_value) != symp->st_size) {
		dt_dprintf("mr sparkle: Pread() failed\n");
		free(text);
		return (DT_PROC_ERR);
	}

	ftp->ftps_type = DTFTP_RETURN;
	ftp->ftps_pc = (uintptr_t)symp->st_value;
	ftp->ftps_size = (size_t)symp->st_size;
	ftp->ftps_noffs = 0;

	ninstr = symp->st_size / sizeof (uint32_t);
	for (i = 0; i < ninstr; i++) {
		insn = text[i];
		isbranch = 1;
		target = 0;

		if ((insn & DT_OP_RET_MASK) == DT_OP_RET_REG) {
			dt_dprintf("return at offset %zx\n", i * 4);
			ftp->ftps_offs[ftp->ftps_noffs++] = i * 4;
			continue;
		}

		if ((insn & DT_OP_B_MASK) == DT_OP_B)
			target = (int64_t)i + dt_sext(insn & 0x3ffffff, 26);
		else if ((insn & DT_OP_BCOND_MASK) == DT_OP_BCOND)
			target = (int64_t)i + dt_sext((insn >> 5) & 0x7ffff, 19);
		else if ((insn & DT_OP_CBZ_MASK) == DT_OP_CBZ)
			target = (int64_t)i + dt_sext((insn >> 5) & 0x7ffff, 19);
		else if ((insn & DT_OP_TBZ_MASK) == DT_OP_TBZ)
			target = (int64_t)i + dt_sext((insn >> 5) & 0x3fff, 14);
		else
			isbranch = 0;

		/* A branch whose destination is outside the function. */
		if (isbranch && (target < 0 || target >= (int64_t)ninstr)) {
			dt_dprintf("tail branch at offset %zx\n", i * 4);
			ftp->ftps_offs[ftp->ftps_noffs++] = i * 4;
		}
	}

	free(text);
	if (ftp->ftps_noffs > 0) {
		if (ioctl(dtp->dt_ftfd, FASTTRAPIOC_MAKEPROBE, ftp) != 0) {
			dt_dprintf("fasttrap probe creation ioctl failed: %s\n",
			    strerror(errno));
			return (dt_set_errno(dtp, errno));
		}
	}

	return (ftp->ftps_noffs);
}

/*ARGSUSED*/
int
dt_pid_create_offset_probe(struct ps_prochandle *P, dtrace_hdl_t *dtp,
    fasttrap_probe_spec_t *ftp, const GElf_Sym *symp, ulong_t off)
{

	if (!ALIGNED_POINTER(off, 4))
		return (DT_PROC_ALIGN);

	ftp->ftps_type = DTFTP_OFFSETS;
	ftp->ftps_pc = (uintptr_t)symp->st_value;
	ftp->ftps_size = (size_t)symp->st_size;
	ftp->ftps_noffs = 1;
	ftp->ftps_offs[0] = off;

	if (ioctl(dtp->dt_ftfd, FASTTRAPIOC_MAKEPROBE, ftp) != 0) {
		dt_dprintf("fasttrap probe creation ioctl failed: %s\n",
		    strerror(errno));
		return (dt_set_errno(dtp, errno));
	}

	return (1);
}

/*ARGSUSED*/
int
dt_pid_create_glob_offset_probes(struct ps_prochandle *P, dtrace_hdl_t *dtp,
    fasttrap_probe_spec_t *ftp, const GElf_Sym *symp, const char *pattern)
{
	ulong_t i;

	ftp->ftps_type = DTFTP_OFFSETS;
	ftp->ftps_pc = (uintptr_t)symp->st_value;
	ftp->ftps_size = (size_t)symp->st_size;
	ftp->ftps_noffs = 0;

	/*
	 * If we're matching against everything, just iterate through each
	 * instruction in the function, otherwise look for matching offset
	 * names by constructing the string and comparing it against the
	 * pattern.
	 */
	if (strcmp("*", pattern) == 0) {
		for (i = 0; i < symp->st_size; i += 4) {
			ftp->ftps_offs[ftp->ftps_noffs++] = i;
		}
	} else {
		char name[sizeof (i) * 2 + 1];

		for (i = 0; i < symp->st_size; i += 4) {
			(void) sprintf(name, "%lx", i);
			if (gmatch(name, pattern))
				ftp->ftps_offs[ftp->ftps_noffs++] = i;
		}
	}

	if (ioctl(dtp->dt_ftfd, FASTTRAPIOC_MAKEPROBE, ftp) != 0) {
		dt_dprintf("fasttrap probe creation ioctl failed: %s\n",
		    strerror(errno));
		return (dt_set_errno(dtp, errno));
	}

	return (ftp->ftps_noffs);
}
