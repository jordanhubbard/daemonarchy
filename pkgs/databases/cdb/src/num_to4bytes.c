#include "num.h"

void num_to4bytes_allowoverflow(char *s,num u)
{
  s[0] = u & 255; u >>= 8;
  s[1] = u & 255; u >>= 8;
  s[2] = u & 255;
  s[3] = u >> 8;
}
