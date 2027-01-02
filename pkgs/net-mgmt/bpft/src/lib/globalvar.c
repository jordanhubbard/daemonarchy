/* BPFT traffic collector.
 * Global variables.
 *
 * Copyright (c) 2001 Stas Degteff <g@grumbler.org>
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
 * BPFT $Id: globalvar.c,v 1.2 2002/10/18 03:28:27 stas_degteff Exp $
 *
 */
int n_entry = 0;		/* counter for number of records */
struct t_entry  *entries;       /* collected traffic table */
