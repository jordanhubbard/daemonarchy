#ifndef _HOST_H_INCLUDED_
#define _HOST_H_INCLUDED_
///////////////////////////////////////////////////////////////////////////////
//                                                         
// Host.h
// ------
// Host class defintion
//                                                         
// (C)opyright 2000-2016 Bjoern Lemke
//
// INTERFACE MODULE
//
// Class: Host
// 
// Description: Hostname utility class
//
// Status: CLEAN
//
///////////////////////////////////////////////////////////////////////////////


#include "Chain.h"

class Host {

public:

    Host();
    ~Host();

    Chain getName() const;

private:
    
};

#endif



