#include <unistd.h>
#include <sys/types.h>
#include "seek.h"

num seek_cur(num fd)
{ return lseek(fd,(off_t) 0,SEEK_CUR); }
