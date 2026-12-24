///////////////////////////////////////////////////////////////////////////////
//                                                         
// BitmapTest.cc
// -------------
// Bitmap class test module
//                                               
// Design and Implementation by Bjoern Lemke               
//                                                         
// (C)opyright 2002 by Bjoern Lemke                        
//
//
///////////////////////////////////////////////////////////////////////////////

#include "../src/Exception.h"
#include "../src/Chain.h"
#include "../src/Bitmap.h"

int main(int argc, char **argv)
{


    int numCheck = 1;
    int checkCount = 1;
    
    try
    {
	
	cout << "1.." << numCheck << endl;

	Bitmap bm(20);
      
      
	// cout << "Bitmap is " << bm.toChain() << endl;
	
	bm.setValue(4, true);
	bm.setValue(9, true);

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

