#include "inbuf.h"

void inbuf_init(inbuf *s,num (*op)(num,char *,num),num fd,char *buf,num len)
{
  s->x = buf;
  s->fd = fd;
  s->op = op;
  s->p = 0;
  s->n = len;
}
