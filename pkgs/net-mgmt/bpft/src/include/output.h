/*
 * Copyright (c) 2001 Grumbler <g@grumbler.org>
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that: (1) source code distributions
 * retain the above copyright notice and this paragraph in its entirety, (2)
 * distributions including binary code include the above copyright notice and
 * this paragraph in its entirety in the documentation or other materials
 * provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED ``AS IS'' AND WITHOUT ANY EXPRESS OR IMPLIED
 * WARRANTIES, INCLUDING, WITHOUT LIMITATION, THE IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE.
 *
 *
 * BPFT - bpfilter trafic collector
 *
 * $Id: output.h,v 1.2 2002/10/18 03:28:27 stas_degteff Exp $
 * Declarations of common functions for trafstat & traflog utilities.
 *
 */

/* Output list sort orders values */
#define ORDER_TO	0
#define ORDER_FROM	1
#define ORDER_SIZE      2
#define ORDER_PORT	3	/* For the 'OLD' LAYOUT */
#define ORDER_DPORT	3
#define ORDER_SPORT	4

extern unsigned short order;

