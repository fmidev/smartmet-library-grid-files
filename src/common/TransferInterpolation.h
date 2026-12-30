/*! \file TransferInterpolation.h
 *  \brief Motion-based time interpolation (T::TimeInterpolationMethod::Transfer).
 *
 *  A linear blend of two time steps fades features out at the old place and in at the
 *  new one. This method estimates the motion between the two fields (optical flow) and
 *  moves the features along it. The algorithm is in OpticalFlow.h, which has no
 *  dependencies and is shared with client side (WebAssembly) builds.
 *
 *  Measured against withheld real time steps, the method reduces the error of radar
 *  fields by about 40 % compared with a linear blend, of pressure, humidity and
 *  precipitation fields by 3...13 %, and does not help fields tied to the terrain and
 *  the time of day, such as the 2 m temperature. */

#pragma once

#include "OpticalFlow.h"
#include <cmath>
#include <limits>
#include <vector>

/*! \brief Interpolate between two grids along the motion estimated between them.
 *
 *  \param[in] A        Values at the earlier time, row-major, width * height.
 *  \param[in] B        Values at the later time.
 *  \param[in] w        Grid width.
 *  \param[in] h        Grid height.
 *  \param[in] t        Position in time, 0 = A ... 1 = B.
 *  \param[in] missing  The value marking a missing grid point.
 *  \return The interpolated values. A point is missing where a value needed for it is.
 */
inline std::vector<float> transferInterpolation(const std::vector<float> &A, const std::vector<float> &B, int w, int h, float t, float missing)
{
  const float nan = std::numeric_limits<float>::quiet_NaN();

  // The kernel marks missing values with NaN
  std::vector<float> a(A);
  std::vector<float> b(B);
  for (auto &v : a)
    if (v == missing)
      v = nan;
  for (auto &v : b)
    if (v == missing)
      v = nan;

  std::vector<float> result = Flow::interpolate(a, b, w, h, t, Flow::defaults(w, h));

  for (auto &v : result)
    if (std::isnan(v))
      v = missing;

  return result;
}
