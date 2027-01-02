#ifndef _DECIMAL_H_INCLUDED_
#define _DECIMAL_H_INCLUDED_
///////////////////////////////////////////////////////////////////////////////
//                                                         
// Decimal.h
// ------------
// Decimal class definition
//                                                         
// Design and Implementation by Bjoern Lemke               
// 
// (C)opyright 2000-2026 Bjoern Lemke
//                                                         
// INTERFACE MODULE
//
// Class: Decimal
// 
// Description: Decimal class native decimal values
//
// Status: CLEAN
//
///////////////////////////////////////////////////////////////////////////////

// INCLUDES
#include "Chain.h"

class Decimal {

public:

    enum RoundMode { UP, DOWN, HALFUP, HALFDOWN };
    
    Decimal();

    Decimal(const Chain& val);
    Decimal(const long long val, const unsigned char scale);
    ~Decimal();    

    Decimal abs() const;
    bool isPositive() const;
    void negate();

    Decimal add(const Decimal& d) const;
    Decimal sub(const Decimal& d) const;
    Decimal mul(const Decimal& d) const;
    Decimal div(const Decimal& d) const;
    Decimal scaleTo(const unsigned char scale, const RoundMode mode = DOWN ) const;

    long long getLong() const;
    unsigned char getScale() const;

    long long asLong() const;
    int asInteger() const;
    short asShort() const;
    char asChar() const;

    float asFloat() const;
    double asDouble() const;
    
    Chain toChain() const;
    
    Decimal& operator = ( const Decimal& d);
    Decimal& operator += ( const Decimal& d);
    Decimal& operator -= ( const Decimal& d);
    bool operator == ( const Decimal& d) const;
    bool operator != ( const Decimal& d) const;
    bool operator < ( const Decimal& d) const;
    bool operator > ( const Decimal& d) const;
    bool operator <= ( const Decimal& d) const;
    bool operator >= ( const Decimal& d) const;

    friend Decimal operator + ( const Decimal& d1, const Decimal& d2);
    friend Decimal operator - ( const Decimal& d1, const Decimal& d2);
    friend Decimal operator * ( const Decimal& d1, const Decimal& d2);
    friend Decimal operator / ( const Decimal& d1, const Decimal& d2);
    friend ostream& operator << (ostream& s, const  Decimal& d);
    
private:

    long long mulDec(const long long lv, unsigned char scale) const;
    int compAbs(const Decimal& d) const;
    
    long long _lv;
    unsigned char _scale;
};
#endif



