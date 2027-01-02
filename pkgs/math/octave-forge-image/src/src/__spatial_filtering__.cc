// Copyright (C) 2008 Søren Hauberg <soren@hauberg.org>
// Copyright (C) 2013 Carnë Draug <carandraug@octave.org>
// Copyright (C) 2026 Dmitri A. Sergatskov <dasergatskov@gmail.com>
//
// This program is free software; you can redistribute it and/or modify it under
// the terms of the GNU General Public License as published by the Free Software
// Foundation; either version 3 of the License, or (at your option) any later
// version.
//
// This program is distributed in the hope that it will be useful, but WITHOUT
// ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
// FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more
// details.
//
// You should have received a copy of the GNU General Public License along with
// this program; if not, see <http://www.gnu.org/licenses/>.


#include <algorithm>

#include <octave/oct.h>
#include <octave/ov.h>

#if defined (_OPENMP)
#include <omp.h>
#endif

/**
 * Comparator for ordered filtering.
 * General template uses operator<, specialized for Complex types.
 */

template <class ET>
struct value_less
{
  static bool compare (const ET& a, const ET& b)
  {
    return a < b;
  }

  bool operator() (const ET& a, const ET& b) const
  {
    return a < b;
  }
};

// Specialization for Complex: compare by squared magnitude.
template <>
struct value_less<Complex>
{
  static bool compare (const Complex& a, const Complex& b)
  {
    const double anorm2 = a.real () * a.real () + a.imag () * a.imag ();
    const double bnorm2 = b.real () * b.real () + b.imag () * b.imag ();
    return anorm2 < bnorm2;
  }

  bool operator() (const Complex& a, const Complex& b) const
  {
    return compare (a, b);
  }
};

// Specialization for FloatComplex: compare by squared magnitude.
template <>
struct value_less<FloatComplex>
{
  static bool compare (const FloatComplex& a, const FloatComplex& b)
  {
    const float anorm2 = a.real () * a.real () + a.imag () * a.imag ();
    const float bnorm2 = b.real () * b.real () + b.imag () * b.imag ();
    return anorm2 < bnorm2;
  }

  bool operator() (const FloatComplex& a, const FloatComplex& b) const
  {
    return compare (a, b);
  }
};

/**
 * Filter functions for ordered filtering.
 */

// Select nth smallest element (0-indexed).
// Uses std::nth_element for O(n) average performance.
// Special cases for min/max use std::min_element/std::max_element.
template <class ET, class ET_OUT>
ET_OUT selnth (ET* vals, octave_idx_type len, int nth)
{
  // Special case for min: O(n) single pass
  if (nth == 0)
    return static_cast<ET_OUT> (
      *std::min_element (vals, vals + len, value_less<ET> ()));

  // Special case for max: O(n) single pass
  if (nth == len - 1)
    return static_cast<ET_OUT> (
      *std::max_element (vals, vals + len, value_less<ET> ()));

  // General case: use std::nth_element
  std::nth_element (vals, vals + nth, vals + len, value_less<ET> ());

  return static_cast<ET_OUT> (vals[nth]);
}

// Fused gather + min for direct computation without temporary storage.
// Used in 2D fast path when heights are all zero.
template <class ET, class ET_OUT>
inline ET_OUT
min_filt_gather (const ET* base,
                 const octave_idx_type* offsets,
                 octave_idx_type len)
{
  ET_OUT min_val = static_cast<ET_OUT> (base[offsets[0]]);
  for (octave_idx_type i = 1; i < len; i++)
    {
      ET_OUT val = static_cast<ET_OUT> (base[offsets[i]]);
      if (value_less<ET_OUT>::compare (val, min_val))
        min_val = val;
    }
  return min_val;
}

// Fused gather + min with heights.
template <class ET, class ET_OUT>
inline ET_OUT
min_filt_gather_h (const ET* base,
                   const octave_idx_type* offsets,
                   const ET* heights,
                   octave_idx_type len)
{
  ET_OUT min_val = static_cast<ET_OUT> (base[offsets[0]] + heights[0]);
  for (octave_idx_type i = 1; i < len; i++)
    {
      ET_OUT val = static_cast<ET_OUT> (base[offsets[i]] + heights[i]);
      if (value_less<ET_OUT>::compare (val, min_val))
        min_val = val;
    }
  return min_val;
}

// Fused gather + max for direct computation without temporary storage.
template <class ET, class ET_OUT>
inline ET_OUT
max_filt_gather (const ET* base,
                 const octave_idx_type* offsets,
                 octave_idx_type len)
{
  ET_OUT max_val = static_cast<ET_OUT> (base[offsets[0]]);
  for (octave_idx_type i = 1; i < len; i++)
    {
      ET_OUT val = static_cast<ET_OUT> (base[offsets[i]]);
      if (value_less<ET_OUT>::compare (max_val, val))
        max_val = val;
    }
  return max_val;
}

