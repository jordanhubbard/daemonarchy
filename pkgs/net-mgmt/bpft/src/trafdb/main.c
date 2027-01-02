/*
 *
 *      Copyleft (c) 2003 Alexander Ilyin 
 *	Copyleft (c) 2001 Grumbler <g@grumbler.org>
 *
 *	Copyright (c) 1999 RISS-Telecom Networking Center
 *
 *	Copyright (c) 1993 The CAD lab of the
 *	Novosibirsk Institute of Broadcasting and Telecommunication
 *
 *
 * Redistribution and use in source forms, with and without modification,
 * are permitted provided that this entire comment appears intact.
 * Redistribution in binary form may occur without any restrictions.
 *
 * THIS SOFTWARE IS PROVIDED ``AS IS'' WITHOUT ANY WARRANTIES OF ANY KIND.
 */

/*	main.c - tcp/udp data traffic saver to the PostgreSQL database	*/

#include "commondb.h"
#include <libpq-fe.h>

int
main(argc, argv)
	int argc;
	char **argv;
{

	int retval = 0;
	
	program_name = stripdir(argv[0]);
	initParams();

	moveTheCurentLog();

	retval =  processTheSpool();
	
	
	if(retval == 0) {
		printf("Log successfuly was saved!\n");
	} else {
		printf("Errors was found during execution\n");
	}
	
	exit(retval);
}



