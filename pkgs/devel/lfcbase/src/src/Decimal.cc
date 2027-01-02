///////////////////////////////////////////////////////////////////////////////
//                                                         
// Decimal.cc
// -------------
// Decimal implementation
//                                               
// Design and Implementation by Bjoern Lemke               
//                                                         
// (C)opyright 2000-2026 Bjoern Lemke
//
// IMPLEMENTATION MODULE
//
// Class: Decimal
// 
// Description: Decimal implementation
//
// Status: CLEAN
//
///////////////////////////////////////////////////////////////////////////////

// INCLUDES
#include "Exception.h"
#include "Decimal.h"
#include "Tokenizer.h"

#define ABS(a) ( a > 0 ? a : a * -1 )

Decimal::Decimal()
{
    _lv = 0;
    _scale=1;
}

Decimal::Decimal(const Chain& val)
{

    bool isPositive=true;

    Chain lvs;
    
    if ( val.subChain(1,1) == Chain("+"))
    {
	isPositive=true;
	lvs = val.subChain(2, val.length());
    }
    else if ( val.subChain(1,1) == Chain("-"))
    {
	isPositive=false;
	lvs = val.subChain(2, val.length());
    }
    else
    {
	isPositive=true;
	lvs = val;
    }
    
    if ( ! lvs.isDec() )
    {
	Chain msg = Chain("Invalid decimal format for <") + lvs + Chain(">");
	throw Exception(EXLOC, msg);
    }
	    
    if ( lvs.subChain(1,1) == Chain(".") )
	lvs = Chain("0") + lvs;
    
    Tokenizer tok(lvs, Chain("."));
    Chain left, right;
    tok.nextToken(left);
    tok.nextToken(right);    

    left = left.truncLeft("0");

    if ( right.length() < 2 )
	_scale = 0;
    else
	_scale = right.length() - 1; //  > 0 ? right.length() - 1 : 1;

    if ( left.length() < 2 )
    {
	right = right.truncLeft("0");
	if ( right.length() < 2 )
	{
	    right = Chain("0");
	}
    }
    	       
    // cout << "Left = " << left << endl;
    // cout << "Right = " << right << endl;
    // cout << "Scale = " << _scale << endl;
    
    _lv = Chain(left + right).asLong();

    if ( isPositive == false )
	_lv *= -1;

}

Decimal::Decimal(const long long lv, const unsigned char scale)
{
    _lv = lv;
    _scale = scale;    
}

Decimal::~Decimal()
{
}

Decimal Decimal::abs() const
{
    if ( _lv > 0 )
	return Decimal(_lv, _scale);
    else
	return Decimal(-1 * _lv, _scale);
}

bool Decimal::isPositive() const
{
    return _lv >= 0;
}

void Decimal::negate()
{
    _lv = _lv * -1;
}

Decimal Decimal::add(const Decimal& d) const
{
    long long v1 = _lv;
    long long v2 = d._lv;
    unsigned char maxScale;

    if ( _scale > d._scale )
    {
	maxScale = _scale;
	v2 = mulDec(v2, _scale - d._scale);
    }
    else if ( _scale < d._scale )
    {
	maxScale = d._scale;
	v1 = mulDec(v1, d._scale - _scale);
    }    
    else
    {
	maxScale = _scale;
    }

    long long v3 = v1 + v2;

    return Decimal(v3, maxScale); 
    
}

Decimal Decimal::sub(const Decimal& d) const
{

    long long v1 = _lv;
    long long v2 = d._lv;
    unsigned char maxScale;

    if ( _scale > d._scale )
    {
	maxScale = _scale;
	v2 = mulDec(v2, _scale - d._scale);
    }
    else if ( _scale < d._scale )
    {
	maxScale = d._scale;
	v1 = mulDec(v1, d._scale - _scale);
    }    
    else
    {
	maxScale = _scale;
    }

    long long v3 =  v1 - v2;

    return Decimal(v3, maxScale); 

}

Decimal Decimal::mul(const Decimal& d) const
{    
    return Decimal(_lv * d._lv, _scale + d._scale);    
}

