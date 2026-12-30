/*
 * CDDL HEADER START
 *
 * The contents of this file are subject to the terms of the
 * Common Development and Distribution License (the "License").
 * You may not use this file except in compliance with the License.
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
 * Copyright 2007 Sun Microsystems, Inc.  All rights reserved.
 * Use is subject to license terms.
 */


#include <sys/fasttrap_isa.h>
#include <sys/fasttrap_impl.h>
#include <sys/dtrace.h>
#include <sys/dtrace_impl.h>
#include <sys/cmn_err.h>
#include <sys/types.h>
#include <sys/dtrace_bsd.h>
#include <sys/proc.h>
#include <sys/rmlock.h>
#include <sys/sysent.h>
#include <sys/systm.h>
#include <cddl/dev/dtrace/dtrace_cddl.h>
#include <machine/frame.h>
#include <machine/pcb.h>
#include <machine/armreg.h>
#include <sys/sysmacros.h>
#include <sys/ptrace.h>

/*
 * Lossless User-Land Tracing on aarch64
 * -------------------------------------
 *
 * Every A64 instruction is four bytes, so a tracepoint replaces exactly one
 * instruction with BRK #FASTTRAP_IMM. The BRK is delivered to
 * fasttrap_pid_probe() by do_el0_sync() through dtrace_pid_probe_ptr. The
 * trapframe's ELR is the address of the BRK itself.
 *
 * Instructions whose result depends on the address they execute at (B, BL,
 * B.cond, CBZ, CBNZ, TBZ, TBNZ, ADR, ADRP, LDR literal, BR, BLR, RET) are
 * emulated here. Their targets are computed once, in
 * fasttrap_tracepoint_init(), where the address is known. NOP is "emulated"
 * for speed; USDT sites are NOPs once dtrace -G has rewritten them.
 *
 * Every other instruction runs out of line, in the per-thread scratch chunk
 * that fasttrap_scraddr() maps into the process:
 *
 *	scrpc:	<original instruction>
 *		BRK #FASTTRAP_RET_IMM
 *
 * The thread resumes at scrpc and falls into the second BRK, which
 * fasttrap_return_probe() receives through dtrace_return_probe_ptr. It puts
 * the thread back at the instruction after the one that was traced and fires
 * any return probes.
 *
 * Instructions that cannot be run from another address, or that would not be
 * safe to run once out of line, are refused when the tracepoint is created:
 * load/store exclusive (a trap in the middle of an exclusive sequence clears
 * the monitor), BRK, HLT, DCPS, authenticated branches (RETAA, BRAA, ...),
 * and (literal) loads into SIMD&FP registers.
 */

static uint64_t
fasttrap_getreg(struct trapframe *tf, u_int reg)
{

	if (reg < 30)
		return (tf->tf_x[reg]);
	if (reg == 30)
		return (tf->tf_lr);
	return (0);		/* XZR */
}

static void
fasttrap_setreg(struct trapframe *tf, u_int reg, uint64_t val)
{

	if (reg < 30)
		tf->tf_x[reg] = val;
	else if (reg == 30)
		tf->tf_lr = val;
	/* Writes to XZR are discarded. */
}

static uint64_t
fasttrap_anarg(struct trapframe *tf, int function_entry __unused, int argno)
{
	uint64_t value = 0;
	uintptr_t *stack;

	/*
	 * The first eight integer arguments are passed in x0 to x7. There is
	 * no return address on the stack on aarch64, so function entry and
	 * mid-function sites agree about where the stack arguments are.
	 */
	if (argno < 8)
		return (tf->tf_x[argno]);

	stack = (uintptr_t *)tf->tf_sp;
	DTRACE_CPUFLAG_SET(CPU_DTRACE_NOFAULT);
	value = dtrace_fuword64(&stack[argno - 8]);
	DTRACE_CPUFLAG_CLEAR(CPU_DTRACE_NOFAULT | CPU_DTRACE_BADADDR);

	return (value);
}

static int64_t
fasttrap_sext(uint64_t val, u_int bits)
{

	return ((int64_t)(val << (64 - bits)) >> (64 - bits));
}

