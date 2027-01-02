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
 * $Source: /cvsroot/dancer/dancer/src/server.h,v $
 * $Revision: 1.1.1.1 $
 * $Date: 2000/11/13 02:42:48 $
 * $Author: holsta $
 * $State: Exp $
 * $Locker:  $
 *
 * ---------------------------------------------------------------------------
 *****************************************************************************/

#ifndef SERVER_H
#define SERVER_H

void ServerCleanup(void);
void ParseServer(char *);
void OnPrivmsg(char *, char *);
void OnMode(char *, char *);
void OnJoin(char *, char *);
void OnPart(char *, char *);
void OnQuit(char *, char *);
void OnNick(char *, char *);
void OnKick(char *, char *);
void OnPing(char *, char *);
void OnPong(char *, char *);
void OnTopic(char *, char *);
void OnError(char *, char *);
void OnNotice(char *, char *);
void OnInvite(char *, char *);
void OnNumeric(char *, int, char *);
void PingServer(void);

#endif /* SERVER_H */
