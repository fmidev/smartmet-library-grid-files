// A GRIB1 grid whose spatial reference cannot be made must fail every time: the unfinished
// spatial reference of the first attempt must not be found in the cache by the next message of
// the grid, and the message must not have it either.
//
// The test is a program of its own, because the GRIB1 grids without a geometry string (Albers,
// Gaussian, ...) share one key in the cache of the spatial references: no other such grid may
// have been read in the process before the failing one.

#define BOOST_TEST_MODULE Grib1SpatialReferenceCacheTest
#include <boost/test/included/unit_test.hpp>
#include <fstream>
#include <iterator>
#include <string>
#include "TestCommon.h"
#include "../src/grid/GridFile.h"
#include "../src/grid/Message.h"
#include "../src/identification/GridDef.h"
#include "../src/grid/Typedefs.h"

using namespace SmartMet;
using namespace GridTest;

namespace
{
const std::string DIR = "synthetic";

// The GRIB decoder needs the FMI definitions for the identification of the parameters
struct GridDefInit
{
  GridDefInit()
  {
    if (exists(CONFIG))
      Identification::gridDef.init(CONFIG);
  }
};

}  // namespace

BOOST_TEST_GLOBAL_FIXTURE(GridDefInit);

BOOST_AUTO_TEST_CASE(grib1_failed_spatial_reference_is_not_cached)
{
  requireFixture(CONFIG);

  std::ifstream in(DIR + "/grib1_lambert.grib", std::ios::binary);
  std::string grib((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  BOOST_TEST_REQUIRE(grib.size() > 110U);

  // The grid description section follows the indicator (8 octets) and product sections. The
  // Lambert grid is made an Albers grid (same octets), whose southern pole (octets 35-40, here
  // zero) is not the south pole: a rotated pole is not supported.
  const std::size_t gds = 8 + static_cast<unsigned char>(grib[10]);
  BOOST_TEST_REQUIRE(int(grib[gds + 5]) == 3);
  grib[gds + 5] = 8;
  for (int i = 34; i < 40; i++)
    BOOST_TEST_REQUIRE(int(grib[gds + i]) == 0);

  TempFile tmp(grib, "grib1albers");
  for (int attempt = 1; attempt <= 2; attempt++)
  {
    BOOST_TEST_CONTEXT("attempt " << attempt)
    {
      // Reading only prints the error of the spatial reference
      GRID::GridFile gf;
      gf.read(tmp.name());
      auto *msg = gf.getMessageByIndex(0);
      BOOST_TEST_REQUIRE(msg != nullptr);
      BOOST_TEST_REQUIRE(int(msg->getGridProjection()) == int(T::GridProjectionValue::Albers));
      BOOST_TEST(!msg->getSpatialReference());
      BOOST_CHECK_THROW(msg->initSpatialReference(), Fmi::Exception);
      BOOST_TEST(!msg->getSpatialReference());
    }
  }
}
