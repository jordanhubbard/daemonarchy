///////////////////////////////////////////////////////////////////////////////
//                                                         
// Base64Coder.cc
// --------------
// Base64 encoding and decoding
//                                               
// Design and Implementation by Bjoern Lemke               
//                                                         
// (C)opyright 2009-2016 Bjoern Lemke
//
// IMPLEMENTATION MODULE
//
// Class: Base64Coder
// 
// Description: Base64 coding wrapper class
//
// Status: CLEAN
//
///////////////////////////////////////////////////////////////////////////////


// INCLUDES

#include "Base64Coder.h"
#include "Exception.h"

#include "base64.h"

extern "C" char *encode_base64(unsigned long long size, unsigned char *src);
extern "C" unsigned long long  decode_base64(unsigned char *dest, const char *src);

Base64Coder::Base64Coder()
{    
}

Base64Coder::~Base64Coder()
{

}

char* Base64Coder::encode(unsigned long long size, unsigned char *src)
{
    return ::encode_base64(size, src);
}

unsigned long long Base64Coder::decode(char* src, unsigned char* buf, unsigned long long bufSize)
{
    return ::decode_base64(buf, src);   
}
