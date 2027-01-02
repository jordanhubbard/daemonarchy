#include "auto_home.h"
#include "hier.h"

void hier(void)
{
  hier_h(auto_home,02755);
  hier_d(auto_home,"bin",02755);

  hier_c(auto_home,"bin","cdbget",0755);
  hier_c(auto_home,"bin","cdbmake",0755);
  hier_c(auto_home,"bin","cdbdump",0755);
  hier_c(auto_home,"bin","cdbstats",0755);
  hier_c(auto_home,"bin","cdbtest",0755);
  hier_c(auto_home,"bin","cdbmake-12",0755);
  hier_c(auto_home,"bin","cdbmake-sv",0755);

  hier_c(auto_home,"bin","cdb64get",0755);
  hier_c(auto_home,"bin","cdb64make",0755);
  hier_c(auto_home,"bin","cdb64dump",0755);
  hier_c(auto_home,"bin","cdb64stats",0755);
  hier_c(auto_home,"bin","cdb64test",0755);
  hier_c(auto_home,"bin","cdb64make-12",0755);
  hier_c(auto_home,"bin","cdb64make-sv",0755);
}
