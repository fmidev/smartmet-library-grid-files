// Coordinate round trips for every geometry in the repository's own configuration (cfg/).
//
// The geometry definitions in cfg/fmi_geometries*.csv are what production uses, and they cover
// latlon, rotated latlon, polar stereographic, Lambert conformal, LAEA, transverse Mercator,
// Gaussian etc. For each geometry the test samples grid points across the whole grid and checks
//
//   * grid point -> latlon succeeds and gives valid coordinates
//   * latlon -> grid point returns the original grid point (inverse projection)
//   * the bulk coordinate methods agree with the single point methods
//
// No data files are needed, so the test always runs.

#define BOOST_TEST_MODULE GeometryRoundTripTest
#include <boost/test/data/monomorphic.hpp>
#include <boost/test/data/test_case.hpp>
#include <boost/test/included/unit_test.hpp>
#include <cmath>
#include <set>
#include <type_traits>
#include <vector>
#include <algorithm>
#include <cstddef>
#include <memory>
#include <utility>
#include "TestCommon.h"
#include "../src/grid/Typedefs.h"
#include "../src/identification/GridDef.h"
#include "../src/common/Coordinate.h"
#include "../src/common/Dimensions.h"
#include "../src/common/Point.h"
#include "../src/grib1/GridDefinition.h"
#include "../src/grib2/GridDefinition.h"

using namespace SmartMet;
using namespace GridTest;
namespace bdata = boost::unit_test::data;

namespace
{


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

struct GridDefInit
{
  GridDefInit() { Identification::gridDef.init(CONFIG); }
};

// Initialized before the data driven test cases are generated
GridDefInit gridDefInit;

std::vector<uint> samples(uint n)
{
  std::vector<uint> ret;
  const uint step = std::max(1U, n / 9);
  for (uint i = 0; i < n; i += step)
    ret.push_back(i);
  if (ret.back() != n - 1)
    ret.push_back(n - 1);
  return ret;
}

double lonDiff(double a, double b)
{
  double d = std::fmod(std::fabs(a - b), 360.0);
  return std::min(d, 360.0 - d);
}
}  // namespace

BOOST_AUTO_TEST_CASE(configuration_has_geometries)
{
  BOOST_TEST(geometryIds().size() >= 50U);
}

BOOST_DATA_TEST_CASE(round_trip, bdata::make(geometryIds()), geometryId)
{
  withFmiErrors(
      [&]
      {
        // Each geometry is defined for GRIB2 and/or GRIB1, test the ones that exist
        GRIB2::GridDef_sptr def2 = Identification::gridDef.getGrib2DefinitionByGeometryId(geometryId);
        GRIB1::GridDef_sptr def1 = Identification::gridDef.getGrib1DefinitionByGeometryId(geometryId);
        BOOST_TEST_REQUIRE((def2 || def1), "geometry " << geometryId << " has no definition");

        auto check = [&](auto &def, const char *edition)
        {
          BOOST_TEST_CONTEXT(edition << " geometry " << geometryId << " projection " << (int)def->getGridProjection())
          {
            T::Dimensions d = def->getGridDimensions();
            BOOST_TEST_REQUIRE(d.getDimensions() == 2U);
            const uint nx = d.nx();
            const uint ny = d.ny();
            BOOST_TEST_REQUIRE(nx > 1U);
            BOOST_TEST_REQUIRE(ny > 1U);

            // The full coordinate list is compared only for reasonably sized grids, some DEM
            // geometries have hundreds of millions of points
            const bool compareList = (static_cast<std::size_t>(nx) * ny <= 4000000);
            T::Coordinate_svec all;
            if (compareList)
            {
              all = def->getGridLatLonCoordinates();
              BOOST_TEST_REQUIRE(all->size() == static_cast<std::size_t>(nx) * ny);
            }

            std::vector<T::Point> points;
            for (uint j : samples(ny))
              for (uint i : samples(nx))
                points.emplace_back(i, j);

            // Only GRIB2 has the bulk method
            constexpr bool hasBulk =
                std::is_same_v<std::decay_t<decltype(*def)>, GRIB2::GridDefinition>;
            T::Coordinate_vec bulk;
            std::vector<bool> found;
            if constexpr (hasBulk)
            {
              def->getGridLatLonCoordinatesByGridPointList(points, bulk, found);
              BOOST_TEST_REQUIRE(bulk.size() == points.size());
            }

            std::size_t bad = 0;
            for (std::size_t k = 0; k < points.size(); k++)
            {
              const uint i = points[k].x();
              const uint j = points[k].y();
              double lat = 0;
              double lon = 0;
              bool ok = def->getGridLatLonCoordinatesByGridPoint(i, j, lat, lon);
              if (!ok || !std::isfinite(lat) || !std::isfinite(lon) || std::fabs(lat) > 90.001)
              {
                if (bad++ < 3)
                  BOOST_ERROR("grid point (" << i << "," << j << ") -> " << lat << "," << lon);
                continue;
              }

              // The full coordinate list and the bulk method must agree with the single point
              const T::Coordinate c =
                  compareList ? (*all)[static_cast<std::size_t>(j) * nx + i] : T::Coordinate(lon, lat);
              if (std::fabs(c.y() - lat) > 1e-6 || lonDiff(c.x(), lon) > 1e-6)
              {
                if (bad++ < 3)
                  BOOST_ERROR("grid point (" << i << "," << j << "): list " << c.y() << ","
                                             << c.x() << ", single " << lat << "," << lon);
              }
              if (hasBulk && (!found[k] || std::fabs(bulk[k].y() - lat) > 1e-6 ||
                              lonDiff(bulk[k].x(), lon) > 1e-6))
              {
                if (bad++ < 3)
                  BOOST_ERROR("grid point (" << i << "," << j << "): bulk " << bulk[k].y() << ","
                                             << bulk[k].x() << ", single " << lat << "," << lon);
              }

              // Inverse projection. Points at the poles have no unique longitude.
              if (std::fabs(lat) > 89.9)
                continue;
              double gi = -1;
              double gj = -1;
              ok = def->getGridPointByLatLonCoordinatesNoCache(lat, lon, gi, gj);
              bool same = ok && std::fabs(gi - i) < 1e-3 && std::fabs(gj - j) < 1e-3;
              if (ok && !same)
              {
                // A global grid may repeat the first meridian as its last column, either
                // grid point is then a correct answer
                double lat2 = 0;
                double lon2 = 0;
                const auto ri = static_cast<long>(std::lround(gi));
                const auto rj = static_cast<long>(std::lround(gj));
                same = (std::fabs(gi - ri) < 1e-3 && std::fabs(gj - rj) < 1e-3 && ri >= 0 &&
                        rj >= 0 && def->getGridLatLonCoordinatesByGridPoint(ri, rj, lat2, lon2) &&
                        std::fabs(lat2 - lat) < 1e-6 && lonDiff(lon2, lon) < 1e-6);
              }
              if (!same)
              {
                if (bad++ < 3)
                  BOOST_ERROR("latlon " << lat << "," << lon << " -> grid point " << gi << ","
                                        << gj << " (ok=" << ok << "), expected " << i << ","
                                        << j);
              }
            }
            BOOST_TEST(bad == 0U, bad << " checks failed for " << points.size() << " points");
          }
        };

        if (def2)
          check(def2, "GRIB2");
        if (def1)
          check(def1, "GRIB1");
      });
}

