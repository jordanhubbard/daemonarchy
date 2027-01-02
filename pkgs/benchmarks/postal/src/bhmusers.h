#ifndef USERLIST_H
#define USERLIST_H

using namespace std;

#include <string>
#include "conf.h"

#include <unordered_map>

#include "postal.h"

typedef enum { eNone = 0, eDefer, eReject, eBounce, eGrey } USER_SMTP_ACTION;

typedef struct
{
  USER_SMTP_ACTION action;
  int sync_time;
} BHM_DATA;

typedef std::unordered_map<string, BHM_DATA, hash<string> > NAME_MAP;

class BHMUsers
{
public:
  BHMUsers(const char *userListFile);
  ~BHMUsers() {};

private:
  BHMUsers(BHMUsers &list);

  NAME_MAP m_map;

  USER_SMTP_ACTION chrToAction(char c)
  {
    switch(c)
    {
    case 'd':
      return eDefer;
    case 'r':
      return eReject;
    case 'b':
      return eBounce;
    case 'g':
      return eGrey;
    }
    return eNone;
  }

  BHMUsers(const BHMUsers&);
  BHMUsers & operator=(const BHMUsers&);
};

#endif
