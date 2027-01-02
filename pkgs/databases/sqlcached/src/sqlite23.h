#ifndef _SQLITE23_H_
#define _SQLITE23_H_

#ifndef SQLITE3
#include <sqlite.h>
#else
#include <sqlite3.h>

#define sqlite sqlite3

static inline sqlite *sqlite_open(char *dbname, int mode, char **err) {
	sqlite3 *db;
	if (sqlite3_open(dbname, &db) != SQLITE_OK) {
		*err = "SHIM: Open failed";
		return NULL;
	}
	return db;
}

#define sqlite_close sqlite3_close

#define sqlite_exec sqlite3_exec

#define sqlite_changes sqlite3_changes

#endif

#endif
