#ifndef _HASHT_H_INCLUDED_
#define _HASHT_H_INCLUDED_
///////////////////////////////////////////////////////////////////////////////
//                                                         
// HashT.h
// -------
// Hash template class definition and implementation
//
// Design and Implementation by Bjoern Lemke               
//
// (C)opyright 2000-2021 Bjoern Lemke
//
// TEMPLATE CLASS
//
// Class: HashT
//
// Description: Template Class for Hash Sets
//
// Status: CLEAN
//
///////////////////////////////////////////////////////////////////////////////

template<class T>
class HashT {
    
 public: 
    HashT(unsigned long long size, unsigned long long range);
    HashT(const HashT<T>& hs);
    ~HashT();
    bool isEmpty() const;
    void Empty();
    unsigned long long numEntry() const;
    unsigned long long Size() const;
    bool Insert(const T& he);
    bool Remove(const T& he);
    
    T* Find(const T& he) const;
    T* First() const;
    T* Next() const;
    T* FirstInRange(const T& he) const;
    T* NextInRange() const;

    unsigned long long getRangePos() const;
    unsigned long long getPos() const;
    bool RemovePos(unsigned long long pos);

    
    HashT<T>& operator = (const HashT<T>& s);
    
 private:

    unsigned long long _size;
    unsigned long long _range;
    T** _hashArray;
    unsigned long long _idx;
    unsigned long long _r;
};

template<class T> HashT<T>::HashT(unsigned long long size, unsigned long long range)
{
    _range = range;
    _size=size;
    _hashArray = new T*[_size];
    for ( unsigned long long i=0; i<_size; i++)
	_hashArray[i]=0;
}

template<class T> HashT<T>::HashT(const HashT& hs)
{
    _size = hs._size;
    _range = hs._range;
    _hashArray = new T*[_size];
    for ( unsigned long long i=0; i<_size; i++)
    {
	if ( hs._hashArray[i] )
	{
	    _hashArray[i] = new T();
	    *_hashArray[i] = *hs._hashArray[i];
	}
	else
	{
	    _hashArray[i] = 0;
	}
    }
}

template<class T> HashT<T>::~HashT()
{
    for ( unsigned long long i=0; i<_size; i++)
    {
	if ( _hashArray[i] )
	    delete _hashArray[i];
    }
    delete _hashArray;
}

template<class T> unsigned long long HashT<T>::numEntry() const
{
    unsigned long long numEntry=0;
    for ( unsigned long long i=0; i<_size; i++)
    {
	if ( _hashArray[i] )
	{
	    numEntry++;
	}
    }
    return numEntry;
}

template<class T> void HashT<T>::Empty()
{
    for ( unsigned long long i=0; i<_size; i++)
    {
	if ( _hashArray[i] )
	{
	    delete _hashArray[i];
	    _hashArray[i]=0;
	}
    }
}

template<class T> unsigned long long HashT<T>::Size() const
{
    return _size;
}

template<class T> bool HashT<T>::Insert(const T& he)
{
    // template class must implement getHashPos method
    unsigned long long h = he.getHashPos(_size);
    unsigned long long r = 0;
    while ( _hashArray[h] != 0 && r < _range)
    {
	if ( *_hashArray[h] == he )
	    return false;
	// cout << "Tracing hash .." << endl;
	h = ( h + 1 ) % _size;
	r++;
    }
    if ( r >= _range )
	return false;
    
    _hashArray[h] = new T(he);
    return true;

}

template<class T> bool HashT<T>::Remove(const T& he)
{
    // template class must implement getHashPos method
    unsigned long long h = he.getHashPos(_size);
    unsigned long long r = 0;
    while ( r < _range )
    {
	if ( _hashArray[h] != 0 )
	{
	    if ( *_hashArray[h] == he )
	    {
		delete _hashArray[h];
		_hashArray[h]=0;
		return true;
	    }
	}
	h = ( h + 1 ) % _size;
	r++;
    }

    return false;
}

/* RemovePos provides a direct way to remove hash entries
   The position can be retrieved via getPos or getRangePos
 */
template<class T> bool HashT<T>::RemovePos(unsigned long long pos)
{
    if ( _hashArray[pos] != 0 )
    {
	delete _hashArray[pos];
	_hashArray[pos]=0;
	return true;
    }
    return false;
}


template<class T> T* HashT<T>::Find(const T& he) const
{
    // template class must implement getHashPos method
    unsigned long long h = he.getHashPos(_size);
    unsigned long long r = 0;
    while ( _hashArray[h] != 0 && r < _range)
    {
	if ( *_hashArray[h] == he )
	    return _hashArray[h];
	h = ( h + 1 ) % _size;
	r++;
    }
    return 0;
}

template<class T> T* HashT<T>::First() const
{
    ((HashT<T>*)this)->_idx = 0;
    
    while ( _hashArray[_idx] == 0 && _idx < _size)
	((HashT<T>*)this)->_idx++;

    if ( _idx < _size )
	return _hashArray[_idx];
    else
	return 0;
}    

template<class T> T* HashT<T>::Next() const
{
    ((HashT<T>*)this)->_idx++;
    
    while ( _hashArray[_idx] == 0 && _idx < _size)
	((HashT<T>*)this)->_idx++;

    if ( _idx < _size )
	return _hashArray[_idx];
    else
	return 0;
}

template<class T> T* HashT<T>::FirstInRange(const T& he) const
{
    // template class must implement getHashPos method
    unsigned long long h = he.getHashPos(_size);
    ((HashT<T>*)this)->_idx = h;

    ((HashT<T>*)this)->_r = 0;

    unsigned long long i = (_idx + _r ) %_size;
    
    while ( _hashArray[i] == 0 && _r < _range)
    {
	((HashT<T>*)this)->_r++;
	i = (_idx + _r ) %_size;
    }

    if ( _r < _range )
	return _hashArray[i];
    else
	return 0;
    
}    

template<class T> T* HashT<T>::NextInRange() const
{
    ((HashT<T>*)this)->_r++;

    unsigned long long i = (_idx + _r ) %_size;
    
    while ( _hashArray[i] == 0 && _r < _range)
    {
	((HashT<T>*)this)->_r++;
	i = (_idx + _r ) %_size;
    }
    
    if ( _r < _range )
	return _hashArray[i];
    else
	return 0;
}

template<class T> unsigned long long HashT<T>::getRangePos() const
{
    return (_idx + _r ) %_size;
}

template<class T> unsigned long long HashT<T>::getPos() const
{
    return _idx;
}

template<class T> HashT<T>& HashT<T>::operator=(const HashT<T>& hs)
{
    Empty();
    return (*this);    
}

#endif
