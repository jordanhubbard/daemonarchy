///////////////////////////////////////////////////////////////////////////////
//                                                         
// StackTest.cc - Testing the StackT template
//                                                         
// Design and Implementation by Bjoern Lemke               
//                                                         
// (C)opyright 2002-2019 by Bjoern Lemke                        
//
// IMPLEMENTATION MODULE
//
// 
// 
// Description: Testing the SetT class
//
///////////////////////////////////////////////////////////////////////////////


#include "../src/Exception.h"
#include "../src/StackT.h"

#include <stdlib.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    
    int numCheck = 1;
    int checkCount = 1;
    
    try {
	

	cout << "1.." << numCheck << endl;
	
	StackT<Chain> myStack;
	
	myStack.Push("Hello");
	myStack.Push("fsdfdsfsd");
	myStack.Push("KJJJJJJ");
	myStack.Push("oooooooooooooooooo");
	
	StackT<Chain> yourStack(myStack);
		
	yourStack = myStack;
		
	Chain i;
	while ( myStack.Pop(i) );
	while ( yourStack.Pop(i) );

	
	cout << "ok " << checkCount << " - stack test" << endl;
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





