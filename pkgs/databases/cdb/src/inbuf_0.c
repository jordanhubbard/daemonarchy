#include "outbuf.h"
#include "inbuf.h"

static num inbuf_0_read(num fd,char *buf,num len)
{
  if (outbuf_flush(outbuf_1) == -1) return -1;
  return inbuf_unixread(fd,buf,len);
}

static char inbuf_0_space[INBUF_SIZE];
static inbuf it = INBUF_INIT(inbuf_0_read,0,inbuf_0_space,sizeof inbuf_0_space);
inbuf *inbuf_0 = &it;
