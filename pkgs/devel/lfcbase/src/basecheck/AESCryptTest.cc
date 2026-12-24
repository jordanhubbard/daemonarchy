///////////////////////////////////////////////////////////////////////////////
//                                                         
// AESCryptTest.cc
// -------------
// AESCrypt class test module
//                                               
// Design and Implementation by Bjoern Lemke               
//                                                         
// (C)opyright 2010 by Bjoern Lemke                        
//
//
///////////////////////////////////////////////////////////////////////////////

#include "../src/Exception.h"
#include "../src/AESCrypt.h"

int main(int argc, char **argv)
{

    int numCheck = 1;
    int checkCount = 1;
    
    try {
	
	cout << "1.." << numCheck << endl;
	
	AESCrypt c("33b1931dca3bf660c9f171f0abed703a", 128);
	Chain encrypted = c.encrypt("This is just an example");

	cout << "ok " << checkCount << " - aes encryption" << endl;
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

