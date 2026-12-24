#ifndef _PROCESS_H_INCLUDED_
#define _PROCESS_H_INCLUDED_
///////////////////////////////////////////////////////////////////////////////
//                                                         
// Process.h
// ---------
// Process class defintion
//                                                         
// (C)opyright 2000-2016 Bjoern Lemke
//
// Design and Implementation by Bjoern Lemke               
//                                                         
// INTERFACE MODULE
//
// Class: Process
// 
// Description: Utility class for POSIX process handling
//
// Status: CLEAN
//
///////////////////////////////////////////////////////////////////////////////

class Process {

public:

    Process();
    ~Process();

    int getPid() const;
    void kill(int sig) const;

private:
    
};
#endif



