#if !defined(RTC_MIDDLE_H) || defined(RTC_BEGIN_H) || defined(RTC_END_H)
 # error "rtc_end_h must follow rtc_middle.h"
#else
#undef RTC_MIDDLE_H
#define RTC_END_H

#undef CF_BEGIN
#undef CF_END
#undef CF_BOOL
#undef CF_INT
#undef CF_ADDR
#undef CF_STR
#undef CF_PERM
#undef CF_INT_P

#endif
