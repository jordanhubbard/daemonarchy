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
/* $Id: getlines.h,v 1.2 2002/03/15 22:04:38 qha Exp $ */

#ifndef GETLINES_H
#define GETLINES_H

/*
 * getlines: return a pointer to a newly allocated array of newly allocated
 * strings containing steam. the last string is followed by a NULL-pointer.
 */
char **getlines(FILE *stream);

/*
 * getmorelines: fill out lines whith stream and return a pointer to the
 * reallocated array of some old and some newly allocated strings. the last
 * string is followed by a NULL-pointer.
 */
char **getmorelines(FILE *stream, char **lines);

/*
 * getline: return a pointer to a newly allocated string containing the next
 * line in stream
 */
char *get_line(FILE *stream);

#endif /* GETLINES_H */
