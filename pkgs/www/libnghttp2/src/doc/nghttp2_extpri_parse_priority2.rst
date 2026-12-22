
nghttp2_extpri_parse_priority2
==============================

Synopsis
--------

*#include <nghttp2/nghttp2.h>*

.. function:: int nghttp2_extpri_parse_priority2(nghttp2_extpri *dest, const nghttp2_extpri *ini, const uint8_t *value, size_t len)

    
    `nghttp2_extpri_parse_priority2` parses Priority header field value
    pointed by *value* of length *len*, and stores the result in the
    object pointed by *dest*.  Priority header field is defined in
    :rfc:`9218`.
    
    This function does not initialize the object pointed by *dest*
    before storing the result.  If any invalid value is found in ``u``
    or it is not of type integer, *ini*->urgency is assigned to
    :member:`dest->urgency <nghttp2_extpri.urgency>`.  Likewise, if
    ``i`` is not of type boolean, *ini*->inc is assigned to
    :member:`dest->inc <nghttp2_extpri.inc>`.
    
    When parsing Priority field, first initialize *\*dest* with *\*ini*.
    When calling this function multiple times (e.g., multiple Priority
    fields), keep using *dest* without initializing it in 2nd or later
    invocation of this function.  That is initialize *dest* just once,
    and keep using the same *ini*.  *dest* and *ini* must not point to
    the same object.
    
    This function returns 0 if it succeeds, or one of the following
    negative error codes:
    
    :enum:`nghttp2_error.NGHTTP2_ERR_INVALID_ARGUMENT`
        Failed to parse the header field value.
