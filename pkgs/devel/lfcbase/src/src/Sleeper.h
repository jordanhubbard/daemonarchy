#ifndef _SLEEPER_H_INCLUDED_
#define _SLEEPER_H_INCLUDED_
///////////////////////////////////////////////////////////////////////////////
//                                                         
// Sleeper.h
// ---------
// Sleeper class defintion
//                                                         
// (C)opyright 2000-2016 Bjoern Lemke
//
// Design and Implementation by Bjoern Lemke               
//                                                         
// INTERFACE MODULE
//
// Class: Sleeper
// 
// Description: Sleeper class implementation
//
// Status: CLEAN
//
///////////////////////////////////////////////////////////////////////////////

class Sleeper {

public:

    Sleeper();
    ~Sleeper();

    static void secSleep(unsigned int n);
    static void milliSleep(unsigned long n);
    static void microSleep(unsigned long n);
    static void nanoSleep(unsigned long n);
    
private:
    
};
#endif