// Fused gather + max with heights.
template <class ET, class ET_OUT>
inline ET_OUT
max_filt_gather_h (const ET* base,
                   const octave_idx_type* offsets,
                   const ET* heights,
                   octave_idx_type len)
{
  ET_OUT max_val = static_cast<ET_OUT> (base[offsets[0]] + heights[0]);
  for (octave_idx_type i = 1; i < len; i++)
    {
      ET_OUT val = static_cast<ET_OUT> (base[offsets[i]] + heights[i]);
      if (value_less<ET_OUT>::compare (max_val, val))
        max_val = val;
    }
  return max_val;
}

// Standard min filter on pre-gathered values.
template <class ET, class ET_OUT>
ET_OUT min_filt (ET* vals, octave_idx_type len, int)
{
  return static_cast<ET_OUT> (
    *std::min_element (vals, vals + len, value_less<ET> ()));
}

// Standard max filter on pre-gathered values.
template <class ET, class ET_OUT>
ET_OUT max_filt (ET* vals, octave_idx_type len, int)
{
  return static_cast<ET_OUT> (
    *std::max_element (vals, vals + len, value_less<ET> ()));
}

/**
 * Filter functions for median filtering.
 */

// Average two values for even-length median.
// Matches medfilt2 behavior: a./2 + b./2  (avoids overflow on integers).
template <class ET_OUT>
inline ET_OUT
median_avg (const ET_OUT& a, const ET_OUT& b)
{
  return a / ET_OUT (2) + b / ET_OUT (2);
}

template <>
inline double
median_avg<double> (const double& a, const double& b)
{
  return a / 2.0 + b / 2.0;
}

template <>
inline float
median_avg<float> (const float& a, const float& b)
{
  return a / 2.0f + b / 2.0f;
}

// Median filter on pre-gathered values.
// Odd length: exact middle element.
// Even length: average of two middle elements (split division).
template <class ET, class ET_OUT>
ET_OUT median_filt (ET* vals, octave_idx_type len, int)
{
  const octave_idx_type mid_hi = len / 2;

  // Odd number of samples: exact median
  if ((len & 1) != 0)
    {
      if (mid_hi == 0)
        return static_cast<ET_OUT> (vals[0]);

      std::nth_element (vals, vals + mid_hi, vals + len, value_less<ET> ());
      return static_cast<ET_OUT> (vals[mid_hi]);
    }

  // Even number of samples:
  // upper median is vals[mid_hi] after nth_element,
  // lower median is max(vals[0:mid_hi-1]).
  std::nth_element (vals, vals + mid_hi, vals + len, value_less<ET> ());

  const ET hi = vals[mid_hi];
  const ET lo = *std::max_element (vals, vals + mid_hi, value_less<ET> ());

  return median_avg<ET_OUT> (static_cast<ET_OUT> (lo),
                             static_cast<ET_OUT> (hi));
}

/**
 * Filter functions for standard deviation filters.
 */

template <class ET>
inline ET square (const ET a)
{
  return a * a;
}

template <class ET, class ET_OUT>
ET_OUT std_filt (ET* vals, octave_idx_type len, int norm)
{
  ET_OUT mean = 0;
  for (octave_idx_type i = 0; i < len; i++)
    mean += static_cast<ET_OUT> (vals[i]);
  mean /= static_cast<ET_OUT> (len);

  ET_OUT var = 0;
  for (octave_idx_type i = 0; i < len; i++)
    var += square (static_cast<ET_OUT> (vals[i]) - mean);

  var /= static_cast<ET_OUT> (norm);
  return std::sqrt (var);
}

/**
 * Functions for the entropy filter.
 */

template <class ET>
void get_entropy_info (ET& add, int& nbins) {}

#define ENTROPY_INFO(TYPE, ADD, NBINS) \
  template <> \
  void get_entropy_info<TYPE> (TYPE& add, int& nbins) \
  { \
    add = ADD; \
    if (nbins <= 0) \
      nbins = NBINS; \
  }

ENTROPY_INFO (bool, 0, 2)
ENTROPY_INFO (octave_int8, 128, 256)
ENTROPY_INFO (octave_uint8, 0, 256)

#undef ENTROPY_INFO

template <class ET, class ET_OUT>
ET_OUT entropy_filt (ET* vals, octave_idx_type len, int nbins)
{
  ET add;
  get_entropy_info<ET> (add, nbins);

  OCTAVE_LOCAL_BUFFER (double, hist, nbins);
  std::fill_n (hist, nbins, 0.0);

  for (octave_idx_type i = 0; i < len; i++)
    hist[static_cast<int> (vals[i] + add)]++;

  const double len_inv = 1.0 / static_cast<double> (len);
  for (int i = 0; i < nbins; i++)
    hist[i] *= len_inv;

  double entropy = 0;
  for (int i = 0; i < nbins; i++)
    {
      const double p = hist[i];
      if (p > 0)
        entropy -= p * std::log2 (p);
    }

  return static_cast<ET_OUT> (entropy);
}

