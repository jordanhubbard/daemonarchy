/******************************************************************************
 *                    Internetting Cooperating Programmers
 * ----------------------------------------------------------------------------
 *
 *  ____    PROJECT
 * |  _ \  __ _ _ __   ___ ___ _ __ 
 * | | | |/ _` | '_ \ / __/ _ \ '__|
 * | |_| | (_| | | | | (_|  __/ |   
 * |____/ \__,_|_| |_|\___\___|_|   the IRC bot
 *
 * All files in this archive are subject to the GNU General Public License.
 *
 * $Source: /cvsroot/dancer/dancer/src/convert.h,v $
 * $Revision: 1.1.1.1 $
 * $Date: 2000/11/13 02:42:41 $
 * $Author: holsta $
 * $State: Exp $
 * $Locker:  $
 *
 * ---------------------------------------------------------------------------
 *****************************************************************************/

#ifndef CONVERT_H
#define CONVERT_H

typedef struct {
  char  *name;
  int	hdiff;
  int	mdiff;
  ulong sig;
  ulong let;
} tz;


void TimeZoneInit(void);
void Convert(char *from, char *line);
void TimeZone(char *from, char *line);
void Exchange(char *from, char *line);

#endif /* CONVERT_H */
