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

T::ParamValue_vec interpolate(T::ParamValue_vec a, T::ParamValue_vec b, short method, time_t newTime = 1800)
{
  T::ParamValue_vec result;
  timeInterpolation(a, b, W, H, 0, 3600, newTime, method, result);
  return result;
}

T::ParamValue_vec interpolate(float shift, short method)
{
  return interpolate(field(0, 0), field(shift, -shift / 2), method);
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
    BOOST_CHECK_MESSAGE(transfer < 0.35 * linear,
                        "shift " << shift << ": transfer " << transfer << " is not clearly below linear "
                                 << linear);
  }
}

// A change that is not motion must not be turned into motion. Here the whole field also
// falls by 8 units while the features move, as the pressure does ahead of a low. With
// brightness constancy alone the fall becomes a large spurious flow where the gradient
// is weak, and the result is worse than a linear blend.

BOOST_AUTO_TEST_CASE(a_uniform_change_is_not_mistaken_for_motion)
{
  const float shift = 6;
  auto a = field(0, 0);
  auto b = field(shift, -shift / 2);
  auto truth = field(shift / 2, -shift / 4);
  for (auto& v : b)
    v -= 8;
  for (auto& v : truth)
    v -= 4;
  const double linear = rmse(interpolate(a, b, T::TimeInterpolationMethod::Linear), truth);
  const double transfer = rmse(interpolate(a, b, T::TimeInterpolationMethod::Transfer), truth);
  BOOST_TEST_MESSAGE("linear " << linear << ", transfer " << transfer);
  BOOST_CHECK_MESSAGE(transfer < 0.3 * linear,
                      "transfer " << transfer << " is not clearly below linear " << linear);
}

// The scale of the values must not matter: the same field in other units gives the same
// result in those units

BOOST_AUTO_TEST_CASE(the_result_does_not_depend_on_the_units)
{
  auto a = field(0, 0);
  auto b = field(6, -3);
  const auto reference = interpolate(a, b, T::TimeInterpolationMethod::Transfer);
  for (float scale : {0.001F, 100.F})
  {
    auto a2 = a;
    auto b2 = b;
    for (auto& v : a2)
      v = (v - 1000) * scale;
    for (auto& v : b2)
      v = (v - 1000) * scale;
    auto result = interpolate(a2, b2, T::TimeInterpolationMethod::Transfer);
    for (auto& v : result)
      v = v / scale + 1000;
    BOOST_CHECK_SMALL(rmse(result, reference), 2e-3);
  }
}

// At the times of the frames the result is the frame, bit for bit

BOOST_AUTO_TEST_CASE(the_frames_are_returned_at_their_own_times)
{
  const auto a = field(0, 0);
  const auto b = field(6, -3);
  BOOST_CHECK(interpolate(a, b, T::TimeInterpolationMethod::Transfer, 0) == a);
  BOOST_CHECK(interpolate(a, b, T::TimeInterpolationMethod::Transfer, 3600) == b);
}

// Missing values stay missing, do not spread beyond their neighbours and do not disturb
// the rest of the field

BOOST_AUTO_TEST_CASE(missing_values_stay_local)
{
  auto a = field(0, 0);
  auto b = field(6, -3);
  const auto truth = field(3, -1.5F);
  // A missing block in a corner, outside the area that rmse() looks at
  for (int y = 0; y < 20; y++)
    for (int x = 0; x < 20; x++)
      a[y * W + x] = b[y * W + x] = ParamValueMissing;

  const auto result = interpolate(a, b, T::TimeInterpolationMethod::Transfer);
  const double linear = rmse(interpolate(a, b, T::TimeInterpolationMethod::Linear), truth);
  BOOST_CHECK_LT(rmse(result, truth), 0.2 * linear);

  int missing = 0;
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++)
    {
      const auto v = result[y * W + x];
      BOOST_REQUIRE(!std::isnan(v));
      if (v == ParamValueMissing)
      {
        missing++;
        BOOST_REQUIRE_MESSAGE(x < 30 && y < 30, "missing value at " << x << "," << y);
      }
    }
  BOOST_CHECK_GE(missing, 19 * 19);
}

// Identical frames have no motion: the result is the frame itself

BOOST_AUTO_TEST_CASE(identical_frames_are_returned_unchanged)
{
  const auto truth = field(0, 0);
  BOOST_CHECK_SMALL(rmse(interpolate(0, T::TimeInterpolationMethod::Transfer), truth), 1e-4);
}
