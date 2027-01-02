#include "num.h"

num num_from4bytes(const char *s)
{
  num result;

  result  = (unsigned char) s[3]; result <<= 8;
  result += (unsigned char) s[2]; result <<= 8;
  result += (unsigned char) s[1]; result <<= 8;
  result += (unsigned char) s[0];
  return result;
}
