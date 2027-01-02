## Copyright (C) 2014 Benjamin Eltzner <b.eltzner@gmx.de>
## Copyright (C) 2026 The Octave Project Developers
##
## This program is free software; you can redistribute it and/or modify it under
## the terms of the GNU General Public License as published by the Free Software
## Foundation; either version 3 of the License, or (at your option) any later
## version.
##
## This program is distributed in the hope that it will be useful, but WITHOUT
## ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
## FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more
## details.
##
## You should have received a copy of the GNU General Public License along with
## this program; if not, see <http://www.gnu.org/licenses/>.

## -*- texinfo -*-
## @deftypefn  {} {@var{result} =} normxcorr2 (@var{template}, @var{img})
## @deftypefnx {} {@var{result} =} normxcorr2 (@var{template}, @var{img}, @var{use_fft})
## Compute the normalized cross-correlation of @var{template} and @var{img}.
##
## Both @var{template} and @var{img} must be real, grayscale 2-D images
## (row and column vectors are accepted as 2-D), and @var{template} must
## not be larger than @var{img} in any dimension.
## The template mean is subtracted before correlation, so a constant
## (zero-variance) template is rejected.
##
## The result is the same size as a @qcode{"full"} 2-D convolution, that is
## @code{size (@var{img}) + size (@var{template}) - 1}.  Each value is the
## correlation coefficient for the corresponding alignment, normalized to
## the range @math{[-1, 1]}; locations where the local window is (near) flat
## are set to 0.  Values in the border region, where @var{template} only
## partially overlaps @var{img}, are defined but not physically meaningful.
##
## The optional logical argument @var{use_fft} selects the implementation.
## When true, the correlation and local sums are computed via the FFT; when
## false, they are computed in the spatial domain with @code{conv2}.  Both
## paths produce equivalent results.  If omitted, an FFT is used when the
## template has more than 500 elements.
##
## @seealso{conv2, xcorr2, fft2}
## @end deftypefn

function result = normxcorr2 (template, img, use_fft)

  if (nargin < 2)
    print_usage ();
  endif

  if (! isimage (template))
    error ("normxcorr2: first argument [template] must be an image");
  endif
  if (! isimage (img))
    error ("normxcorr2: second argument [img] must be an image");
  endif
  if (ndims (template) != 2 || ndims (img) != 2)
    error ("normxcorr2: TEMPLATE and IMG must be 1-D or 2-D (grayscale) images.");
  endif
  if (nargin == 3 && (! islogical (use_fft) || ! isscalar (use_fft)))
    error ("normxcorr2: third argument [use_fft] must be a scalar logical");
  endif

  ## If this happens, it is probably a mistake.
  if (any (size (template) > size (img)))
    error ("normxcorr2: TEMPLATE larger than IMG. Arguments may be swapped.");
  endif

  if (nargin == 2)
    ## Heuristic from benchmarking: the FFT and spatial paths cross over
    ## around a template area of ~500 elements, roughly independent of image size.
    ## Below that spatial conv2 is faster; above it the FFT wins
    ## (increasingly so for large templates).
    use_fft = (numel (template) > 500);
  endif

  if (use_fft)
     result = normxcorr2_fft (template, img);
  else
     result = normxcorr2_spatial (template, img);
  endif
endfunction

function [template, img, template_sq_sum] = prepare_inputs (template, img)
  # Cast to double, subtract the template mean, and reject a constant template.
  template = double (template);
  img = double (img);
  template = template - mean (template(:));
  template_sq_sum = sum (template(:) .^ 2);
  if (template_sq_sum == 0)
    error ("normxcorr2: Template has zero variance.");
  endif
endfunction

function result = normxcorr2_fft (template, img)

  [template, img, template_sq_sum] = prepare_inputs (template, img);

  # Sizes
  [t_rows, t_cols] = size (template);
  [i_rows, i_cols] = size (img);
  out_rows = i_rows + t_rows - 1;
  out_cols = i_cols + t_cols - 1;

  # Transform at the next fast (2/3/5/7-smooth) size >= the linear-conv size.
  # Zero-padding beyond out_rows/out_cols cannot alias, so cropping the
  # results back to out_rows x out_cols is exact, and FFTW avoids slow
  # large-prime transform lengths.
  fft_rows = fast_fft_size (out_rows);
  fft_cols = fast_fft_size (out_cols);

  # FFTs (fft_image is reused for both correlation and the local sum)
  fft_image = fft2 (img, fft_rows, fft_cols);
  fft_template = fft2 (rot90 (template, 2), fft_rows, fft_cols);
  cross_corr = real (ifft2 (fft_template .* fft_image));

  # Local sums via a box kernel in the frequency domain
  fft_kernel = fft2 (ones (t_rows, t_cols), fft_rows, fft_cols);
  local_sum = real (ifft2 (fft_kernel .* fft_image));

  fft_image_sq = fft2 (img .^ 2, fft_rows, fft_cols);
  local_sum_sq = real (ifft2 (fft_kernel .* fft_image_sq));

  num_elements = t_rows * t_cols;
  local_std = max (local_sum_sq - local_sum .^ 2 / num_elements, 0);
  denom = sqrt (local_std * template_sq_sum);

  result = cross_corr ./ denom;
  result(isinf (result) | isnan (result)) = 0;
  # Suppress spurious peaks where the local window is (near) flat.
  result(denom < eps * max (denom(:))) = 0;
  # True NCC lies in [-1, 1]; clamp away floating-point overshoot.
  result = max (min (result, 1), -1);

  # Crop away the extra fast-size padding to the true "full" output size.
  result = result(1:out_rows, 1:out_cols);