int
fasttrap_tracepoint_init(proc_t *p, fasttrap_tracepoint_t *tp, uintptr_t pc,
    fasttrap_probe_type_t type __unused)
{
	fasttrap_instr_t instr;

	/*
	 * Only 64-bit processes are supported.
	 */
	if (SV_PROC_FLAG(p, SV_ILP32))
		return (-1);

	if ((pc & (sizeof (fasttrap_instr_t) - 1)) != 0)
		return (-1);

	/*
	 * Read the instruction at the given address out of the process's
	 * address space. We don't have to worry about a debugger changing it
	 * before we overwrite it with our trap instruction since P_PR_LOCK is
	 * set.
	 */
	if (uread(p, &instr, sizeof (instr), pc) != 0)
		return (-1);

	tp->ftt_instr = instr;
	tp->ftt_size = sizeof (instr);
	tp->ftt_type = FASTTRAP_T_COMMON;
	tp->ftt_code = 0;
	tp->ftt_reg = 0;
	tp->ftt_sf = 0;
	tp->ftt_opc = 0;
	tp->ftt_dest = 0;

	/*
	 * An instruction we have already replaced, or one that is itself a
	 * breakpoint, cannot be traced.
	 */
	if ((instr & 0xffe0001f) == 0xd4200000 ||	/* BRK */
	    (instr & 0xffe0001f) == 0xd4400000 ||	/* HLT */
	    (instr & 0xffe0001f) == 0xd4a00000 ||	/* DCPS1 */
	    (instr & 0xffe0001f) == 0xd4a00001 ||	/* DCPS2 */
	    (instr & 0xffe0001f) == 0xd4a00002)		/* DCPS3 */
		return (-1);

	/*
	 * Load/store exclusive, including the pair, ordered and CAS-free
	 * encodings with o2 == 0.
	 */
	if ((instr & 0x3f000000) == 0x08000000 && (instr & 0x00800000) == 0)
		return (-1);

	if (instr == 0xd503201f) {				/* NOP */
		tp->ftt_type = FASTTRAP_T_NOP;
	} else if ((instr & 0xfc000000) == 0x14000000) {	/* B */
		tp->ftt_type = FASTTRAP_T_B;
		tp->ftt_dest = pc + (fasttrap_sext(instr & 0x03ffffff, 26) << 2);
	} else if ((instr & 0xfc000000) == 0x94000000) {	/* BL */
		tp->ftt_type = FASTTRAP_T_BL;
		tp->ftt_dest = pc + (fasttrap_sext(instr & 0x03ffffff, 26) << 2);
	} else if ((instr & 0xff000000) == 0x54000000) {	/* B.cond */
		tp->ftt_type = FASTTRAP_T_BCOND;
		tp->ftt_code = instr & 0xf;
		tp->ftt_dest = pc +
		    (fasttrap_sext((instr >> 5) & 0x7ffff, 19) << 2);
	} else if ((instr & 0x7e000000) == 0x34000000) {	/* CBZ, CBNZ */
		tp->ftt_type = (instr & (1U << 24)) != 0 ?
		    FASTTRAP_T_CBNZ : FASTTRAP_T_CBZ;
		tp->ftt_sf = (instr >> 31) & 1;
		tp->ftt_reg = instr & 0x1f;
		tp->ftt_dest = pc +
		    (fasttrap_sext((instr >> 5) & 0x7ffff, 19) << 2);
	} else if ((instr & 0x7e000000) == 0x36000000) {	/* TBZ, TBNZ */
		tp->ftt_type = (instr & (1U << 24)) != 0 ?
		    FASTTRAP_T_TBNZ : FASTTRAP_T_TBZ;
		tp->ftt_code = (((instr >> 31) & 1) << 5) |
		    ((instr >> 19) & 0x1f);
		tp->ftt_reg = instr & 0x1f;
		tp->ftt_dest = pc +
		    (fasttrap_sext((instr >> 5) & 0x3fff, 14) << 2);
	} else if ((instr & 0x9f000000) == 0x10000000) {	/* ADR */
		int64_t imm;

		imm = fasttrap_sext((((instr >> 5) & 0x7ffff) << 2) |
		    ((instr >> 29) & 0x3), 21);
		tp->ftt_type = FASTTRAP_T_ADR;
		tp->ftt_reg = instr & 0x1f;
		tp->ftt_dest = pc + imm;
	} else if ((instr & 0x9f000000) == 0x90000000) {	/* ADRP */
		int64_t imm;

		imm = fasttrap_sext((((instr >> 5) & 0x7ffff) << 2) |
		    ((instr >> 29) & 0x3), 21);
		tp->ftt_type = FASTTRAP_T_ADR;
		tp->ftt_reg = instr & 0x1f;
		tp->ftt_dest = (pc & ~(uintptr_t)0xfff) + (imm << 12);
	} else if ((instr & 0x3b000000) == 0x18000000) {	/* LDR literal */
		/*
		 * opc 00 is LDR Wt, 01 is LDR Xt, 10 is LDRSW and 11 is PRFM.
		 * Loads into SIMD&FP registers (V == 1) are not supported.
		 */
		if ((instr & (1U << 26)) != 0)
			return (-1);
		tp->ftt_opc = (instr >> 30) & 0x3;
		if (tp->ftt_opc == 3) {
			tp->ftt_type = FASTTRAP_T_NOP;
		} else {
			tp->ftt_type = FASTTRAP_T_LDRLIT;
			tp->ftt_reg = instr & 0x1f;
			tp->ftt_dest = pc +
			    (fasttrap_sext((instr >> 5) & 0x7ffff, 19) << 2);
		}
	} else if ((instr & 0xfffffc1f) == 0xd61f0000) {	/* BR */
		tp->ftt_type = FASTTRAP_T_BR;
		tp->ftt_reg = (instr >> 5) & 0x1f;
	} else if ((instr & 0xfffffc1f) == 0xd63f0000) {	/* BLR */
		tp->ftt_type = FASTTRAP_T_BLR;
		tp->ftt_reg = (instr >> 5) & 0x1f;
	} else if ((instr & 0xfffffc1f) == 0xd65f0000) {	/* RET */
		tp->ftt_type = FASTTRAP_T_RET;
		tp->ftt_reg = (instr >> 5) & 0x1f;
	} else if ((instr & 0xfe000000) == 0xd6000000) {
		/*
		 * The other branch-to-register encodings: authenticated forms,
		 * ERET and DRPS. Their effect depends on state we do not
		 * emulate.
		 */
		return (-1);
	}

	return (0);
}

