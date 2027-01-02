/* BPFT traffic collector.
 * 
 * The version variable
 *
 *      BPFT $Id: version.c,v 1.6 2003/10/27 13:21:41 bartosh Exp $
 *
 */
#include <stdio.h>
#include "version.h"


char *version(){
	static char version[40];

#ifdef VERSION_SNAPHOT_ID
	sprintf(version, "%u.%u-snapshot-%s", VERSION_MAJOR, VERSION_MINOR, VERSION_SNAPHOT_ID);
#else
	sprintf(version, "%u.%u-release", VERSION_MAJOR, VERSION_MINOR);
#endif
	return version;
}
