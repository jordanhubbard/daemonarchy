/* -*- mode: C; c-basic-offset: 4; -*- */
/*
   bogosort - sorts or doesn't sort files or its standard input

   Copyright (C) 2000, 2001, 2002 Ulrik Haugen

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 2, or (at your option)
   any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program; if not, write to the Free Software Foundation,
   Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.  
*/
/* $Id: getlines.c,v 1.3 2002/05/04 20:22:22 qha Exp $ */

#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <sys/types.h>
#include "system.h"

#include <stdio.h>
#include "getlines.h"

#define CHARSTEP 80
#define LINESTEP 1024

char *xmalloc();
char *xrealloc();
char *xstrdup();

/*
 * getlines: return a pointer to a newly allocated array of newly allocated
 * strings containing steam. the last string is followed by a NULL-pointer.
 */
char **
getlines(FILE *stream)
{
    int numlines = 0, allocated = 0;
    char *s = NULL;
    char **ss = NULL;

    /* read all lines available */
    while ((s = get_line(stream)) != NULL) {
	if (numlines == allocated)		/* make more room if needed */
	    ss = (char **)xrealloc(ss,
		    (allocated += LINESTEP) * sizeof (char *));
	ss[numlines++] = s;
    }

    if (numlines == allocated)			/* make more room if needed */
	ss = (char **)xrealloc(ss, ++allocated * sizeof (char *));
    ss[numlines] = NULL;

    return ss;
}


/*
 * getmorelines: fill out lines whith stream and return a pointer to the
 * reallocated array of some old and some newly allocated strings. the last
 * string is followed by a NULL-pointer.
 */
char **
getmorelines(FILE *stream, char **lines)
{
    int numlines = 0, allocated = 0;
    char *s = NULL;
    char **ss = lines;

    /* count the lines in ss */
    for (; ss[numlines] != NULL; numlines++) ;
    allocated = numlines + 1;	/* this is a lie, but it's close enough */

    /* read all lines available */
    while ((s = get_line(stream)) != NULL) {
	if (numlines == allocated)		/* make more room if needed */
	    ss = (char **)xrealloc(ss,
		    (allocated += LINESTEP) * sizeof (char *));
	ss[numlines++] = s;
    }

    if (numlines == allocated)			/* make more room if needed */
	ss = (char **)xrealloc(ss, ++allocated * sizeof (char *));
    ss[numlines] = NULL;

    return ss;
}

/*
 * getline: return a pointer to a newly allocated string containing the next
 * line in stream, return NULL on EOF
 */
char *
get_line(FILE *stream)
{
    int c, numchars = 0, allocated = 0;
    char *s = NULL;

    /* read all chars available */
    for (c = getc(stream); (c != EOF) && (c != '\n'); c = getc(stream)) {
	if (numchars == allocated)		/* make more room if needed */
	    s = xrealloc(s, (allocated += CHARSTEP) * sizeof (char));
	s[numchars++] = (char) c;
    }

    if ((c == EOF) && (numchars == 0)) return NULL;

    if (numchars == allocated)			/* make more room if needed */
	s = xrealloc(s, (allocated += 2) * sizeof (char));
    s[numchars++] = '\n';
    s[numchars] = '\0';

    return s;
}