int
fasttrap_tracepoint_install(proc_t *p, fasttrap_tracepoint_t *tp)
{
	fasttrap_instr_t instr = FASTTRAP_INSTR;

	if (uwrite(p, &instr, sizeof (instr), tp->ftt_pc) != 0)
		return (-1);

	return (0);
}

int
fasttrap_tracepoint_remove(proc_t *p, fasttrap_tracepoint_t *tp)
{
	fasttrap_instr_t instr;

	/*
	 * Distinguish between read or write failures and a changed
	 * instruction.
	 */
	if (uread(p, &instr, sizeof (instr), tp->ftt_pc) != 0)
		return (0);
	if (instr != FASTTRAP_INSTR)
		return (0);
	if (uwrite(p, &tp->ftt_instr, sizeof (tp->ftt_instr), tp->ftt_pc) != 0)
		return (-1);

	return (0);
}

static void
fasttrap_return_common(struct trapframe *tf, uintptr_t pc, pid_t pid,
    uintptr_t new_pc)
{
	fasttrap_tracepoint_t *tp;
	fasttrap_bucket_t *bucket;
	fasttrap_id_t *id;
	struct rm_priotracker tracker;

	rm_rlock(&fasttrap_tp_lock, &tracker);
	bucket = &fasttrap_tpoints.fth_table[FASTTRAP_TPOINTS_INDEX(pid, pc)];

	for (tp = bucket->ftb_data; tp != NULL; tp = tp->ftt_next) {
		if (pid == tp->ftt_pid && pc == tp->ftt_pc &&
		    tp->ftt_proc->ftpc_acount != 0)
			break;
	}

	/*
	 * Don't sweat it if we can't find the tracepoint again; unlike
	 * when we're in fasttrap_pid_probe(), finding the tracepoint here
	 * is not essential to the correct execution of the process.
	 */
	if (tp == NULL) {
		rm_runlock(&fasttrap_tp_lock, &tracker);
		return;
	}

	for (id = tp->ftt_retids; id != NULL; id = id->fti_next) {
		/*
		 * If there's a branch that could act as a return site, we
		 * need to trace it, and check here if the program counter is
		 * external to the function.
		 */
		if (tp->ftt_type != FASTTRAP_T_RET &&
		    new_pc - id->fti_probe->ftp_faddr <
		    id->fti_probe->ftp_fsize)
			continue;

		dtrace_probe(id->fti_probe->ftp_id,
		    pc - id->fti_probe->ftp_faddr,
		    tf->tf_x[0], tf->tf_x[1], 0, 0);
	}

	rm_runlock(&fasttrap_tp_lock, &tracker);
}

