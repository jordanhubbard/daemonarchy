///////////////////////////////////////////////////////////////////////////////
//                                                         
// SemTest.cc
// -------------
// Semaphore class test module
//                                               
// Design and Implementation by Bjoern Lemke               
//                                                         
// (C)opyright 1996 by Bjoern Lemke                        
//
//
///////////////////////////////////////////////////////////////////////////////

#include "../src/Exception.h"
#include "../src/Semaphore.h"

int main(int argc, char **argv)
{

    int numCheck = 1;
    int checkCount = 1;
    
    try
    {

	cout << "1.." << numCheck << endl;
	
	Semaphore s1(123);
	s1.init();
	
	int i=1000;
	while (i>0)
	{
	    s1.P();
	    s1.V();
	    i--;
	}
	s1.destroy();

	cout << "ok " << checkCount << " - P/V " << endl;
	checkCount++;


    }
    catch (Exception e)
    {
	Chain msg;
	e.pop(msg);
	cout << "not ok " << checkCount << " - " << msg << endl;
	return 1;
    }
    
    return 0;
   
}


