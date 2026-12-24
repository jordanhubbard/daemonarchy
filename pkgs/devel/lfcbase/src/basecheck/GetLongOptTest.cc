///////////////////////////////////////////////////////////////////////////////
//                                                         
// GetLongOptTest.cc
// -----------------
// GetLongOpt class test module
//                                               
// Design and Implementation by Bjoern Lemke               
//                                                         
// (C)opyright 2009 by Bjoern Lemke                        
//
//
///////////////////////////////////////////////////////////////////////////////

#include "../src/Exception.h"
#include "../src/GetLongOpt.h"

int main(int argc, char **argv)
{

    int numCheck = 1;
    int checkCount = 1;
    
    try
    {
	
	cout << "1.." << numCheck << endl;
	
	int argc = 3;
	char* argv[] = { (char*)"getlongopttest", (char*)"--opt1=peter" , (char*)"--opt2" };

	GetLongOpt myOpt(argc, argv);
	
	myOpt.addOpt("opt1", "erwin");
	myOpt.addOpt("opt2", "heinz");

	// cout << "opt1 is " << myOpt.getOptValue("opt1") << endl;

	if ( myOpt.getOptValue("opt1") == Chain("peter") )
	    cout << "ok " << checkCount << " - getOptValue" << endl;
	else
	    cout << "not ok " << checkCount << " - getOptValue value = " << myOpt.getOptValue("opt1") << endl;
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

