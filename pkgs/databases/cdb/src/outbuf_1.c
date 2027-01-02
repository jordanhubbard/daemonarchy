#include "outbuf.h"

static char outbuf_1_space[OUTBUF_SIZE];
static outbuf it = OUTBUF_INIT(outbuf_unixwrite,1,outbuf_1_space,sizeof outbuf_1_space);
outbuf *outbuf_1 = &it;