/**
 * The function for the range filter.
 */

template <class ET, class ET_OUT>
ET_OUT range_filt (ET* vals, octave_idx_type len, int)
{
  auto result = std::minmax_element (vals, vals + len, value_less<ET> ());
  return static_cast<ET_OUT> (*result.second)
         - static_cast<ET_OUT> (*result.first);
}


/**
 * Filtering mode enumeration for 2D fast path.
 */
enum filter_mode
{
  FILTER_MIN,
  FILTER_MAX,
  FILTER_NTH,
  FILTER_OTHER
};

/**
 * The general function for doing the filtering.
 */

template <class MT, class ET, class MTout, class ETout>
octave_value
do_filtering (const MT& in,
              const boolNDArray& se,
              ETout (*filter_function) (ET*, octave_idx_type, int),
              const MT& S,
              int arg4,
              filter_mode mode = FILTER_OTHER)
{
  typedef typename MT::element_type Pin;

  const octave_idx_type ndims = in.ndims ();
  const octave_idx_type se_nnz = se.nnz ();
  const dim_vector se_size = se.dims ().redim (ndims);
  const dim_vector in_size = in.dims ();

  // Create output matrix dimensions
  dim_vector out_size (in_size);
  for (octave_idx_type i = 0; i < ndims; i++)
    out_size(i) = in_size(i) - se_size(i) + 1;

  MTout out (out_size);

  // Precompute linear strides for input array
  OCTAVE_LOCAL_BUFFER (octave_idx_type, in_strides, ndims);
  if (ndims > 0)
    in_strides[0] = 1;
  for (octave_idx_type i = 1; i < ndims; i++)
    in_strides[i] = in_strides[i - 1] * in_size(i - 1);

  // Precompute linear offsets for SE elements and extract heights
  OCTAVE_LOCAL_BUFFER (octave_idx_type, se_offsets, se_nnz);
  OCTAVE_LOCAL_BUFFER (Pin, heights, se_nnz);

  Array<octave_idx_type> se_sub (dim_vector (ndims, 1), 0);
  octave_idx_type* se_sub_vec = se_sub.fortran_vec ();

  // Check if all heights are zero (common case with true(n,n))
  bool all_heights_zero = true;

  octave_idx_type found = 0;
  const octave_idx_type se_numel = se.numel ();

  for (octave_idx_type i = 0; i < se_numel; i++)
    {
      if (se(se_sub))
        {
          octave_idx_type offset = 0;
          for (octave_idx_type d = 0; d < ndims; d++)
            offset += se_sub_vec[d] * in_strides[d];

          se_offsets[found] = offset;
          heights[found] = S(se_sub);
          if (heights[found] != Pin (0))
            all_heights_zero = false;
          found++;
        }
      boolNDArray::increment_index (se_sub, se_size);
    }

  // Raw pointers for fast access
  const Pin* in_ptr = in.data ();
  ETout* out_ptr = out.fortran_vec ();
  const octave_idx_type* offsets_ptr = se_offsets;

  // --- FAST PATH FOR 2D IMAGES ---
  if (ndims == 2)
    {
      const octave_idx_type out_rows = out_size(0);
      const octave_idx_type out_cols = out_size(1);
      const octave_idx_type in_rows = in_size(0);

#if defined (_OPENMP)
      // Auto-tune thread count based on workload
      const octave_idx_type total_ops = out_rows * out_cols * se_nnz;
      const int sys_max_threads = omp_get_max_threads ();
      int use_threads = 1;

      if (total_ops > 65536)
        {
          use_threads = static_cast<int> (total_ops / 65536) + 1;
          if (use_threads > sys_max_threads)
            use_threads = sys_max_threads;
        }

      #pragma omp parallel num_threads(use_threads)
#endif
      {
        // Thread-local buffer for values (only needed for non-fused paths)
        OCTAVE_LOCAL_BUFFER (Pin, values, se_nnz);

#if defined (_OPENMP)
        #pragma omp for schedule(static)
#endif
        for (octave_idx_type c = 0; c < out_cols; c++)
          {
            ETout* out_col = out_ptr + c * out_rows;
            const Pin* in_col = in_ptr + c * in_rows;

            for (octave_idx_type r = 0; r < out_rows; r++)
              {
                const Pin* pixel_base = in_col + r;

                // Use fused gather+filter for min/max when possible
                if (mode == FILTER_MIN && all_heights_zero)
                  {
                    out_col[r] = min_filt_gather<Pin, ETout> (
                      pixel_base, offsets_ptr, se_nnz);
                  }
                else if (mode == FILTER_MIN)
                  {
                    out_col[r] = min_filt_gather_h<Pin, ETout> (
                      pixel_base, offsets_ptr, heights, se_nnz);
                  }
                else if (mode == FILTER_MAX && all_heights_zero)
                  {
                    out_col[r] = max_filt_gather<Pin, ETout> (
                      pixel_base, offsets_ptr, se_nnz);
                  }
                else if (mode == FILTER_MAX)
                  {
                    out_col[r] = max_filt_gather_h<Pin, ETout> (
                      pixel_base, offsets_ptr, heights, se_nnz);
                  }
                else
                  {
                    // General case: gather then filter
                    if (all_heights_zero)
                      {
#if defined (_OPENMP)
                        #pragma omp simd
#endif
                        for (octave_idx_type k = 0; k < se_nnz; k++)
                          values[k] = pixel_base[offsets_ptr[k]];
                      }
                    else
                      {
                        for (octave_idx_type k = 0; k < se_nnz; k++)
                          values[k] = pixel_base[offsets_ptr[k]] + heights[k];
                      }

                    out_col[r] = filter_function (values, se_nnz, arg4);
                  }
              }
          }
      }
    }
  else
    {
      // --- GENERIC N-D PATH ---
      OCTAVE_LOCAL_BUFFER (Pin, values, se_nnz);

      Array<octave_idx_type> out_sub (dim_vector (ndims, 1), 0);
      octave_idx_type* out_sub_vec = out_sub.fortran_vec ();
      const octave_idx_type out_numel = out.numel ();

      for (octave_idx_type out_ind = 0; out_ind < out_numel; out_ind++)
        {
          // Compute base linear index in input array
          octave_idx_type in_base = 0;
          for (octave_idx_type d = 0; d < ndims; d++)
            in_base += out_sub_vec[d] * in_strides[d];

          // Gather neighborhood values
          if (all_heights_zero)
            {
              for (octave_idx_type k = 0; k < se_nnz; k++)
                values[k] = in_ptr[in_base + offsets_ptr[k]];
            }
          else
            {
              for (octave_idx_type k = 0; k < se_nnz; k++)
                values[k] = in_ptr[in_base + offsets_ptr[k]] + heights[k];
            }

          out_ptr[out_ind] = filter_function (values, se_nnz, arg4);

          boolNDArray::increment_index (out_sub, out_size);
          OCTAVE_QUIT;
        }
    }

  return octave_value (out);
}

