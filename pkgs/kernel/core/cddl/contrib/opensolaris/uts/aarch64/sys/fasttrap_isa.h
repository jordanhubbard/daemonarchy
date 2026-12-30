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
 */

#ifndef	_FASTTRAP_ISA_H
#define	_FASTTRAP_ISA_H

#pragma ident	"%Z%%M%	%I%	%E% SMI"

#include <sys/types.h>

#ifdef	__cplusplus
extern "C" {
#endif

/*
 * User-land tracing on aarch64.
 *
 * Every A64 instruction is 4 bytes, so a tracepoint is one BRK. The trap
 * comment values are distinct from the kernel's invop BRK (0x40d, see
 * BRK_IMM16_VAL in <sys/dtrace.h>). The kernel dispatches an EL0 BRK with
 * FASTTRAP_IMM to fasttrap_pid_probe() and one with FASTTRAP_RET_IMM to
 * fasttrap_return_probe(); any other BRK is an ordinary SIGTRAP.
 */
#define	FASTTRAP_IMM		0x40e
#define	FASTTRAP_RET_IMM	0x40f
#define	FASTTRAP_BRK(imm)	(0xd4200000U | ((uint32_t)(imm) << 5))
#define	FASTTRAP_INSTR		FASTTRAP_BRK(FASTTRAP_IMM)
#define	FASTTRAP_RET_INSTR	FASTTRAP_BRK(FASTTRAP_RET_IMM)

#define	FASTTRAP_MAX_INSTR_SIZE		4

/*
 * A per-thread scratch chunk holds the displaced instruction followed by
 * FASTTRAP_RET_INSTR.
 */
#define	FASTTRAP_SUNWDTRACE_SIZE	8

typedef uint32_t	fasttrap_instr_t;

typedef struct fasttrap_machtp {
	fasttrap_instr_t ftmt_instr;	/* orig. instr. */
	uint8_t		ftmt_size;	/* instruction size, always 4 */
	uint8_t		ftmt_type;	/* emulation type */
	uint8_t		ftmt_code;	/* condition, or bit number for TBZ */
	uint8_t		ftmt_reg;	/* Rt, Rd or Rn */
	uint8_t		ftmt_sf;	/* 64-bit operand */
	uint8_t		ftmt_opc;	/* LDR literal size/sign selector */
	uintptr_t	ftmt_dest;	/* branch target, ADR result, LDR address */
} fasttrap_machtp_t;

#define	ftt_instr	ftt_mtp.ftmt_instr
#define	ftt_size	ftt_mtp.ftmt_size
#define	ftt_type	ftt_mtp.ftmt_type
#define	ftt_code	ftt_mtp.ftmt_code
#define	ftt_reg		ftt_mtp.ftmt_reg
#define	ftt_sf		ftt_mtp.ftmt_sf
#define	ftt_opc		ftt_mtp.ftmt_opc
#define	ftt_dest	ftt_mtp.ftmt_dest

#define	FASTTRAP_T_COMMON	0x00	/* common case -- run out of line */
#define	FASTTRAP_T_B		0x01	/* B */
#define	FASTTRAP_T_BL		0x02	/* BL */
#define	FASTTRAP_T_BCOND	0x03	/* B.cond, BC.cond */
#define	FASTTRAP_T_CBZ		0x04	/* CBZ */
#define	FASTTRAP_T_CBNZ		0x05	/* CBNZ */
#define	FASTTRAP_T_TBZ		0x06	/* TBZ */
#define	FASTTRAP_T_TBNZ		0x07	/* TBNZ */
#define	FASTTRAP_T_ADR		0x08	/* ADR and ADRP; ftt_dest is the result */
#define	FASTTRAP_T_LDRLIT	0x09	/* LDR (literal), general registers */
#define	FASTTRAP_T_BR		0x0a	/* BR */
#define	FASTTRAP_T_BLR		0x0b	/* BLR */
#define	FASTTRAP_T_RET		0x0c	/* RET */

/*
 * For performance rather than correctness.
 */
#define	FASTTRAP_T_NOP		0x11	/* NOP, and PRFM (literal) */

#define	FASTTRAP_AFRAMES		3
#define	FASTTRAP_RETURN_AFRAMES		4
#define	FASTTRAP_ENTRY_AFRAMES		3
#define	FASTTRAP_OFFSET_AFRAMES		3

#ifdef	__cplusplus
}
#endif

#endif	/* _FASTTRAP_ISA_H */
