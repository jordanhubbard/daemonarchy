///////////////////////////////////////////////////////////////////////////////
//                                                         
// DatetimeTest.cc
// ---------------
// datetime class test module
//                                               
// Design and Implementation by Bjoern Lemke               
//                                                         
// (C)opyright 1996 by Bjoern Lemke                        
//
//
///////////////////////////////////////////////////////////////////////////////


#include "../src/Exception.h"
#include "../src/Host.h"

int main(int argc, char **argv)
{

  try {

      Host h;

      Chain n = h.getName();

      cout << n <<  endl;
  }
  catch (Exception e)
  {
      e.print();
  }


}

