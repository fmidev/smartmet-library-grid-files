// The projection of a GRIB2 equatorial azimuthal equidistant grid (template 3.110).
//
// The grid has no coordinates in grid-files or in ecCodes, so the fixture
// synthetic/grib2_azimuthal_equidistant.grib has no reference file and is not one of the fixtures
// of GribDecodeTest. The test is a program of its own because the grid has no geometry string
// either: in a process which has read other such grids (the Gaussian ones in GribDecodeTest) it
// would get their cached spatial reference.

#define BOOST_TEST_MODULE Grib2AzimuthalEquidistantTest
#include <boost/test/included/unit_test.hpp>
#include <string>
#include "TestCommon.h"
#include "../src/grid/GridFile.h"
#include "../src/grid/Message.h"
#include "../src/identification/GridDef.h"

using namespace SmartMet;
using namespace GridTest;

// The tangency point is given in microdegrees: 54.9N 27.5E in the fixture

BOOST_AUTO_TEST_CASE(projection_centre)
{
  requireFixture(CONFIG);

  withFmiErrors(
      []
      {
        Identification::gridDef.init(CONFIG);

        GRID::GridFile gf;
        gf.read("synthetic/grib2_azimuthal_equidistant.grib");
        BOOST_TEST_REQUIRE(gf.getNumberOfMessages() == 1U);
        auto *msg = gf.getMessageByIndex(0);
        BOOST_TEST_REQUIRE(msg != nullptr);

        const std::string wkt = msg->getWKT();
        BOOST_TEST(wkt.find("PROJECTION[\"Azimuthal_Equidistant\"]") != std::string::npos, wkt);
        BOOST_TEST(wkt.find("PARAMETER[\"latitude_of_center\",54.9]") != std::string::npos, wkt);
        BOOST_TEST(wkt.find("PARAMETER[\"longitude_of_center\",27.5]") != std::string::npos, wkt);
      });
}
