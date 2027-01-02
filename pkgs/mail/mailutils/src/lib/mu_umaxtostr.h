#include <stdint.h>
#define MU_UMAXTOSTR_IDX_MAX 8
char const *mu_umaxtostr_n (int n, uintmax_t val);
static inline char const *mu_umaxtostr (uintmax_t val) {
  return mu_umaxtostr_n (0, val);
}
