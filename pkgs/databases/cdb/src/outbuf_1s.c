#include "outbuf.h"

static char outbuf_1small_space[256];
static outbuf it = OUTBUF_INIT(outbuf_unixwrite,1,outbuf_1small_space,sizeof outbuf_1small_space);
outbuf *outbuf_1small = &it;
