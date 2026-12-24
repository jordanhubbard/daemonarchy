///////////////////////////////////////////////////////////////////////////////
//                                                         
// GetOptTest.cc
// -------------
// GetOpt class test module
//                                               
// Design and Implementation by Bjoern Lemke               
//                                                         
// (C)opyright 2003 by Bjoern Lemke                        
//
//
///////////////////////////////////////////////////////////////////////////////

#include "../src/Exception.h"
#include "../src/GetOpt.h"

int main(int argc, char **argv)
{


    int numCheck = 1;
    int checkCount = 1;
    
    try
    {
	
	cout << "1.." << numCheck << endl;

	    
	int argc = 4;
	char* argv[] = { (char*)"-a" , (char*)"-b", (char*)"-c",  (char*)"berta" };

	GetOpt myOpt(argc, argv, (char*)"abc:");	
	int o = myOpt.firstOpt();
	while ( o )
	{
	    switch (o)
	    {
	    case 'a':
		// cout << "got option a" << endl;
		break;
	    case 'b':
		// cout << "got option b" << endl;
		break;
	    case 'c':
		// cout << "got option c" << endl;
		// cout << "got option arg" << myOpt.getArg() << endl;
		break;
	    }
	    
	    o = myOpt.nextOpt();
	    
	}
	
	cout << "ok " << checkCount << " - getopt" << endl;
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