endfunction

function m = fast_fft_size (n)
  # Smallest integer >= N whose only prime factors are 2, 3, 5 or 7.
  m = n;
  while (true)
    f = m;
    for p = [2 3 5 7]
      while (mod (f, p) == 0)
        f = f / p;
      endwhile
    endfor
    if (f == 1)
      break;
    endif
    m = m + 1;
  endwhile
endfunction

function result = normxcorr2_spatial (template, img)

  [template, img, template_sq_sum] = prepare_inputs (template, img);

  # Sizes
  [t_rows, t_cols] = size (template);

  cross_corr = conv2 (img, rot90(template, 2), "full");

  # Compute local sums and stds. The box kernel ones(t_rows,t_cols) is
  # separable, so conv2(col_vec, row_vec, A) gives the same "full" result
  # as conv2(A, ones(...)) but in O(N*(t_rows+t_cols)) instead of
  # O(N*t_rows*t_cols).
  col_ones = ones (t_rows, 1);
  row_ones = ones (1, t_cols);

  local_sum = conv2 (col_ones, row_ones, img, "full");
  local_sum_sq = conv2 (col_ones, row_ones, img .^ 2, "full");

  num_elements = t_rows * t_cols;
  local_std = max (local_sum_sq - local_sum .^ 2 / num_elements, 0);
  denom = sqrt(local_std * template_sq_sum);

  result = cross_corr ./ denom;
  result(isinf (result) | isnan (result)) = 0;
  # Suppress spurious peaks where the local window is (near) flat.
  result(denom < eps * max (denom(:))) = 0;
  # True NCC lies in [-1, 1]; clamp away floating-point overshoot.
  result = max (min (result, 1), -1);
endfunction

%!function offsets = get_max_offsets (c)
%!  l = find (c == max (c(:)));
%!  offsets = nthargout (1:ndims (c), @ind2sub, size (c), l);
%!endfunction

## test basic usage
%!test
%! row_shift = 18;
%! col_shift = 20;
%! a = randi (255, 30, 30);
%! b = a(row_shift-10:row_shift, col_shift-7:col_shift);
%! c = normxcorr2 (b, a);
%! ## should return exact coordinates
%! assert (get_max_offsets (c), {row_shift col_shift});
%!
%! ## Even with some small noise, should return exact coordinates
%! b = imnoise (b, "gaussian");
%! c = normxcorr2 (b, a);
%! assert (get_max_offsets (c), {row_shift col_shift});

## The value for a "perfect" match should be 1. However, machine precision
## creeps in most of the times.
%!test
%! a = rand (10, 10);
%! c = normxcorr2 (a(5:7, 6:9), a);
%! assert (c(7, 9), 1, eps*100);

## coeff of autocorrelation must be same as negative of correlation
## by additive inverse
%!test
%! a = 10 * randn (100, 100);
%! auto = normxcorr2 (a, a);
%! add_in = normxcorr2 (a, -a);
%! assert (auto, -add_in);

## Normalized correlation should be independent of scaling and shifting
## up to rounding errors
%!test
%! a = 10 * randn (50, 50);
%! b = 10 * randn (100, 100);
%! do
%!   scale = 100 * rand ();
%! until (scale != 0)
%!
%! assert (max ((normxcorr2 (scale*a,b) - normxcorr2 (a,b))(:)), 0, 1e-10);
%! assert (max ((normxcorr2 (a,scale*b) - normxcorr2 (a,b))(:)), 0, 1e-10);
%!
%! a_shift1 = a + scale * ones (size (a));
%! a_shift2 = a - scale * ones (size (a));
%! assert (max ((normxcorr2 (a_shift1,b) - normxcorr2 (a,b))(:)), 0, 1e-10);
%! assert (max ((normxcorr2 (a_shift2,b) - normxcorr2 (a,b))(:)), 0, 1e-10);

