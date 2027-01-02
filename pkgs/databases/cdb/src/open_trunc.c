#include <sys/types.h>
#include <fcntl.h>
#include "open.h"

num open_trunc(const char *fn)
{ return open(fn,O_WRONLY | O_NDELAY | O_TRUNC | O_CREAT,0644); }
