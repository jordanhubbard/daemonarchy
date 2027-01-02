#include "outbuf.h"

void outbuf_init(outbuf *s,num (*op)(num,const char *,num),num fd,char *buf,num len)
{
  s->x = buf;
  s->fd = fd;
  s->op = op;
  s->p = 0;
  s->n = len;
}