// A geometry definition string may come from a request attribute and can be of any length

BOOST_AUTO_TEST_CASE(long_geometry_definition)
{
  withFmiErrors(
      []
      {
        const std::string def = "1;99999;longdef;16;12;18;58;1;1;+x+y;0;0;" + std::string(5000, 'd');

        std::unique_ptr<GRIB1::GridDefinition> def1(
            Identification::gridDef.createGrib1GridDefinition(def.c_str()));
        BOOST_TEST_REQUIRE(def1.get() != nullptr);
        BOOST_TEST(def1->getGridDimensions().nx() == 16U);
        BOOST_TEST(def1->getGridDimensions().ny() == 12U);

        std::unique_ptr<GRIB2::GridDefinition> def2(
            Identification::gridDef.createGrib2GridDefinition(def.c_str()));
        BOOST_TEST_REQUIRE(def2.get() != nullptr);
        BOOST_TEST(def2->getGridDimensions().nx() == 16U);
        BOOST_TEST(def2->getGridDimensions().ny() == 12U);
      });
}

// A geometry definition whose spatial reference cannot be made (here because of the axes of the
// Earth) must fail every time: the unfinished spatial reference of the first attempt must not be
// found in the cache by the next attempt

BOOST_DATA_TEST_CASE(failed_spatial_reference_is_not_cached,
                     bdata::make({"1;99998;badlatlon;17;13;18;58;1;1;+x+y;-1;-1;d;",
                                  "2;99997;badrotated;17;13;-8;-6;1;1;+x+y;0;-30;0;-1;-1;d;"}),
                     def)
{
  for (int attempt = 1; attempt <= 2; attempt++)
  {
    BOOST_TEST_CONTEXT("attempt " << attempt)
    {
      BOOST_CHECK_THROW(
          std::unique_ptr<GRIB1::GridDefinition>(
              Identification::gridDef.createGrib1GridDefinition(def)),
          Fmi::Exception);
      BOOST_CHECK_THROW(
          std::unique_ptr<GRIB2::GridDefinition>(
              Identification::gridDef.createGrib2GridDefinition(def)),
          Fmi::Exception);
    }
  }
}

// KKJ zone 3 (false easting 3500000 m) is a transverse Mercator projection with scale factor 1,
// other transverse Mercator geometries are UTM grids with scale factor 0.9996

BOOST_AUTO_TEST_CASE(kkj_transverse_mercator_scale_factor)
{
  withFmiErrors(
      []
      {
        const char* kkj =
            "8;99996;kkj;67;116;19.461553;59.610473;10000;10000;+x+y;27;0;3500000;0;6378388;"
            "6356911.946128;d";
        std::unique_ptr<GRIB2::GridDefinition> def(
            Identification::gridDef.createGrib2GridDefinition(kkj));
        BOOST_TEST_REQUIRE(def.get() != nullptr);
        BOOST_TEST(def->getSpatialReference()->GetProjParm(SRS_PP_SCALE_FACTOR) == 1.0);

        const char* utm =
            "8;99995;utm;67;116;19.461553;59.610473;10000;10000;+x+y;27;0;500000;0;6378137;"
            "6356752.314245;d";
        std::unique_ptr<GRIB2::GridDefinition> def2(
            Identification::gridDef.createGrib2GridDefinition(utm));
        BOOST_TEST_REQUIRE(def2.get() != nullptr);
        BOOST_TEST(std::abs(def2->getSpatialReference()->GetProjParm(SRS_PP_SCALE_FACTOR) - 0.9996) <
                   1e-7);
      });
}