static void
fasttrap_sigsegv(proc_t *p, kthread_t *t, uintptr_t addr)
{
	ksiginfo_t ksi;

	ksiginfo_init(&ksi);
	ksi.ksi_signo = SIGSEGV;
	ksi.ksi_code = SEGV_MAPERR;
	ksi.ksi_addr = (caddr_t)addr;
	PROC_LOCK(p);
	(void)tdksignal(t, SIGSEGV, &ksi);
	PROC_UNLOCK(p);
}

static void
fasttrap_usdt_args(fasttrap_probe_t *probe, struct trapframe *tf, int argc,
    uintptr_t *argv)
{
	int i, x, cap = MIN(argc, probe->ftp_nargs);
	uintptr_t *stack = (uintptr_t *)tf->tf_sp;
	dtrace_icookie_t cookie;

	for (i = 0; i < cap; i++) {
		x = probe->ftp_argmap[i];

		if (x < 8) {
			argv[i] = tf->tf_x[x];
		} else {
			/*
			 * This runs under fasttrap_tp_lock, which is not
			 * sleepable, so a stack page that is not resident must
			 * not be faulted in: fetch it as a probe does, with
			 * faults turned into a zero.
			 */
			cookie = dtrace_interrupt_disable();
			DTRACE_CPUFLAG_SET(CPU_DTRACE_NOFAULT);
			argv[i] = dtrace_fuword64(&stack[x - 8]);
			DTRACE_CPUFLAG_CLEAR(CPU_DTRACE_NOFAULT |
			    CPU_DTRACE_BADADDR);
			dtrace_interrupt_enable(cookie);
		}
	}

	for (; i < argc; i++)
		argv[i] = 0;
}

static bool
fasttrap_cond_holds(uint64_t spsr, u_int cond)
{
	bool n, z, c, v, res;

	n = (spsr & PSR_N) != 0;
	z = (spsr & PSR_Z) != 0;
	c = (spsr & PSR_C) != 0;
	v = (spsr & PSR_V) != 0;

	switch (cond >> 1) {
	case 0:		/* EQ, NE */
		res = z;
		break;
	case 1:		/* CS, CC */
		res = c;
		break;
	case 2:		/* MI, PL */
		res = n;
		break;
	case 3:		/* VS, VC */
		res = v;
		break;
	case 4:		/* HI, LS */
		res = c && !z;
		break;
	case 5:		/* GE, LT */
		res = n == v;
		break;
	case 6:		/* GT, LE */
		res = n == v && !z;
		break;
	default:	/* AL, NV: both always execute */
		return (true);
	}

	if ((cond & 1) != 0)
		res = !res;
	return (res);
}

