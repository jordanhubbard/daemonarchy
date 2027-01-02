/*	$NetBSD: pfilter.h,v 1.1.1.2 2023/09/23 05:26:58 lukem Exp $	*/
/*	from	NetBSD: pfilter.h,v 1.2 2020/07/04 05:18:37 lukem Exp	*/

void pfilter_open(void);
void pfilter_notify(int, const char *);
