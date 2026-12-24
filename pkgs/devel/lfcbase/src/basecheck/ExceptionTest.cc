///////////////////////////////////////////////////////////////////////////////
//                                                         
// ExceptionTest.cc
// -------------
// string class test module
//                                               
// Design and Implementation by Bjoern Lemke               
//                                                         
// (C)opyright 1996 by Bjoern Lemke                        
//
//
///////////////////////////////////////////////////////////////////////////////

#include "../src/Exception.h"
#include "../src/Chain.h"

int main(int argc, char **argv)
{


    int numCheck = 1;
    int checkCount = 1;
    
    try
    {

	cout << "1.." << numCheck << endl;


	Chain module("Mod");
	int line = 33;
	Chain msg("msg");
	Chain es = Chain(module) + Chain("[Line ") + Chain(line) + Chain("]") + Chain(" : ") + Chain(msg);
	Exception e(EXLOC, es);
	
	Exception e2 = e;

	try
	{	    
	    throw Exception(EXLOC, es);
	}
	catch (Exception e)
	{
	    
	    Chain msg;
	    e.pop(msg);
	    cout << "ok " << checkCount << " exception" << endl;
	}
	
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