int
fasttrap_pid_probe(struct trapframe *tf)
{
	proc_t *p = curproc, *pp;
	struct rm_priotracker tracker;
	uint64_t gen;
	uintptr_t pc;
	uintptr_t new_pc = 0;
	fasttrap_bucket_t *bucket;
	fasttrap_tracepoint_t *tp, tp_local;
	pid_t pid;
	dtrace_icookie_t cookie;
	uint_t is_enabled = 0;

	pc = tf->tf_elr;

	/*
	 * Clear all user tracing flags. A thread that was sent to its scratch
	 * chunk and never arrived at the return trap (a signal handler that
	 * did not return, for example) leaves stale state behind; there is
	 * nothing to recover in it, so it is discarded.
	 */
	curthread->t_dtrace_ft = 0;
	curthread->t_dtrace_pc = 0;
	curthread->t_dtrace_npc = 0;
	curthread->t_dtrace_scrpc = 0;
	curthread->t_dtrace_astpc = 0;

	/*
	 * Treat a child created by a call to vfork(2) as if it were its
	 * parent. We know that there's only one thread of control in such a
	 * process: this one.
	 */
	pp = p;
	sx_slock(&proctree_lock);
	while (pp->p_vmspace == pp->p_pptr->p_vmspace)
		pp = pp->p_pptr;
	pid = pp->p_pid;
	if (pp != p) {
		PROC_LOCK(pp);
		if ((pp->p_flag & P_WEXIT) != 0) {
			/*
			 * This can happen if the child was created with
			 * rfork(2).  Userspace tracing cannot work reliably in
			 * such a scenario, but we can at least try.
			 */
			PROC_UNLOCK(pp);
			sx_sunlock(&proctree_lock);
			return (-1);
		}
		_PHOLD(pp);
		PROC_UNLOCK(pp);
	}
	sx_sunlock(&proctree_lock);

	rm_rlock(&fasttrap_tp_lock, &tracker);

	bucket = &fasttrap_tpoints.fth_table[FASTTRAP_TPOINTS_INDEX(pid, pc)];

	/*
	 * Lookup the tracepoint that the process just hit.
	 */
	for (tp = bucket->ftb_data; tp != NULL; tp = tp->ftt_next) {
		if (pid == tp->ftt_pid && pc == tp->ftt_pc &&
		    tp->ftt_proc->ftpc_acount != 0)
			break;
	}

	/*
	 * If we couldn't find a matching tracepoint, either a tracepoint has
	 * been inserted without using the pid<pid> ioctl interface (see
	 * fasttrap_ioctl), or somehow we have mislaid this tracepoint.
	 */
	if (tp == NULL) {
		rm_runlock(&fasttrap_tp_lock, &tracker);
		gen = atomic_load_acq_64(&pp->p_fasttrap_tp_gen);
		if (pp != p)
			PRELE(pp);
		if (curthread->t_fasttrap_tp_gen != gen) {
			/*
			 * At least one tracepoint associated with this PID has
			 * been removed from the table since the BRK was
			 * raised. Speculate that we hit a tracepoint that has
			 * since been removed, and retry the instruction. The
			 * ELR already names it.
			 */
			curthread->t_fasttrap_tp_gen = gen;
			return (0);
		}
		return (-1);
	}
	if (pp != p)
		PRELE(pp);

	if (tp->ftt_ids != NULL) {
		fasttrap_id_t *id;

		for (id = tp->ftt_ids; id != NULL; id = id->fti_next) {
			fasttrap_probe_t *probe = id->fti_probe;

			if (id->fti_ptype == DTFTP_ENTRY) {
				/*
				 * We note that this was an entry probe to help
				 * ustack() find the first caller.
				 */
				cookie = dtrace_interrupt_disable();
				DTRACE_CPUFLAG_SET(CPU_DTRACE_ENTRY);
				dtrace_probe(probe->ftp_id, tf->tf_x[0],
				    tf->tf_x[1], tf->tf_x[2], tf->tf_x[3],
				    tf->tf_x[4]);
				DTRACE_CPUFLAG_CLEAR(CPU_DTRACE_ENTRY);
				dtrace_interrupt_enable(cookie);
			} else if (id->fti_ptype == DTFTP_IS_ENABLED) {
				/*
				 * Note that in this case, we don't call
				 * dtrace_probe() since it's only an artificial
				 * probe meant to change the flow of control so
				 * that it encounters the true probe.
				 */
				is_enabled = 1;
			} else if (probe->ftp_argmap == NULL) {
				dtrace_probe(probe->ftp_id, tf->tf_x[0],
				    tf->tf_x[1], tf->tf_x[2], tf->tf_x[3],
				    tf->tf_x[4]);
			} else {
				uintptr_t t[5];

				fasttrap_usdt_args(probe, tf,
				    sizeof (t) / sizeof (t[0]), t);

				dtrace_probe(probe->ftp_id, t[0], t[1], t[2],
				    t[3], t[4]);
			}
		}
	}

	/*
	 * We're about to do a bunch of work so we cache a local copy of
	 * the tracepoint to emulate the instruction, and then find the
	 * tracepoint again later if we need to light up any return probes.
	 */
	tp_local = *tp;
	rm_runlock(&fasttrap_tp_lock, &tracker);
	tp = &tp_local;

	/*
	 * If there's an is-enabled probe connected to this tracepoint it means
	 * that dtrace -G put an instruction there that clears x0. As this
	 * probe is, in fact, enabled, we stuff 1 into x0 and skip the
	 * instruction.
	 */
	if (is_enabled) {
		tf->tf_x[0] = 1;
		new_pc = pc + tp->ftt_size;
		goto done;
	}

	/*
	 * We emulate certain types of instructions to ensure correctness
	 * (in the case of position dependent instructions) or optimize
	 * common cases. The rest we have the thread execute back in user-
	 * land.
	 */
	switch (tp->ftt_type) {
	case FASTTRAP_T_NOP:
		new_pc = pc + tp->ftt_size;
		break;

	case FASTTRAP_T_B:
		new_pc = tp->ftt_dest;
		break;

	case FASTTRAP_T_BL:
		tf->tf_lr = pc + tp->ftt_size;
		new_pc = tp->ftt_dest;
		break;

	case FASTTRAP_T_BCOND:
		if (fasttrap_cond_holds(tf->tf_spsr, tp->ftt_code))
			new_pc = tp->ftt_dest;
		else
			new_pc = pc + tp->ftt_size;
		break;

	case FASTTRAP_T_CBZ:
	case FASTTRAP_T_CBNZ:
	{
		uint64_t val = fasttrap_getreg(tf, tp->ftt_reg);

		if (tp->ftt_sf == 0)
			val &= 0xffffffffUL;
		if ((val == 0) == (tp->ftt_type == FASTTRAP_T_CBZ))
			new_pc = tp->ftt_dest;
		else
			new_pc = pc + tp->ftt_size;
		break;
	}

	case FASTTRAP_T_TBZ:
	case FASTTRAP_T_TBNZ:
	{
		uint64_t val = fasttrap_getreg(tf, tp->ftt_reg);
		bool bit = ((val >> tp->ftt_code) & 1) != 0;

		if (bit == (tp->ftt_type == FASTTRAP_T_TBNZ))
			new_pc = tp->ftt_dest;
		else
			new_pc = pc + tp->ftt_size;
		break;
	}

	case FASTTRAP_T_ADR:
		fasttrap_setreg(tf, tp->ftt_reg, tp->ftt_dest);
		new_pc = pc + tp->ftt_size;
		break;

	case FASTTRAP_T_LDRLIT:
	{
		uint64_t val = 0;
		int error;

		if (tp->ftt_opc == 1) {
			error = copyin((void *)tp->ftt_dest, &val, 8);
		} else {
			uint32_t v32 = 0;

			error = copyin((void *)tp->ftt_dest, &v32, 4);
			val = tp->ftt_opc == 2 ? (uint64_t)(int64_t)(int32_t)v32 :
			    v32;
		}
		if (error != 0) {
			/*
			 * The load faults: the process gets SIGSEGV and the
			 * instruction did not complete, so there is no return
			 * to report.
			 */
			fasttrap_sigsegv(p, curthread, tp->ftt_dest);
			tf->tf_elr = pc;
			return (0);
		}
		fasttrap_setreg(tf, tp->ftt_reg, val);
		new_pc = pc + tp->ftt_size;
		break;
	}

	case FASTTRAP_T_BR:
		new_pc = fasttrap_getreg(tf, tp->ftt_reg);
		break;

	case FASTTRAP_T_BLR:
		new_pc = fasttrap_getreg(tf, tp->ftt_reg);
		tf->tf_lr = pc + tp->ftt_size;
		break;

	case FASTTRAP_T_RET:
		new_pc = fasttrap_getreg(tf, tp->ftt_reg);
		break;

	case FASTTRAP_T_COMMON:
	{
		fasttrap_scrspace_t *scrspace;
		fasttrap_instr_t scratch[2];
		uintptr_t addr;

		/*
		 * Run the instruction out of line, in this thread's scratch
		 * chunk, followed by a trap that returns here.
		 */
		scrspace = fasttrap_scraddr(curthread, tp->ftt_proc);
		if (scrspace == NULL) {
			/*
			 * We failed to allocate scratch space for this thread.
			 * Try to write the original instruction back out and
			 * reset the pc.
			 */
			if (uwrite(p, &tp->ftt_instr, sizeof (tp->ftt_instr),
			    pc) != 0)
				fasttrap_sigtrap(p, curthread, pc);
			new_pc = pc;
			break;
		}

		addr = scrspace->ftss_addr;
		scratch[0] = tp->ftt_instr;
		scratch[1] = FASTTRAP_RET_INSTR;

		if (uwrite(curproc, scratch, sizeof (scratch), addr) != 0) {
			fasttrap_sigtrap(p, curthread, pc);
			new_pc = pc;
			break;
		}

		curthread->t_dtrace_scrpc = addr;
		curthread->t_dtrace_astpc = addr + sizeof (fasttrap_instr_t);
		curthread->t_dtrace_pc = pc;
		curthread->t_dtrace_npc = pc + tp->ftt_size;
		curthread->t_dtrace_on = 1;
		curthread->t_dtrace_step = 1;
		curthread->t_dtrace_ret = tp->ftt_retids != NULL;
		new_pc = addr;
		break;
	}

	default:
		panic("fasttrap: mishandled an instruction");
	}

done:
	/*
	 * If there were no return probes when we first found the tracepoint,
	 * we should feel no obligation to honor any return probes that were
	 * subsequently enabled -- they'll just have to wait until the next
	 * time around.
	 */
	if (tp->ftt_retids != NULL && tp->ftt_type != FASTTRAP_T_COMMON) {
		/*
		 * We need to wait until the results of the instruction are
		 * apparent before invoking any return probes. If this
		 * instruction was emulated we can just call
		 * fasttrap_return_common(); if it is executed out of line, we
		 * wait until the thread arrives at the return trap.
		 */
		fasttrap_return_common(tf, pc, pid, new_pc);
	}

	tf->tf_elr = new_pc;

	return (0);
}