## test for no small imaginary parts in result (bug #46160)
%!test
%! a =  [ 252  168   50    1   59;
%!        114    0    0    0    0] ./ 255;
%! b = [    1  171  255  255  255  255  240   71  131  254  255  255  255;
%!          0  109  254  255  255  233   59    0  131  254  255  255  255;
%!         76   13  195  253  194   34    0   19  217  255  255  255  255;
%!        110    0    0    0    0    0    3  181  255  255  255  255  255;
%!        153    0    0    0    0    2  154  254  255  255  255  255  255]./255;
%!  c = normxcorr2 (a, b);
%! assert (max (imag (c(:))), 0);

## test for inf results on image regions with constant value (bug #50122)
%!test
%! img = [1 1 1 0];
%! t = [1 1 0];
%! c = normxcorr2 (t, img);
%! assert (c(3), 0)

%!test
%! template = reshape (1:9, [3, 3]);
%! img = reshape (1:64, [8, 8]);
%! out = normxcorr2 (template, img, false);
%! assert (size (out), [10, 10]);

%!test
%! rand ("seed", 1);
%! template = rand (7, 5);
%! img = rand (20, 21);
%! out_spatial = normxcorr2 (template, img, false);
%! out_fft = normxcorr2 (template, img, true);
%! assert (out_spatial, out_fft, 1e-9);

%!test
%! template = rand (4, 4);
%! img = rand (12, 12);
%! out_auto = normxcorr2 (template, img);
%! out_spatial = normxcorr2 (template, img, false);
%! assert (out_auto, out_spatial, 1e-12);

## Result stays within the valid NCC range [-1, 1].
%!test
%! rand ("seed", 42);
%! template = rand (5, 5);
%! img = rand (15, 15);
%! out = normxcorr2 (template, img, true);
%! assert (all (out(:) >= -1 & out(:) <= 1));

## FFT fast-size padding must stay exact when the "full" output size is
## prime (58+4-1 = 61, 63+5-1 = 67, both prime), so the transform length is
## padded up to a smooth size and cropped back.
%!test
%! rand ("seed", 7);
%! template = rand (4, 5);
%! img = rand (58, 63);
%! out_fft = normxcorr2 (template, img, true);
%! out_spatial = normxcorr2 (template, img, false);
%! assert (size (out_fft), [61, 67]);
%! assert (out_fft, out_spatial, 1e-9);

## test for bug #50151
%!test
%! img = [0 1 2 1 2;
%!        1 0 1 1 0;
%!        0 1 2 2 0;
%!        0 2 0 0 0;
%!        2 1 0 0 0];
%! tmpl = [0 1 1];
%! corr = normxcorr2(tmpl, img);
%! res = [
%!         0    0.5000        0.8660254    0.5000   -0.5000         0      -1.0000;
%!    0.5000    0.5000       -0.5000       1.0000   -0.5000   -1.0000         0;
%!         0    0.5000        0.8660254    1.0000   -0.5000   -1.0000         0;
%!         0    0.5000        0.5000      -1.0000         0         0         0;
%!    0.5000    0.8660254   -0.8660254    -1.0000         0         0         0];
%! assert(corr, res, 5e-9)

%!error <Invalid call to normxcorr2> normxcorr2 ();
%!error <Invalid call to normxcorr2> normxcorr2 (rand (5));
%!error <first argument .* must be an image> normxcorr2 ({1}, rand (10, 10));
%!error <second argument .* must be an image> normxcorr2 (rand (3, 3), {1});
%!error <normxcorr2: third argument .* must be a scalar logical> normxcorr2 (rand (5), rand (20), 2);
%!error <normxcorr2: TEMPLATE larger than IMG> normxcorr2 (rand (10, 10), rand (5, 5));
%!error <third argument .* must be a scalar logical> normxcorr2 (rand (3, 3), rand (10, 10), 1);
%!error <third argument .* must be a scalar logical> normxcorr2 (rand (3, 3), rand (10, 10), [true, false]);
%!error <TEMPLATE larger than IMG> normxcorr2 (rand (11, 11), rand (10, 10));
%!error <Template has zero variance> normxcorr2 (ones (3, 3), rand (10, 10), false);
%!error <normxcorr2: TEMPLATE and IMG must be 1-D or 2-D> normxcorr2 (rand (3, 3), rand (10, 10, 3));
%!error <normxcorr2: TEMPLATE and IMG must be 1-D or 2-D> normxcorr2 (rand (3, 3, 3), rand (10, 10, 3));
