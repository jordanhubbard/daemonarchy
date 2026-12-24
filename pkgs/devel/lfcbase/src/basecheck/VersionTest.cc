///////////////////////////////////////////////////////////////////////////////
//                                                         
// VersionTest.cc
// -------------
// version string test module
//                                               
// Design and Implementation by Bjoern Lemke               
//                                                         
// (C)opyright 2006 by Bjoern Lemke                        
//
//
///////////////////////////////////////////////////////////////////////////////

#include <iostream>
#include "../src/Exception.h"

using namespace std;

extern char __lfcVersionString[];

int main(int argc, char **argv)
{

    int numCheck = 1;
    int checkCount = 1;
    
    try {
	
	
	cout << "1.." << numCheck << endl;
	cout << "ok " << checkCount << " - lfc version is " << __lfcVersionString << endl;
	numCheck++;
		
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
    

