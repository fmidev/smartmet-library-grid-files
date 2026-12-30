// Tests for the optical flow based time interpolation
// (T::TimeInterpolationMethod::Transfer)

#define BOOST_TEST_MODULE TransferInterpolationTest
#include <boost/test/included/unit_test.hpp>
#include <cmath>
#include <vector>
#include "../src/common/InterpolationFunctions.h"
#include "../src/grid/Typedefs.h"

using namespace SmartMet;

namespace
{
const int W = 220;
const int H = 190;

// A few smooth features of different sizes and signs on a sloping background,
// the features shifted by (sx,sy) grid cells
T::ParamValue_vec field(float sx, float sy)
{
  struct Blob { float x, y, r, a; };
  const Blob blobs[] = {{60, 50, 14, 10}, {130, 90, 25, -8}, {90, 140, 9, 6}, {160, 40, 18, 5}};
  T::ParamValue_vec g(W * H);
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++)
    {
      float v = 1000 + 0.02F * x - 0.01F * y;
      for (const auto& b : blobs)
      {
        const float dx = x - b.x - sx;
        const float dy = y - b.y - sy;
        v += b.a * std::exp(-(dx * dx + dy * dy) / (2 * b.r * b.r));
      }
      g[y * W + x] = v;
    }
  return g;
}

// RMS difference away from the borders, where the features leave the grid
double rmse(const T::ParamValue_vec& a, const T::ParamValue_vec& b)
{
  const int margin = 35;
  double sum = 0;
  int n = 0;
  for (int y = margin; y < H - margin; y++)
    for (int x = margin; x < W - margin; x++)
    {
      const double d = a[y * W + x] - b[y * W + x];
      sum += d * d;
      n++;
    }
  return std::sqrt(sum / n);
}

T::ParamValue_vec interpolate(float shift, short method)
{
  auto a = field(0, 0);
  auto b = field(shift, -shift / 2);
  T::ParamValue_vec result;
  timeInterpolation(a, b, W, H, 0, 3600, 1800, method, result);
  return result;
}
}  // namespace

// Features that only move must be moved, not faded out and in. The result has to be clearly
// closer to the true intermediate field than a linear blend of the two frames is.

BOOST_AUTO_TEST_CASE(moving_features_are_interpolated_better_than_by_blending)
{
  for (float shift : {2.F, 6.F, 14.F})
  {
    const auto truth = field(shift / 2, -shift / 4);
    const double linear = rmse(interpolate(shift, T::TimeInterpolationMethod::Linear), truth);
    const double transfer = rmse(interpolate(shift, T::TimeInterpolationMethod::Transfer), truth);
    BOOST_TEST_MESSAGE("shift " << shift << ": linear " << linear << ", transfer " << transfer);
    BOOST_CHECK_MESSAGE(transfer < 0.6 * linear,
                        "shift " << shift << ": transfer " << transfer << " is not clearly below linear "
                                 << linear);
  }
}

// Identical frames have no motion: the result is the frame itself

BOOST_AUTO_TEST_CASE(identical_frames_are_returned_unchanged)
{
  const auto truth = field(0, 0);
  BOOST_CHECK_SMALL(rmse(interpolate(0, T::TimeInterpolationMethod::Transfer), truth), 1e-4);
}