Decimal Decimal::div(const Decimal& d) const
{
    if ( _lv == 0 )
    {
        return Decimal();
    }	 

    unsigned char maxScale = _scale;

    long long l1;
    long long l2;;
    
    if ( d._scale > _scale )
    {	
	maxScale = d._scale;	
	l1 = mulDec(_lv, d._scale - _scale);
	l2 = d._lv;
    }
    else if ( d._scale < _scale )
    {
	l1 = _lv;
	l2 = mulDec(d._lv, _scale - d._scale);
    }
    else
    {
	l1 = _lv;
	l2 = d._lv;
    }
	

    // for div calculation, we use absolute values

    // cout << "L1 = " << l1 << endl;
    // cout << "L2 = " << l2 << endl;
    
    unsigned char corScale=0;
    while ( ABS(l1) < ABS(l2) )
    {
	l1 = l1 * 10;
	corScale++;
    }

    while ( corScale < maxScale )
    {
	l1 = l1 * 10;
	corScale++;
    }

    // cout << "CorScale = " << corScale << endl;
    // cout << "MaxScale = " << maxScale << endl;

    // cout << "maxscale = " << maxScale << endl;
    // cout << "i1=" << i1 << " i2=" << i2 << endl;
    long long l3 =  l1 / l2;
    // cout << "i3=" << i3 << endl;
        
    return Decimal(l3, maxScale); 
}

Decimal Decimal::scaleTo(const unsigned char scale, const RoundMode mode) const
{

    // cout << "Scale=" << _scale << endl;
    // cout << "Val=" << _val << endl;
    
    Decimal scaleTarget;
    
    if ( scale == _scale )
    {
	return *this;
    }
    else if ( _lv == 0 )
    {
	scaleTarget = Decimal(0, scale);
    }
    else if ( scale > _scale )
    {
	long slv = _lv;
        unsigned char c = scale - _scale;
	while ( c )
	{
	    slv = slv * 10;
	    c--;
	}
	scaleTarget = Decimal(slv, scale);
    }
    else
    {
	unsigned char deltaScale = _scale - scale;
	
	long long roundVal = _lv / mulDec(1, deltaScale); 
	long long roundCheck =  _lv % mulDec(1, deltaScale);

	if ( deltaScale > 1 )
	    roundCheck = roundCheck / mulDec(1, deltaScale -1 );

	if ( roundCheck >= 0 )
	{
	    bool roundUp=true;
	
	    if ( mode == DOWN
		 || ( roundCheck <= 5 && mode == HALFDOWN ) 
		 || (  roundCheck < 5 && mode == HALFUP ) )
	    {
		roundUp=false;
	    }

	    if ( roundUp )
	    {				
		long long delta = 1;
		scaleTarget = Decimal(roundVal, scale) + Decimal(delta, scale);
	    }
	    else
	    {
		scaleTarget = Decimal(roundVal, scale);
	    }

	}
	else
	{
	    bool roundDown=true;
	    
	    if ( mode == UP
		 || ( roundCheck < -5 && mode == HALFUP ) 
		 || (  roundCheck >= -5 && mode == HALFDOWN ) )
	    {
		roundDown=false;
	    }	    

	    if ( roundDown )
	    {				
		long long delta = 1;
		scaleTarget = Decimal(roundVal, scale) - Decimal(delta, scale);
	    }
	    else
	    {
		scaleTarget = Decimal(roundVal, scale);
	    }
	}	
    }


    return scaleTarget;
}

long long Decimal::getLong() const
{
    return _lv;
}

unsigned char Decimal::getScale() const
{
    return _scale;
}

long long Decimal::asLong() const
{
    if ( _scale == 0 )
	return _lv;
    return _lv / mulDec(1, _scale);
}

int Decimal::asInteger() const
{
    if ( _scale == 0 )
	return (int)_lv;
    return (int)(_lv / mulDec(1, _scale));
}

short Decimal::asShort() const
{
    if ( _scale == 0 )
	return (short)_lv;
    return (short)(_lv / mulDec(1, _scale));
}

char Decimal::asChar() const
{
    if ( _scale == 0 )
	return (char)_lv;
    return (char)(_lv / mulDec(1, _scale));
}

float Decimal::asFloat() const
{
    if ( _scale == 0 )
	return (float)_lv;
    return (float)(_lv) / (float)(mulDec(1, _scale));
}

double Decimal::asDouble() const
{
    if ( _scale == 0 )
	return (double)_lv;
    return (double)(_lv) / (double)(mulDec(1, _scale));
}

