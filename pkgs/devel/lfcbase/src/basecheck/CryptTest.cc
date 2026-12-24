///////////////////////////////////////////////////////////////////////////////
//                                                         
// MatchTest.cc
// -------------
// MatchTest class test module
//                                               
// Design and Implementation by Bjoern Lemke               
//                                                         
// (C)opyright 2004 by Bjoern Lemke                        
//
//
///////////////////////////////////////////////////////////////////////////////

#include "../src/Exception.h"
#include "../src/Crypt.h"

int main(int argc, char **argv)
{

    int numCheck = 1;
    int checkCount = 1;
    
    try {
		
	cout << "1.." << numCheck << endl;
	
	Crypt c("lemke");
	
	Chain encrypted = c.getEncryption();
	
	cout << "ok " << checkCount << " - encryption" << endl;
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

