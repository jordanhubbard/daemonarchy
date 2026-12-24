///////////////////////////////////////////////////////////////////////////////
//                                                         
// TimerTest.cc
// -------------
// timer class test module
//                                               
// Design and Implementation by Bjoern Lemke               
//                                                         
// (C)opyright 1996 by Bjoern Lemke                        
//
//
///////////////////////////////////////////////////////////////////////////////


#include "../src/Exception.h"
#include "../src/BigInteger.h"

int main(int argc, char **argv)
{

    
    int numCheck = 1;
    int checkCount = 1;
    
    try
    {
	
	cout << "1.." << numCheck << endl;


	BigInteger d1("17997");
	// cout << "D1=" << d1 << endl;
	
	BigInteger d2("152000");
	
	BigInteger d3 = d1 - d2;
      
	cout << "ok " << checkCount << " bitmap check" << endl;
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

