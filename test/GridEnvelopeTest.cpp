// The longitude-latitude envelope of a grid for every geometry in the repository's own
// configuration (cfg/).
//
// The envelope is compared with the coordinates of all the grid points of the geometry:
//
//   * every grid point is inside the envelope
//   * the envelope is not larger than the grid points need, except for the pole of a grid
//     around a pole: all the longitudes meet at the pole, which seldom is a grid point
//
// The corners of a grid do not span its envelope: the edges of a projected or a rotated grid
// reach beyond the corners, a grid may contain a pole, and it may cross the antimeridian.
//
// No data files are needed, so the test always runs.

#define BOOST_TEST_MODULE GridEnvelopeTest
#include <boost/test/data/monomorphic.hpp>
#include <boost/test/data/test_case.hpp>
#include <boost/test/included/unit_test.hpp>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <set>
#include <vector>
#include "TestCommon.h"
#include "../src/common/Coordinate.h"
#include "../src/grib2/GridDefinition.h"
#include "../src/grib2/GridEnvelope.h"
#include "../src/grid/Typedefs.h"
#include "../src/identification/GridDef.h"

using namespace SmartMet;
using namespace GridTest;
namespace bdata = boost::unit_test::data;

namespace
{
struct GridDefInit
{
  GridDefInit() { Identification::gridDef.init(CONFIG); }
};

// Initialized before the data driven test cases are generated
GridDefInit gridDefInit;

std::vector<int> geometryIds()
{
  static std::vector<int> ids;
  if (ids.empty())
  {
    std::set<T::GeometryId> idset;
    Identification::gridDef.getGeometryIdList(idset);
    ids.assign(idset.begin(), idset.end());
  }
  return ids;
}

// The coordinates of all the grid points are compared only for reasonably sized grids, some
// DEM geometries have hundreds of millions of points
const std::size_t maxPoints = 4000000;

struct Envelope
{
  bool available = false;
  double west = 0;
  double south = 0;
  double east = 0;
  double north = 0;
};

Envelope envelopeOf(const GRIB2::GridDefinition &def)
{
  Envelope e;
  e.available = GRIB2::getGridLatLonEnvelope(def, e.west, e.south, e.east, e.north);
  return e;
}

// How far east the longitude is of the western edge of the envelope, 0...360
double eastOf(double longitude, double west)
{
  const double d = std::fmod(longitude - west, 360.0);
  return (d < 0 ? d + 360 : d);
}

// The envelope of the corners, as it used to be counted
Envelope cornerEnvelope(GRIB2::GridDefinition &def)
{
  Envelope e;
  T::Coordinate topLeft;
  T::Coordinate topRight;
  T::Coordinate bottomLeft;
  T::Coordinate bottomRight;
  if (!def.getGridLatLonArea(topLeft, topRight, bottomLeft, bottomRight))
    return e;
  e.available = true;
  e.west = std::min(topLeft.x(), bottomLeft.x());
  e.east = std::max(topRight.x(), bottomRight.x());
  e.south = std::min({topLeft.y(), topRight.y(), bottomLeft.y(), bottomRight.y()});
  e.north = std::max({topLeft.y(), topRight.y(), bottomLeft.y(), bottomRight.y()});
  return e;
}

const double tolerance = 1e-6;
}  // namespace

BOOST_DATA_TEST_CASE(envelope_covers_the_grid, bdata::make(geometryIds()), geometryId)
{
  withFmiErrors(
      [&]
      {
        GRIB2::GridDef_sptr def = Identification::gridDef.getGrib2DefinitionByGeometryId(geometryId);
        if (!def)
          return;

        BOOST_TEST_CONTEXT("geometry " << geometryId << " projection "
                                       << (int)def->getGridProjection())
        {
          const std::size_t nx = def->getGridColumnCount();
          const std::size_t ny = def->getGridRowCount();
          if (nx < 2 || ny < 2 || nx * ny > maxPoints)
            return;

          const Envelope e = envelopeOf(*def);
          if (!e.available)
            return;

          BOOST_TEST(e.west >= -180.0);
          BOOST_TEST(e.west < 180.0);
          BOOST_TEST(e.east >= e.west);
          BOOST_TEST(e.east <= e.west + 360.0 + tolerance);
          BOOST_TEST(e.south >= -90.0);
          BOOST_TEST(e.north <= 90.0);
          BOOST_TEST(e.south <= e.north);

          // The same envelope is returned from the cache
          const Envelope e2 = envelopeOf(*def);
          BOOST_TEST(e2.available);
          BOOST_TEST(e2.west == e.west);
          BOOST_TEST(e2.south == e.south);
          BOOST_TEST(e2.east == e.east);
          BOOST_TEST(e2.north == e.north);

          T::Coordinate_svec all = def->getGridLatLonCoordinates();
          BOOST_TEST_REQUIRE(all->size() == nx * ny);

          std::size_t outside = 0;
          double south = 90;
          double north = -90;
          double west = 360;  // the westernmost grid point from the western edge
          double east = 0;    // the easternmost grid point from the western edge
          const double width = e.east - e.west;
          for (const auto &c : *all)
          {
            if (!std::isfinite(c.x()) || !std::isfinite(c.y()))
              continue;

            // The last row of a grid may pass a pole when the increments of the grid are rounded
            const double lat = std::max(-90.0, std::min(90.0, c.y()));
            south = std::min(south, lat);
            north = std::max(north, lat);

            // A point at a pole has no longitude
            const bool atPole = (std::fabs(lat) > 90 - tolerance);
            const double d = eastOf(c.x(), e.west);
            const bool lonOk = (atPole || d <= width + tolerance || d >= 360 - tolerance);
            if (lonOk && !atPole)
            {
              const double fromWest = (d >= 360 - tolerance ? 0 : d);
              west = std::min(west, fromWest);
              east = std::max(east, fromWest);
            }
            if (!lonOk || lat < e.south - tolerance || lat > e.north + tolerance)
              outside++;
          }
          BOOST_TEST(outside == 0U);

          // The envelope is tight, the pole of a grid around a pole excepted
          const bool aroundPole = (width > 360 - tolerance && (e.north == 90 || e.south == -90));
          if (e.north != 90)
            BOOST_TEST(std::fabs(e.north - north) < tolerance);
          if (e.south != -90)
            BOOST_TEST(std::fabs(e.south - south) < tolerance);
          if (!aroundPole)
          {
            BOOST_TEST(west < tolerance);
            BOOST_TEST(std::fabs(width - east) < tolerance);
          }
        }
      });
}