DEFUN_DLD(__spatial_filtering__, args, , "\
-*- texinfo -*-\n\
@deftypefn {Loadable Function} __spatial_filtering__(@var{A}, @var{domain},\n\
@var{method}, @var{S}, @var{arg})\n\
\n\
Implementation of two-dimensional spatial filtering. In general this function\n\
should NOT be used -- user interfaces are available in other functions.\n\
The function computes local characteristics of the image @var{A} in the domain\n\
@var{domain}. The following values of @var{method} are supported.\n\
\n\
@table @asis\n\
@item @qcode{\"ordered\"}\n\
Perform ordered filtering. The output in a pixel is the @math{n}th value of a\n\
sorted list containing the elements of the neighbourhood. The value of @math{n}\n\
is given in the @var{arg} argument. The corresponding user interface is available\n\
in @code{ordfilt2} and @code{ordfiltn}.\n\
\n\
@item @qcode{\"std\"}\n\
Compute the local standard deviation. The corresponding user interface is available\n\
in @code{stdfilt}.\n\
\n\
@item @qcode{\"entropy\"}\n\
Compute the local entropy. The corresponding user interface is available\n\
in @code{entropyfilt}.\n\
\n\
@item @qcode{\"median\"}\n\
Compute the local median. The corresponding user interface is available\n\
in @code{medfilt2}.\n\
\n\
@item @qcode{\"range\"}\n\
Compute the local range of the data. The corresponding user interface is\n\
available in @code{rangefilt}.\n\
\n\
@end table\n\
@seealso{ordfilt2}\n\
@end deftypefn\n\
")
{
  octave_value_list retval;
  const octave_idx_type nargin = args.length ();
  if (nargin < 4)
    print_usage ();

  const octave_value A (args(0));
  const octave_value S (args(3));

  const boolNDArray domain = args(1).bool_array_value ();

  const octave_idx_type len = domain.nnz ();

  // Compute a common dimensionality so that e.g. a 10x10x3 image
  // can be filtered with a 3x3 domain (treated as 3x3x1).
  const dim_vector a_dims0 = A.dims ();
  const dim_vector d_dims0 = domain.dims ();
  const dim_vector s_dims0 = S.dims ();

  const octave_idx_type nd
    = std::max ({a_dims0.ndims (), d_dims0.ndims (), s_dims0.ndims ()});

  const dim_vector a_dims = a_dims0.redim (nd);
  const dim_vector d_dims = d_dims0.redim (nd);
  const dim_vector s_dims = s_dims0.redim (nd);

  for (octave_idx_type i = 0; i < nd; i++)
    {
      if (d_dims(i) != s_dims(i))
        error ("__spatial_filtering__: DOMAIN and S must have same size");

      if (a_dims(i) < d_dims(i))
        error ("__spatial_filtering__: DOMAIN cannot be larger than A");
    }

  int arg4 = (nargin == 4) ? 0 : args(4).int_value ();

  const std::string method = args(2).string_value ();

  #define GENERAL_ACTION(MT, FUN, ET, MT_OUT, ET_OUT, FILTER_FUN, MODE) \
    retval = do_filtering<MT, ET, MT_OUT, ET_OUT> (A.FUN (), domain, \
                                                   FILTER_FUN<ET, ET_OUT>, \
                                                   S.FUN (), arg4, MODE)

  if (method == "ordered")
    {
      // Handle input
      arg4 -= 1; // convert arg to zero-based index
      if (arg4 > len - 1)
        {
          warning ("__spatial_filtering__: nth should be less than number of "
                   "non-zero values in domain setting nth to largest "
                   "possible value");
          arg4 = len - 1;
        }
      if (arg4 < 0)
        {
          warning ("__spatial_filtering__: nth should be non-negative, "
                   "setting to 1");
          arg4 = 0;
        }

      // Determine filter mode for optimization
      filter_mode mode = FILTER_NTH;
      if (arg4 == 0)
        mode = FILTER_MIN;
      else if (arg4 == len - 1)
        mode = FILTER_MAX;

      #define ACTION(MT, FUN, ET) \
        do { \
          if (mode == FILTER_MIN) \
            GENERAL_ACTION (MT, FUN, ET, MT, ET, min_filt, FILTER_MIN); \
          else if (mode == FILTER_MAX) \
            GENERAL_ACTION (MT, FUN, ET, MT, ET, max_filt, FILTER_MAX); \
          else \
            GENERAL_ACTION (MT, FUN, ET, MT, ET, selnth, FILTER_NTH); \
        } while (0)

      if (A.is_int8_type ())
        ACTION (int8NDArray, int8_array_value, octave_int8);
      else if (A.is_int16_type ())
        ACTION (int16NDArray, int16_array_value, octave_int16);
      else if (A.is_int32_type ())
        ACTION (int32NDArray, int32_array_value, octave_int32);
      else if (A.is_int64_type ())
        ACTION (int64NDArray, int64_array_value, octave_int64);
      else if (A.is_uint8_type ())
        ACTION (uint8NDArray, uint8_array_value, octave_uint8);
      else if (A.is_uint16_type ())
        ACTION (uint16NDArray, uint16_array_value, octave_uint16);
      else if (A.is_uint32_type ())
        ACTION (uint32NDArray, uint32_array_value, octave_uint32);
      else if (A.is_uint64_type ())
        ACTION (uint64NDArray, uint64_array_value, octave_uint64);
      else if (A.islogical ())
        ACTION (boolNDArray, bool_array_value, bool);
      else if (A.isreal ())
        {
          if (A.is_single_type ())
            ACTION (FloatNDArray, float_array_value, float);
          else
            ACTION (NDArray, array_value, double);
        }
      else if (A.iscomplex ())
        {
          if (A.is_single_type ())
            ACTION (FloatComplexNDArray, float_complex_array_value,
                    FloatComplex);
          else
            ACTION (ComplexNDArray, complex_array_value, Complex);
        }
      else
        error ("__spatial_filtering__: A should be real, complex, or integer");

      #undef ACTION
    }
  else if (method == "range")
    {

      #define ACTION(MT, FUN, ET) \
        GENERAL_ACTION (MT, FUN, ET, MT, ET, range_filt, FILTER_OTHER)

      if (A.is_int8_type ())
        ACTION (int8NDArray, int8_array_value, octave_int8);
      else if (A.is_int16_type ())
        ACTION (int16NDArray, int16_array_value, octave_int16);
      else if (A.is_int32_type ())
        ACTION (int32NDArray, int32_array_value, octave_int32);
      else if (A.is_int64_type ())
        ACTION (int64NDArray, int64_array_value, octave_int64);
      else if (A.is_uint8_type ())
        ACTION (uint8NDArray, uint8_array_value, octave_uint8);
      else if (A.is_uint16_type ())
        ACTION (uint16NDArray, uint16_array_value, octave_uint16);
      else if (A.is_uint32_type ())
        ACTION (uint32NDArray, uint32_array_value, octave_uint32);
      else if (A.is_uint64_type ())
        ACTION (uint64NDArray, uint64_array_value, octave_uint64);
      else if (A.islogical ())
        ACTION (boolNDArray, bool_array_value, bool);
      else if (A.isreal ())
        {
          if (A.is_single_type ())
            ACTION (FloatNDArray, float_array_value, float);
          else
            ACTION (NDArray, array_value, double);
        }
      else if (A.iscomplex ())
        {
          if (A.is_single_type ())
            ACTION (FloatComplexNDArray, float_complex_array_value,
                    FloatComplex);
          else
            ACTION (ComplexNDArray, complex_array_value, Complex);
        }
      else
        error ("__spatial_filtering__: A should be real, complex, or integer");

      #undef ACTION
    }
  else if (method == "median")
    {

      #define ACTION(MT, FUN, ET) \
        GENERAL_ACTION (MT, FUN, ET, MT, ET, median_filt, FILTER_OTHER)

      if (A.is_int8_type ())
        ACTION (int8NDArray, int8_array_value, octave_int8);
      else if (A.is_int16_type ())
        ACTION (int16NDArray, int16_array_value, octave_int16);
      else if (A.is_int32_type ())
        ACTION (int32NDArray, int32_array_value, octave_int32);
      else if (A.is_int64_type ())
        ACTION (int64NDArray, int64_array_value, octave_int64);
      else if (A.is_uint8_type ())
        ACTION (uint8NDArray, uint8_array_value, octave_uint8);
      else if (A.is_uint16_type ())
        ACTION (uint16NDArray, uint16_array_value, octave_uint16);
      else if (A.is_uint32_type ())
        ACTION (uint32NDArray, uint32_array_value, octave_uint32);
      else if (A.is_uint64_type ())
        ACTION (uint64NDArray, uint64_array_value, octave_uint64);
      else if (A.islogical ())
        ACTION (boolNDArray, bool_array_value, bool);
      else if (A.isreal ())
        {
          if (A.is_single_type ())
            ACTION (FloatNDArray, float_array_value, float);
          else
            ACTION (NDArray, array_value, double);
        }
      else
        error ("__spatial_filtering__: A should be real, logical, or integer");

      #undef ACTION
    }
  else if (method == "std")
    {
      // Compute normalisation factor
      if (arg4 == 0)
        arg4 = len - 1; // unbiased
      else
        arg4 = len; // max. likelihood

      #define ACTION(MT, FUN, ET) \
        GENERAL_ACTION (MT, FUN, ET, NDArray, double, std_filt, FILTER_OTHER)

      if (A.is_int8_type ())
        ACTION (int8NDArray, int8_array_value, octave_int8);
      else if (A.is_int16_type ())
        ACTION (int16NDArray, int16_array_value, octave_int16);
      else if (A.is_int32_type ())
        ACTION (int32NDArray, int32_array_value, octave_int32);
      else if (A.is_int64_type ())
        ACTION (int64NDArray, int64_array_value, octave_int64);
      else if (A.is_uint8_type ())
        ACTION (uint8NDArray, uint8_array_value, octave_uint8);
      else if (A.is_uint16_type ())
        ACTION (uint16NDArray, uint16_array_value, octave_uint16);
      else if (A.is_uint32_type ())
        ACTION (uint32NDArray, uint32_array_value, octave_uint32);
      else if (A.is_uint64_type ())
        ACTION (uint64NDArray, uint64_array_value, octave_uint64);
      else if (A.islogical ())
        ACTION (boolNDArray, bool_array_value, bool);
      else if (A.is_real_matrix ())
        {
          if (A.is_single_type ())
            ACTION (FloatNDArray, float_array_value, float);
          else
            ACTION (NDArray, array_value, double);
        }
      else
        error ("__spatial_filtering__: A should be real or logical");

      #undef ACTION
    }
  else if (method == "entropy")
    {

      #define ACTION(MT, FUN, ET) \
        GENERAL_ACTION (MT, FUN, ET, NDArray, double, entropy_filt, FILTER_OTHER)

      if (A.islogical ())
        ACTION (boolNDArray, bool_array_value, bool);
      else if (A.is_uint8_type ())
        ACTION (uint8NDArray, uint8_array_value, octave_uint8);
      else
        error ("__spatial_filtering__: A should be logical or uint8");

      #undef ACTION
    }
  else
    error ("__spatial_filtering__: unknown method '%s'.", method.c_str ());

  return retval;
}

