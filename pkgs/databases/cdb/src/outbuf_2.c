#include "outbuf.h"

static char outbuf_2_space[256];
static outbuf it = OUTBUF_INIT(outbuf_unixwrite,2,outbuf_2_space,sizeof outbuf_2_space);
outbuf *outbuf_2 = &it;