int
fasttrap_return_probe(struct trapframe *tf)
{
	proc_t *p = curproc;
	uintptr_t pc = curthread->t_dtrace_pc;
	uintptr_t npc = curthread->t_dtrace_npc;
	uintptr_t astpc = curthread->t_dtrace_astpc;
	uint8_t ret = curthread->t_dtrace_ret;

	/*
	 * A BRK #FASTTRAP_RET_IMM that does not come from the scratch chunk of
	 * a thread we sent there is not ours.
	 */
	if (pc == 0 || tf->tf_elr != astpc)
		return (-1);

	curthread->t_dtrace_ft = 0;
	curthread->t_dtrace_pc = 0;
	curthread->t_dtrace_npc = 0;
	curthread->t_dtrace_scrpc = 0;
	curthread->t_dtrace_astpc = 0;

	/*
	 * We set the ELR to the address of the traced instruction so that it
	 * appears to dtrace_probe() that we're on the original instruction,
	 * then resume after it.
	 */
	if (ret != 0) {
		tf->tf_elr = pc;
		fasttrap_return_common(tf, pc, p->p_pid, npc);
	}
	tf->tf_elr = npc;

	return (0);
}

/*ARGSUSED*/
uint64_t
fasttrap_pid_getarg(void *arg, dtrace_id_t id, void *parg, int argno,
    int aframes)
{

	return (fasttrap_anarg(curthread->td_frame, 1, argno));
}

/*ARGSUSED*/
uint64_t
fasttrap_usdt_getarg(void *arg, dtrace_id_t id, void *parg, int argno,
    int aframes)
{

	return (fasttrap_anarg(curthread->td_frame, 0, argno));
}
