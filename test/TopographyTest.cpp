// Land-sea mask queries of the topography service with the mask of this repository (cfg/)

#define BOOST_TEST_MODULE TopographyTest
#include <boost/test/included/unit_test.hpp>
#include "TestCommon.h"
#include "../src/map/Topography.h"

using namespace SmartMet;
using namespace GridTest;

BOOST_AUTO_TEST_CASE(land_sea_mask)
{
  requireFixture(CONFIG);

  withFmiErrors(
      []
      {
        Map::Topography topography;
        topography.init(CONFIG, true, false, false);

        BOOST_TEST(topography.isLand(25.0, 62.0));    // Finland
        BOOST_TEST(topography.isLand(25.0, 0.0));     // Congo
        BOOST_TEST(!topography.isLand(-30.0, 0.0));   // Atlantic
        BOOST_TEST(!topography.isLand(25.0, -62.0));  // Southern Ocean
        BOOST_TEST(topography.isLand(135.0, -25.0));  // Australia

        // The North Pole is in the Arctic Ocean at every longitude
        BOOST_TEST(!topography.isLand(25.0, 90.0));
        BOOST_TEST(!topography.isLand(-100.0, 90.0));
        BOOST_TEST(!topography.isLand(179.999, 90.0));
      });
}