// The configuration has geometries the corners fail for. The test above is void without them.

BOOST_AUTO_TEST_CASE(corners_do_not_span_the_envelope)
{
  withFmiErrors(
      [&]
      {
        std::size_t beyondCorners = 0;  // an edge reaches beyond the corners
        std::size_t aroundPole = 0;     // the grid contains a pole

        for (int geometryId : geometryIds())
        {
          GRIB2::GridDef_sptr def = Identification::gridDef.getGrib2DefinitionByGeometryId(geometryId);
          if (!def || def->getGridProjection() == T::GridProjectionValue::LatLon)
            continue;

          const Envelope e = envelopeOf(*def);
          const Envelope c = cornerEnvelope(*def);
          if (!e.available || !c.available)
            continue;

          if (e.north == 90 || e.south == -90)
            aroundPole++;
          else if (e.north > c.north + 0.1 || e.south < c.south - 0.1 || e.west < c.west - 0.1 ||
                   e.east > c.east + 0.1)
            beyondCorners++;
        }

        BOOST_TEST(beyondCorners > 0U);
        BOOST_TEST(aroundPole > 0U);
      });
}

// Known envelopes: the edges of a polar stereographic grid reach beyond its corners, the grid
// may have a pole in the middle, and it may cross the antimeridian

BOOST_AUTO_TEST_CASE(polar_stereographic_envelopes)
{
  withFmiErrors(
      []
      {
        struct Case
        {
          const char *geometry;
          double west;
          double south;
          double east;
          double north;
        };

        const std::vector<Case> cases = {
            // Scandinavia: the northern edge is 2.4 degrees north of the northern corners
            {"9;99990;scandinavia;135;150;6;51.3;15044.707;15008.529;+x+y;20;60.0;d;",
             -9.116385,
             51.3,
             49.046318,
             72.654494},
            // The North Pole in the middle of the grid
            {"9;99991;northpole;20;20;-45.000000;77.097731;100000;100000;+x+y;0;60.0;d;",
             -180,
             77.097731,
             180,
             90},
            // The South Pole in the middle of the grid
            {"9;99992;southpole;20;20;-135.000000;-77.097731;100000;100000;+x+y;0;-60.0;d;",
             -180,
             -90,
             180,
             -77.097731},
            // Across the antimeridian: the eastern edge is beyond 180 degrees
            {"9;99993;antimeridian;20;20;170.000000;60.000000;50000;50000;+x+y;180;60.0;d;",
             165.803279,
             60,
             190.300044,
             69.156719}};

        for (const auto &c : cases)
        {
          BOOST_TEST_CONTEXT(c.geometry)
          {
            std::unique_ptr<GRIB2::GridDefinition> def(
                Identification::gridDef.createGrib2GridDefinition(c.geometry));
            BOOST_TEST_REQUIRE(def.get() != nullptr);

            const Envelope e = envelopeOf(*def);
            BOOST_TEST_REQUIRE(e.available);
            BOOST_TEST(std::fabs(e.west - c.west) < 1e-5);
            BOOST_TEST(std::fabs(e.south - c.south) < 1e-5);
            BOOST_TEST(std::fabs(e.east - c.east) < 1e-5);
            BOOST_TEST(std::fabs(e.north - c.north) < 1e-5);

            // The corners alone miss the envelope
            const Envelope corners = cornerEnvelope(*def);
            BOOST_TEST_REQUIRE(corners.available);
            BOOST_TEST((std::fabs(corners.north - e.north) > 0.1 ||
                        std::fabs(corners.south - e.south) > 0.1 ||
                        std::fabs(corners.east - e.east) > 0.1 ||
                        std::fabs(corners.west - e.west) > 0.1));
          }
        }
      });
}
