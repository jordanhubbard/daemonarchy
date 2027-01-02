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
 * $Source: /cvsroot/dancer/dancer/src/files.h,v $
 * $Revision: 1.1.1.1 $
 * $Date: 2000/11/13 02:42:41 $
 * $Author: holsta $
 * $State: Exp $
 * $Locker:  $
 *
 * ---------------------------------------------------------------------------
 *****************************************************************************/

#ifndef FILES_H
#define FILES_H

#ifndef CURRENT_DIR_PREFIX
#define CURRENT_DIR_PREFIX "./"
#endif

#define CONFIGFILE      CURRENT_DIR_PREFIX "dancer.config"
#define SETFILE         CURRENT_DIR_PREFIX "dancer.set"
#define BUGFILE         CURRENT_DIR_PREFIX "dancer.bugs"
#define FUNCFILE        CURRENT_DIR_PREFIX "dancer.funcs"
#define USERFILE        CURRENT_DIR_PREFIX "dancer.users"
#define LOGFILE         CURRENT_DIR_PREFIX "logfile"
#define EXPFILE         CURRENT_DIR_PREFIX "dancer.explain"
#define SEENFILE        CURRENT_DIR_PREFIX "dancer.seen"
#define TELLFILE        CURRENT_DIR_PREFIX "dancer.tell"
#define BANFILE         CURRENT_DIR_PREFIX "dancer.bans"
#define WARNFILE        CURRENT_DIR_PREFIX "dancer.warnlist"
#define SERVFILE        CURRENT_DIR_PREFIX "dancer.serv"
#define FPLFILE         CURRENT_DIR_PREFIX "dancer.fplconf"
#define NEWSFILE	CURRENT_DIR_PREFIX "dancer.news"

#endif /* FILES_H */
