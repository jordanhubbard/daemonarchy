#include <unistd.h>
#include "outbuf.h"

num outbuf_unixwrite(num fd,const char *x,num len)
{
  if (len > 16777216) len = 16777216;
  return write(fd,x,len);
}
