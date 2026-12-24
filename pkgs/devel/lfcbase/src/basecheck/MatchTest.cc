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
#include "../src/Matcher.h"

int main(int argc, char **argv)
{

    int numCheck = 1;
    int checkCount = 1;
    
    try
    {

	cout << "1.." << numCheck << endl;
	
	Chain e("t1|t2");
	
	Matcher m(e);
       
	m.prepare();
	
	if ( m.match("t1") )
	    cout << "ok " << checkCount << " - match test" << endl;
	else
	    cout << "not ok " << checkCount << " - match test" << endl;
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