Chain Decimal::toChain() const
{
    // cout << "Val=" << _lv << endl;
    // cout << "Scale=" << _scale << endl;
    // cout << "ScaleFactor=" <<  mulDec(1, _scale)<< endl;

    long long alv = _lv;
    Chain sign;
    if ( alv < 0 )
    {
	alv *= -1;
	sign = Chain("-");
    }
    
    if ( alv >= mulDec(1, _scale) )
    {
	Chain s(_lv);
	if ( _scale == 0 )
	{
	    return s.subChain(1, s.length() -1) + Chain(".0");
	}
	return s.subChain(1, s.length() - _scale -1)
	    + Chain(".")
	    + s.subChain(s.length() - _scale, s.length());
    }
    else
    {	
	Chain s(alv);
	Chain pre("0.");
	// cout << "Scale = " << _scale << endl;
	
	// cout << "S Len =" <<  s.length() << endl;
	
	for ( int i=0; i < _scale - ( s.length() - 1 ) ; i++ )
	    pre = pre + Chain("0");
			      
	return sign + pre + Chain(alv);
    }
}

Decimal& Decimal::operator = ( const Decimal& d)
{
    _lv = d._lv;
    _scale = d._scale;
    return (*this);
}

Decimal& Decimal::operator += ( const Decimal& d)
{
    this->add(d);
    return (*this);
}

Decimal& Decimal::operator -= ( const Decimal& d)
{
    this->add(d);
    return (*this);
}

bool Decimal::operator == ( const Decimal& d) const
{
    if ( _lv == d._lv && _scale == d._scale )
	return true;
       

    return compAbs(d) == 0;
}

bool Decimal::operator != ( const Decimal& d) const
{
    return ! ( d == *this );
}

bool Decimal::operator < ( const Decimal& d) const
{
    if (  d._lv < 0 && _lv > 0  )
        return false;

    if (  d._lv > true && _lv < 0 )
        return true;

    if (  d._lv > 0 && _lv > 0 )
	return compAbs(d) == -1;

    return compAbs(d) == -1;
}

bool Decimal::operator > ( const Decimal& d) const
{
    if (  d._lv < 0 && _lv > 0  )
        return false;

    if (  d._lv > true && _lv < 0 )
        return true;

    if (  d._lv > 0 && _lv > 0 )
	return compAbs(d) == 1;

    return compAbs(d) == 1;
}

bool Decimal::operator <= ( const Decimal& d) const
{
    
    if ( _lv == d._lv )
	return true;
    else
	return *this < d;	
}

bool Decimal::operator >= ( const Decimal& d) const
{
    if ( _lv == d._lv )
	return true;
    else
	return *this > d;
}

Decimal operator + ( const Decimal& d1, const Decimal& d2)
{
    return d1.add(d2);
}

Decimal operator - ( const Decimal& d1, const Decimal& d2)
{
    return d1.sub(d2);
}

Decimal operator * ( const Decimal& d1, const Decimal& d2)
{
    return d1.mul(d2);
}

Decimal operator / ( const Decimal& d1, const Decimal& d2)
{
    return d1.div(d2);
}

ostream& operator << (ostream& s, const  Decimal& d)
{
    cout << d.toChain();
    return s;
}

long long Decimal::mulDec(const long long lv, unsigned char scale) const
{
    if ( scale == 0 )
	return 0;
    
    long long nv = lv;
    while ( scale > 0 )
    {
	nv = nv * 10;
	scale--;
    }
    return nv;
}

int Decimal::compAbs(const Decimal& d) const
{
    long long v1 = _lv;
    if ( v1 < 0 )
	v1 = -1 * v1;

    long long v2 = d._lv;
    if ( v2 < 0 )
	v2 = -1 * v2;
    

    if ( _scale < d._scale )
    {
	unsigned char i=0;
	while ( i < d._scale - _scale )
	{
	    v1 = v1 * 10;
	    i++;
	}
	
	
	if ( v1 > v2 )
	    return 1;
	else if ( v1 < v2 )
	    return -1;
    }
    else
    {
	unsigned char i=0;
	while ( i < _scale - d._scale )
	{
	    v2 = v2 * 10;
	    i++;
	}

	// cout << "Compare " << v2 << " and " << v1 << endl;
	
	if ( v1 > v2 )
	    return 1;
	else if ( v1 < v2 )
	    return -1;
    }
    return 0;
}