/*
%!error <DOMAIN and S must have same size>
%!  __spatial_filtering__ (ones (10), ones (3), "std", ones (10), 0)
%!error <DOMAIN and S must have same size>
%!  __spatial_filtering__ (ones (10), ones (3), "std", ones (3, 3, 3), 0)
%!error <DOMAIN and S must have same size>
%!  __spatial_filtering__ (ones (10), ones (3), "std", ones (1, 9), 0)

%!shared a, domain, s, out
%! a = [ 82    2   97   43   79   43   41   65   51   11
%!       60   65   21   56   94   77   36   38   75   39
%!       32   68   78    1   16   75   76   90   81   56
%!       43   90   82   41   36    1   87   19   18   63
%!       63   64    2   48   18   43   38   25   22   99
%!       12   46   90   79    3   92   39   79   10   22
%!       38   98   11   10   40   90   88   38    4   76
%!       54   37    9    4   33   98   36   47   53   57
%!       38   76   82   50   14   74   64   99    7   33
%!       88   96   41   62   84   89   97   23   41    3];
%!
%! domain = ones  (3);
%! s      = zeros (3);
%!
%! out = [  2    1    1    1   16   36   36   11
%!         21    1    1    1    1    1   18   18
%!          2    1    1    1    1    1   18   18
%!          2    2    2    1    1    1   10   10
%!          2    2    2    3    3   25    4    4
%!          9    4    3    3    3   36    4    4
%!          9    4    4    4   14   36    4    4
%!          9    4    4    4   14   23    7    3];
%!assert (__spatial_filtering__ (a, domain, "ordered", s, 1), out);
%!
%! out = [ 97   97   97   94   94   90   90   90
%!         90   90   94   94   94   90   90   90
%!         90   90   82   75   87   90   90   99
%!         90   90   90   92   92   92   87   99
%!         98   98   90   92   92   92   88   99
%!         98   98   90   98   98   98   88   79
%!         98   98   82   98   98   99   99   99
%!         96   96   84   98   98   99   99   99];
%!assert (__spatial_filtering__ (a, domain, "ordered", s, nnz (domain)), out);
%!
%! out = [ 60   43   43   43   43   43   51   51
%!         60   56   36   36   36   38   38   39
%!         63   48   18   18   36   38   25   25
%!         46   48   36   36   36   38   22   22
%!         38   46   11   40   39   39   25   22
%!         37   11   10   33   39   47   38   38
%!         38   11   11   33   40   64   38   38
%!         41   41   33   50   64   64   41   33];
%!assert (__spatial_filtering__ (a, domain, "ordered", s, 4), out);
%!
%! out = [ 31.223   33.788   35.561   31.011   26.096   20.630   20.403   24.712
%!         23.428   29.613   32.376   34.002   33.593   32.470   29.605   26.333
%!         27.834   32.890   29.903   24.207   30.083   32.497   31.898   32.600
%!         32.027   28.995   33.530   31.002   32.241   32.004   27.501   32.070
%!         34.682   36.030   33.046   33.745   32.509   27.352   28.607   34.180
%!         32.709   37.690   32.992   40.036   34.456   26.656   27.685   26.863
%!         30.971   36.227   25.775   34.873   29.917   25.269   32.292   30.410
%!         29.135   31.626   30.056   33.594   30.814   28.853   30.917   29.120];
%!assert (__spatial_filtering__ (a, domain, "std", s), out, 0.001);
%!
%! out = [ 95   96   96   93   78   54   54   79
%!         69   89   93   93   93   89   72   72
%!         88   89   81   74   86   89   72   81
%!         88   88   88   91   91   91   77   89
%!         96   96   88   89   89   67   84   95
%!         89   94   87   95   95   62   84   75
%!         89   94   78   94   84   63   95   95
%!         87   92   80   94   84   76   92   96];
%!assert (__spatial_filtering__ (a, domain, "range", s), out);
%!
%! domain = [ 1 1 0
%!            0 1 1
%!            0 1 0];
%!
%! out = [  2    2    1   16   36   36   38   39
%!         60    1    1   16    1   36   19   18
%!         32    2    1    1    1   19   18   18
%!          2    2   18    3    1    1   19   10
%!         46    2    2    3   18   38   10    4
%!         11    9    4    3    3   36    4    4
%!          9    4    4   10   36   36   38    4
%!         37    9    4    4   33   36    7    7];
%!assert (__spatial_filtering__ (a, domain, "ordered", s, 1), out);
%!
%! out = [ 82   97   97   94   79   76   90   81
%!         90   82   56   94   94   90   90   81
%!         90   82   78   36   87   87   90   90
%!         90   90   82   43   92   87   87   99
%!         98   90   79   92   92   88   79   25
%!         98   90   90   90   98   92   79   79
%!         98   98   50   98   98   90   99   57
%!         96   82   62   84   98   99   99   53];
%!assert (__spatial_filtering__ (a, domain, "ordered", s, nnz (domain)), out);
%!
%! out = [ 68   78   94   79   77   43   75   75
%!         78   78   41   75   77   87   81   75
%!         82   78   48   18   75   76   76   81
%!         64   90   79   41   43   39   79   22
%!         90   79   48   48   90   79   38   22
%!         46   46   79   79   92   88   47   76
%!         76   82   33   40   90   88   88   53
%!         82   50   50   74   89   98   47   47];
%!assert (__spatial_filtering__ (a, domain, "ordered", s, 4), out);
%!
%! out = [ 34.2389   39.2772   39.6699   31.6812   20.7364   16.5439   22.2419   17.2395
%!         11.9248   36.3084   21.6217   30.8350   36.4047   21.6726   30.9144   26.1017
%!         22.2980   33.2746   27.5808   14.5017   36.8890   29.0259   34.6020   33.2521
%!         32.2490   37.9579   26.9685   17.1959   32.5346   31.3847   33.5976   36.8280
%!         21.3354   40.1833   34.0044   33.9882   32.9894   24.1102   25.6613    9.0995
%!         35.4641   35.3794   39.0871   35.4753   39.9775   28.7193   26.7451   35.6553
%!         35.2179   45.3398   19.3210   35.2987   28.4042   24.0832   26.8421   25.0539
%!         23.4307   26.2812   26.3287   35.6959   25.2646   28.1016   34.9829   17.9221];
%!assert (__spatial_filtering__ (a, domain, "std", s), out, 0.001);
%!
%! out = [ 80   95   96   78   43   40   52   42
%!         30   81   55   78   93   54   71   63
%!         58   80   77   35   86   68   72   72
%!         88   88   64   40   91   86   68   89
%!         52   88   77   89   74   50   69   21
%!         87   81   86   87   95   56   75   75
%!         89   94   46   88   62   54   61   53
%!         59   73   58   80   65   63   92   46];
%!assert (__spatial_filtering__ (a, domain, "range", s), out);
%!
%! s = [  1  -3   4
%!        6  -7   2
%!       -1   3  -5];
%!
%! out = [ -1    3    4   19   38   29   31   41
%!         61    3   -6    9    4   33   22   21
%!         33    5   -2    2   -6   21   12   11
%!          4   -5   20    6   -2    2   16   13
%!         39   -1    3   -4   19   32   12    3
%!         13    4    3    0    4   36    6   -3
%!         11    2   -3   11   38   29   35    1
%!         34    6    1    5   34   33    9    0];
%!assert (__spatial_filtering__ (a, domain, "ordered", s, 1), out);
%!
%! out = [  83    94    98    87    80    79    93    84
%!          93    85    53    91    95    92    83    74
%!          84    75    79    29    89    80    87    91
%!          87    93    83    45    95    84    88   101
%!         101    83    72    94    93    91    72    26
%!          91    87    91    92   101    93    76    80
%!          95    99    53   100    91    91   102    59
%!          99    75    65    87    95   101    92    50];
%!assert (__spatial_filtering__ (a, domain, "ordered", s, nnz (domain)), out);
%!
%! out = [  71    81    96    79    78    44    77    68
%!          80    71    44    77    78    90    83    72
%!          83    75    51    21    72    76    77    78
%!          57    91    82    42    40    42    82    20
%!          92    81    45    49    85    81    41    24
%!          43    47    76    80    90    81    50    78
%!          79    85    35    37    87    85    89    46
%!          84    52    43    76    92   100    44    48];
%!assert (__spatial_filtering__ (a, domain, "ordered", s, 4), out);
%!
%! out = [ 34.903   40.206   39.885   28.627   20.620   19.248   25.209   17.111
%!         14.536   35.865   23.221   32.230   34.903   23.923   28.879   22.621
%!         20.635   30.113   29.351   11.610   38.863   25.936   34.608   34.482
%!         29.811   40.998   28.279   17.897   34.666   29.978   36.150   38.213
%!         25.066   39.240   30.013   37.300   31.856   27.428   22.884   10.281
%!         31.890   34.761   39.645   37.526   39.336   27.031   25.648   39.285
%!         35.017   47.776   22.764   35.912   25.460   25.636   29.861   24.566
%!         25.213   25.000   26.391   38.451   24.631   31.305   31.118   20.611];
%!assert (__spatial_filtering__ (a, domain, "std", s), out, 0.001);
%!
%! out = [ 84   91   94   68   42   50   62   43
%!         32   82   59   82   91   59   61   53
%!         51   70   81   27   95   59   75   80
%!         83   98   63   39   97   82   72   88
%!         62   84   69   98   74   59   60   23
%!         78   83   88   92   97   57   70   83
%!         84   97   56   89   53   62   67   58
%!         65   69   64   82   61   68   83   50];
%!assert (__spatial_filtering__ (a, domain, "range", s), out);
*/
