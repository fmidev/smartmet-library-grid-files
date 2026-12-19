// Decoding tests against independent ecCodes references.
//
// Every synthetic/NAME.grib has a NAME.ref written by synthetic/make_synthetic.cpp: the field as
// decoded by ecCodes (storage order index, latitude, longitude, value). The fixtures cover
// GRIB1/GRIB2, the common grid types (regular, rotated, polar stereographic, Lambert, Mercator,
// LAEA, regular and reduced Gaussian) and packing methods (simple, JPEG2000, CCSDS, complex,
// complex with spatial differencing, IEEE, GRIB1 second order), with and without bitmaps and in
// both row orders.
//
// For each fixture the test checks that grid-files
//
//   * decodes the original values exactly like ecCodes (missing values included)
//   * maps every grid point (i,j) to the same storage index and coordinates as ecCodes
//   * finds the grid point back from its coordinates (inverse projection)
//   * reports the expected dimensions, projection and forecast time

#define BOOST_TEST_MODULE GribDecodeTest
#include <boost/test/data/monomorphic.hpp>
#include <boost/test/data/test_case.hpp>
#include <boost/test/included/unit_test.hpp>
#include <boost/algorithm/string.hpp>
#include <filesystem>
#include <future>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstddef>
#include <utility>
#include "TestCommon.h"
#include "../src/common/GeneralFunctions.h"
#include "../src/grid/GridFile.h"
#include "../src/grid/GridValueList.h"
#include "../src/grid/Message.h"
#include "../src/grib1/Message.h"
#include "../src/grib1/DataSection.h"
#include "../src/grib1/ProductSection.h"
#include "../src/grib1/Properties.h"
#include "../src/grib1/implementation/LambertConformalImpl.h"
#include "../src/grib2/Message.h"
#include "../src/grib2/ProductSection.h"
#include "../src/grib2/RepresentationSection.h"
#include "../src/grib2/Properties.h"
#include "../src/grib2/implementation/TransverseMercatorImpl.h"
#include "../src/grib2/definition/ScanningModeSettings.h"
#include "../src/identification/GridDef.h"
#include "../src/common/Dimensions.h"
#include "../src/grid/Typedefs.h"
#include "../src/grid/ValueCache.h"

using namespace SmartMet;
using namespace GridTest;
namespace bdata = boost::unit_test::data;

namespace
{
const std::string DIR = "synthetic";

struct RefPoint
{
  double lat;
  double lon;
  double value;  // NaN = missing
};

struct Reference
{
  std::map<std::string, std::string> meta;
  std::vector<RefPoint> points;
};

Reference readReference(const std::string &file)
{
  Reference ref;
  std::ifstream in(file);
  BOOST_TEST_REQUIRE(in.good(), "cannot read " << file);
  std::string line;
  while (std::getline(in, line))
  {
    if (line.empty())
      continue;
    if (line[0] == '#')
    {
      auto pos = line.find('=');
      ref.meta[line.substr(2, pos - 2)] = line.substr(pos + 1);
      continue;
    }
    std::istringstream s(line);
    std::size_t index = 0;
    std::string lat, lon, value;
    s >> index >> lat >> lon >> value;
    BOOST_TEST_REQUIRE(index == ref.points.size());
    ref.points.push_back({std::stod(lat), std::stod(lon),
                          value == "nan" ? std::nan("") : std::stod(value)});
  }
  return ref;
}

std::vector<std::string> fixtureNames()
{
  std::vector<std::string> names;
  for (const auto &entry : std::filesystem::directory_iterator(DIR))
  {
    if (entry.path().extension() == ".ref")
      names.push_back(entry.path().stem().string());
  }
  std::sort(names.begin(), names.end());
  return names;
}

double lonDiff(double a, double b)
{
  double d = std::fmod(std::fabs(a - b), 360.0);
  return std::min(d, 360.0 - d);
}

T::GridProjection expectedProjection(const std::string &gridType)
{
  static const std::map<std::string, T::GridProjection> projections = {
      {"regular_ll", T::GridProjectionValue::LatLon},
      {"rotated_ll", T::GridProjectionValue::RotatedLatLon},
      {"polar_stereographic", T::GridProjectionValue::PolarStereographic},
      {"lambert", T::GridProjectionValue::LambertConformal},
      {"mercator", T::GridProjectionValue::Mercator},
      {"lambert_azimuthal_equal_area", T::GridProjectionValue::LambertAzimuthalEqualArea},
      {"regular_gg", T::GridProjectionValue::Gaussian},
      {"reduced_gg", T::GridProjectionValue::Gaussian}};
  auto it = projections.find(gridType);
  BOOST_TEST_REQUIRE((it != projections.end()), "unknown gridType " << gridType);
  return it->second;
}

// Grid spacing (km) of the projected fixtures written by synthetic/make_synthetic.cpp,
// zero for grids whose cell size is in degrees
double expectedMetricCellSize(const std::string &gridType)
{
  static const std::map<std::string, double> sizes = {{"polar_stereographic", 50},
                                                       {"lambert", 50},
                                                       {"mercator", 100},
                                                       {"lambert_azimuthal_equal_area", 100}};
  auto it = sizes.find(gridType);
  return (it == sizes.end() ? 0 : it->second);
}

// Values are 16-bit packed by ecCodes; both decoders must agree to float precision
bool sameValue(double ref, T::ParamValue value)
{
  if (std::isnan(ref))
    return value == ParamValueMissing;
  return std::fabs(ref - value) <= 1e-4 * std::max(1.0, std::fabs(ref));
}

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

BOOST_AUTO_TEST_CASE(fixtures_exist)
{
  // Guard against the data driven cases below silently running over an empty directory
  BOOST_TEST(fixtureNames().size() >= 20U);
}

BOOST_DATA_TEST_CASE(decode, bdata::make(fixtureNames()), name)
{
  requireFixture(CONFIG);

  withFmiErrors(
      [&]
      {
        const Reference ref = readReference(DIR + "/" + name + ".ref");
        const auto &meta = ref.meta;
        const std::size_t n = ref.points.size();
        const bool reduced = (meta.at("gridType") == "reduced_gg");

        GRID::GridFile gf;
        gf.read(DIR + "/" + name + ".grib");
        BOOST_TEST_REQUIRE(gf.getNumberOfMessages() == 1U);
        GRID::Message *msg = gf.getMessageByIndex(0);

        // ---- Metadata ----

        BOOST_TEST(msg->getGridProjection() == expectedProjection(meta.at("gridType")));
        BOOST_TEST(msg->getGridOriginalValueCount() == n);
        BOOST_TEST(msg->getForecastTime() == "20260101T180000");

        // The fixtures are all 2 metre temperature. (No newbase id: T-K maps to newbase
        // Temperature only via a unit conversion.)
        BOOST_TEST(std::string(msg->getFmiParameterName()) == "T-K");
        BOOST_TEST(msg->getGridParameterLevel() == 2);

        T::Dimensions d = msg->getGridDimensions();
        if (!reduced)
        {
          BOOST_TEST(d.nx() == std::stoul(meta.at("Ni")));
          BOOST_TEST(d.ny() == std::stoul(meta.at("Nj")));
        }

        // ---- Metric cell size, reported in kilometres for all projected grids ----

        const auto cellSize = expectedMetricCellSize(meta.at("gridType"));
        double cellWidth = 0;
        double cellHeight = 0;
        BOOST_TEST(msg->getGridMetricCellSize(cellWidth, cellHeight) == (cellSize > 0));
        if (cellSize > 0)
        {
          BOOST_TEST(std::fabs(cellWidth - cellSize) < 1e-6, "cell width " << cellWidth << " km");
          BOOST_TEST(std::fabs(cellHeight - cellSize) < 1e-6, "cell height " << cellHeight << " km");
        }

        // ---- Corners in the WGS84 world mercator projection ----

        if (!reduced)
        {
          T::Coordinate ll[4];
          T::Coordinate m[4];
          BOOST_TEST_REQUIRE(msg->getGridLatLonArea(ll[0], ll[1], ll[2], ll[3]));
          BOOST_TEST_REQUIRE(msg->getGridMetricArea(m[0], m[1], m[2], m[3]));
          for (int k = 0; k < 4; k++)
          {
            // Metres per degree at the equator; the longitude may be given as 0..360
            const double degree = 6378137.0 * 3.14159265358979323846 / 180;
            BOOST_TEST(lonDiff(m[k].x() / degree, ll[k].x()) < 1e-5,
                       "corner " << k << ": longitude " << ll[k].x() << " has x " << m[k].x());
          }
        }

        // ---- Values in storage order ----

        T::ParamValue_vec original;
        msg->getGridOriginalValueVector(original);
        BOOST_TEST_REQUIRE(original.size() == n);
        std::size_t bad = 0;
        for (std::size_t k = 0; k < n; k++)
        {
          if (!sameValue(ref.points[k].value, original[k]) && bad++ < 5)
            BOOST_ERROR("original value " << k << ": grid-files " << original[k] << ", ecCodes "
                                          << ref.points[k].value);
        }
        BOOST_TEST(bad == 0U, bad << " original values differ");

        if (reduced)
          return;  // reduced grids have no (i,j) storage index mapping

        // ---- Grid point -> storage index, coordinates and value ----

        bad = 0;
        for (uint j = 0; j < d.ny(); j++)
        {
          for (uint i = 0; i < d.nx(); i++)
          {
            const int idx = msg->getGridOriginalValueIndex(i, j);
            if (idx < 0 || static_cast<std::size_t>(idx) >= n)
            {
              if (bad++ < 5)
                BOOST_ERROR("grid point (" << i << "," << j << ") has no storage index");
              continue;
            }
            const auto &p = ref.points[idx];

            double lat = 0;
            double lon = 0;
            bool ok = msg->getGridLatLonCoordinatesByGridPoint(i, j, lat, lon);
            if (!ok || std::fabs(lat - p.lat) > 1e-3 || lonDiff(lon, p.lon) > 1e-3)
            {
              if (bad++ < 5)
                BOOST_ERROR("grid point (" << i << "," << j << ") -> index " << idx
                                           << ": grid-files " << lat << "," << lon
                                           << ", ecCodes " << p.lat << "," << p.lon);
              continue;
            }

            // The projection coordinates of the grid point must convert back to the same place
            double x = 0;
            double y = 0;
            double lat2 = 0;
            double lon2 = 0;
            ok = msg->getGridOriginalCoordinatesByGridPoint(i, j, x, y) &&
                 msg->getGridLatLonCoordinatesByOriginalCoordinates(x, y, lat2, lon2);
            if (!ok || std::fabs(lat2 - p.lat) > 1e-3 || lonDiff(lon2, p.lon) > 1e-3)
            {
              if (bad++ < 5)
                BOOST_ERROR("grid point (" << i << "," << j << ") original coordinates " << x << ","
                                           << y << " -> grid-files " << lat2 << "," << lon2
                                           << ", ecCodes " << p.lat << "," << p.lon);
              continue;
            }

            T::ParamValue value = msg->getGridValueByGridPoint(i, j);
            if (!sameValue(p.value, value) && bad++ < 5)
              BOOST_ERROR("grid point (" << i << "," << j << ") value " << value << ", ecCodes "
                                         << p.value);
          }
        }
        BOOST_TEST(bad == 0U, bad << " grid point checks failed");

        // ---- Coordinates -> grid point (inverse projection), away from the poles ----

        bad = 0;
        for (uint j = 0; j < d.ny(); j++)
        {
          for (uint i = 0; i < d.nx(); i++)
          {
            const auto &p = ref.points[msg->getGridOriginalValueIndex(i, j)];
            if (std::fabs(p.lat) > 89)
              continue;
            double gi = -1;
            double gj = -1;
            bool ok = msg->getGridPointByLatLonCoordinatesNoCache(p.lat, p.lon, gi, gj);
            if (!ok || std::fabs(gi - i) > 1e-3 || std::fabs(gj - j) > 1e-3)
            {
              if (bad++ < 5)
                BOOST_ERROR("latlon " << p.lat << "," << p.lon << " -> grid point " << gi << ","
                                      << gj << ", expected " << i << "," << j);
            }
          }
        }
        BOOST_TEST(bad == 0U, bad << " inverse projection checks failed");
      });
}

// A copy of a message must have the same grid as the original

BOOST_DATA_TEST_CASE(copy, bdata::make(fixtureNames()), name)
{
  requireFixture(CONFIG);

  withFmiErrors(
      [&]
      {
        GRID::GridFile gf;
        gf.read(DIR + "/" + name + ".grib");
        BOOST_TEST_REQUIRE(gf.getNumberOfMessages() == 1U);
        auto *msg = gf.getMessageByIndex(0);
        BOOST_TEST_REQUIRE(msg != nullptr);

        std::unique_ptr<GRID::Message> duplicate;
        if (auto *grib1 = dynamic_cast<GRIB1::Message *>(msg))
          duplicate.reset(new GRIB1::Message(*grib1));
        else if (auto *grib2 = dynamic_cast<GRIB2::Message *>(msg))
          duplicate.reset(new GRIB2::Message(*grib2));
        BOOST_TEST_REQUIRE(duplicate.get() != nullptr);

        BOOST_TEST(duplicate->getGridOriginalValueCount() == msg->getGridOriginalValueCount());
        BOOST_TEST(duplicate->getGridRowCount() == msg->getGridRowCount());
        BOOST_TEST(duplicate->getGridColumnCount() == msg->getGridColumnCount());

        if (name.find("reduced_gg") != std::string::npos)
          return;

        // Also when the spatial reference comes from the cache of the grid geometries
        BOOST_TEST(duplicate->getProj4() == msg->getProj4());
        BOOST_TEST(!duplicate->getProj4().empty());

        const auto d = msg->getGridDimensions();
        std::size_t bad = 0;
        for (uint j = 0; j < d.ny(); j++)
        {
          for (uint i = 0; i < d.nx(); i++)
          {
            double lat = 0;
            double lon = 0;
            double lat2 = 0;
            double lon2 = 0;
            BOOST_TEST_REQUIRE(msg->getGridLatLonCoordinatesByGridPoint(i, j, lat, lon));
            bool ok = duplicate->getGridLatLonCoordinatesByGridPoint(i, j, lat2, lon2);
            if (!ok || std::fabs(lat - lat2) > 1e-9 || lonDiff(lon, lon2) > 1e-9)
            {
              if (bad++ < 5)
                BOOST_ERROR("grid point (" << i << "," << j << "): original " << lat << "," << lon
                                           << ", copy " << lat2 << "," << lon2);
              continue;
            }

            double x = 0;
            double y = 0;
            double gi = -1;
            double gj = -1;
            ok = duplicate->getGridOriginalCoordinatesByGridPoint(i, j, x, y) &&
                 duplicate->getGridPointByOriginalCoordinates(x, y, gi, gj);
            if (!ok || std::fabs(gi - i) > 1e-3 || std::fabs(gj - j) > 1e-3)
            {
              if (bad++ < 5)
                BOOST_ERROR("copy: original coordinates " << x << "," << y << " -> grid point "
                                                          << gi << "," << gj << ", expected " << i
                                                          << "," << j);
            }
          }
        }
        BOOST_TEST(bad == 0U, bad << " grid point checks of the copy failed");
      });
}

// Equatorial azimuthal equidistant grid (GRIB2 template 3.110): the tangency point is given in
// microdegrees, 54.9N 27.5E in the fixture. The grid has no coordinates in grid-files or in
// ecCodes, so the fixture has no reference file. It has no geometry string either and must
// still not get the cached spatial reference of the Gaussian fixtures read before it.

BOOST_AUTO_TEST_CASE(azimuthal_equidistant_projection)
{
  requireFixture(CONFIG);

  withFmiErrors(
      []
      {
        GRID::GridFile gg;
        gg.read(DIR + "/grib2_regular_gg.grib");
        BOOST_TEST_REQUIRE(gg.getMessageByIndex(0) != nullptr);

        GRID::GridFile gf;
        gf.read(DIR + "/grib2_azimuthal_equidistant.grib");
        BOOST_TEST_REQUIRE(gf.getNumberOfMessages() == 1U);
        auto *msg = gf.getMessageByIndex(0);
        BOOST_TEST_REQUIRE(msg != nullptr);

        const std::string wkt = msg->getWKT();
        BOOST_TEST(wkt.find("PROJECTION[\"Azimuthal_Equidistant\"]") != std::string::npos, wkt);
        BOOST_TEST(wkt.find("PARAMETER[\"latitude_of_center\",54.9]") != std::string::npos, wkt);
        BOOST_TEST(wkt.find("PARAMETER[\"longitude_of_center\",27.5]") != std::string::npos, wkt);

        // ... and a Gaussian grid read after it is still a latlon grid
        GRID::GridFile gg2;
        gg2.read(DIR + "/grib2_regular_gg.grib");
        auto *msg2 = gg2.getMessageByIndex(0);
        BOOST_TEST_REQUIRE(msg2 != nullptr);
        const std::string wkt2 = msg2->getWKT();
        BOOST_TEST(wkt2.find("PROJECTION") == std::string::npos, wkt2);
      });
}

// Grids with the same geometry string but different projections must not share a cached
// spatial reference: two transverse Mercator grids which differ only in the scale factor

BOOST_AUTO_TEST_CASE(spatial_reference_of_grids_with_the_same_geometry_string)
{
  withFmiErrors(
      []
      {
        std::string wkt[2];
        std::string geometry[2];
        const float scale[2] = {0.9996F, 1.0F};
        for (int k = 0; k < 2; k++)
        {
          GRIB2::TransverseMercatorImpl def;
          GRIB2::ScanningModeSettings scanningMode;
          scanningMode.setScanningMode(0x40);
          def.setScanningMode(scanningMode);
          def.setScaleFactorAtReferencePoint(scale[k]);
          def.setNi(T::UInt32_opt(20));
          def.setNj(T::UInt32_opt(30));
          def.setLatitudeOfReferencePoint(T::Int32_opt(0));
          def.setLongitudeOfReferencePoint(T::Int32_opt(21000000));
          def.setDi(T::UInt32_opt(1000000));
          def.setDj(T::UInt32_opt(1000000));
          def.setXR(T::Int32_opt(50000000));
          def.setYR(T::Int32_opt(0));
          def.setEarthSemiMajor(6378137.0);
          def.setEarthSemiMinor(6356752.314140);
          def.initSpatialReference();
          geometry[k] = def.getGridGeometryString();
          wkt[k] = def.getWKT();
        }
        BOOST_TEST(geometry[0] == geometry[1]);
        BOOST_TEST(wkt[0].find("PARAMETER[\"scale_factor\",0.9996]") != std::string::npos, wkt[0]);
        BOOST_TEST(wkt[1].find("PARAMETER[\"scale_factor\",1]") != std::string::npos, wkt[1]);
      });
}

// The coordinates of a grid position (a grid point given with decimals) of a rotated grid

BOOST_DATA_TEST_CASE(rotated_grid_position,
                     bdata::make({"grib1_rotated_ll", "grib2_rotated_ll"}),
                     name)
{
  requireFixture(CONFIG);

  withFmiErrors(
      [&]
      {
        GRID::GridFile gf;
        gf.read(DIR + "/" + name + ".grib");
        auto *msg = gf.getMessageByIndex(0);
        BOOST_TEST_REQUIRE(msg != nullptr);

        const auto d = msg->getGridDimensions();
        for (uint j = 0; j < d.ny(); j += d.ny() - 1)
        {
          for (uint i = 0; i < d.nx(); i += d.nx() - 1)
          {
            double lat = 0;
            double lon = 0;
            double lat2 = 0;
            double lon2 = 0;
            BOOST_TEST_REQUIRE(msg->getGridLatLonCoordinatesByGridPoint(i, j, lat, lon));
            BOOST_TEST_REQUIRE(msg->getGridLatLonCoordinatesByGridPosition(i, j, lat2, lon2));
            BOOST_TEST(std::fabs(lat - lat2) < 1e-9,
                       "grid position " << i << "," << j << ": latitude " << lat2 << ", expected "
                                        << lat);
            BOOST_TEST(lonDiff(lon, lon2) < 1e-9,
                       "grid position " << i << "," << j << ": longitude " << lon2
                                        << ", expected " << lon);
          }
        }
      });
}

// GRIB1 product definition section: octets 22-23 and octet 24 are separate fields

BOOST_AUTO_TEST_CASE(grib1_number_included_in_average)
{
  withFmiErrors(
      []
      {
        GRIB1::ProductSection section;
        section.setNumberIncludedInAverage(12);
        section.setNumberMissingFromAveragesOrAccumulations(3);
        BOOST_TEST(section.getNumberIncludedInAverage() == 12U);
        BOOST_TEST(int(section.getNumberMissingFromAveragesOrAccumulations()) == 3);
      });
}

// GRIB1 Lambert conformal: a negative LoV (millidegrees) is set as the same angle in 0..360 degrees

BOOST_AUTO_TEST_CASE(grib1_lambert_negative_lov)
{
  withFmiErrors(
      []
      {
        GRIB1::LambertConformalImpl impl;
        BOOST_TEST(impl.setProperty(GRIB1::Property::GridSection::LambertConformal::LoV, -10000));
        Int64 value = 0;
        BOOST_TEST(impl.getProperty(GRIB1::Property::GridSection::LambertConformal::LoV, value));
        BOOST_TEST(value == 350000);
      });
}

// The modified values inside a polygon are those of the single grid points, bit for bit, for
// constant, parameterless and grid parameter operations, packed and global fields included
BOOST_DATA_TEST_CASE(modified_polygon_values_equal_the_grid_point_values,
                     bdata::make({"grib2_regular_ll_complex", "grib2_regular_ll_bitmap_jpeg",
                                  "grib2_regular_ll_ccsds", "grib2_regular_ll_global",
                                  "grib1_regular_ll_bitmap"}),
                     name)
{
  requireFixture(CONFIG);

  withFmiErrors(
      [&]
      {
        GRID::GridFile gf;
        gf.read(DIR + "/" + name + ".grib");
        auto *msg = gf.getMessageByIndex(0);
        BOOST_TEST_REQUIRE(msg != nullptr);

        const uint cols = msg->getGridWidth();
        const uint rows = msg->getGridHeight();
        double_vec none;
        double_vec ten = {10};
        double_vec gridParameters;
        for (uint k = 0; k < cols * rows; k++)
          gridParameters.push_back(k % 7 == 0 ? ParamValueMissing : 0.25 * k);

        const std::vector<std::pair<uint, double_vec *>> cases = {
            {GRID::Operation::ADD, &ten},         {GRID::Operation::DIV, &ten},
            {GRID::Operation::ABS, &none},        {GRID::Operation::K2F, &none},
            {GRID::Operation::RAD2DEG, &none},    {GRID::Operation::GRID_ADD, &gridParameters},
            {GRID::Operation::GRID_HYPOT, &gridParameters}};

        // The whole grid, and twice its width for a global grid
        const double w = (msg->isGridGlobal() ? 2.0 * cols : cols);
        std::vector<T::Coordinate> polygon = {
            {-0.5, -0.5}, {-0.5, rows - 0.5}, {w - 0.5, rows - 0.5}, {w - 0.5, -0.5}, {-0.5, -0.5}};

        for (const auto &c : cases)
        {
          T::GridValueList list;
          msg->getGridValueListByPolygon(T::CoordinateTypeValue::GRID_COORDINATES, polygon,
                                         c.first, *c.second, list);
          BOOST_TEST_REQUIRE(list.getLength() >= cols * rows);
          std::size_t bad = 0;
          for (uint t = 0; t < list.getLength(); t++)
          {
            const T::GridValue *v = list.getGridValuePtrByIndex(t);
            const auto single = msg->getGridValueByGridPoint(v->mX, v->mY, c.first, *c.second);
            if (std::memcmp(&single, &v->mValue, sizeof(single)) != 0)
              bad++;
          }
          BOOST_TEST(bad == 0U, "operation " << c.first << ": " << bad << " values differ");
        }
      });
}

// The values of a polygon with a value modification are read from the value cache of a packed
// field in one batch: the number of value cache reads (each takes the cache lock once) does not
// grow with the number of points
BOOST_AUTO_TEST_CASE(modified_polygon_values_are_read_from_the_value_cache_at_once)
{
  requireFixture(CONFIG);

  withFmiErrors(
      [&]
      {
        GRID::GridFile gf;
        gf.read(DIR + "/grib2_regular_ll_complex.grib");
        auto *msg = gf.getMessageByIndex(0);
        BOOST_TEST_REQUIRE(msg != nullptr);

        const uint cols = msg->getGridWidth();
        const uint rows = msg->getGridHeight();
        BOOST_TEST_REQUIRE(cols * rows >= 100U);

        // Decode the field into the value cache
        T::ParamValue_vec all;
        msg->getGridValueVector(all);

        auto cacheReads = []()
        {
          Fmi::Cache::CacheStatistics statistics;
          GRID::valueCache.getCacheStats(statistics);
          const auto &stats = statistics.at("Grid-files::gridData_cache");
          return stats.hits + stats.misses;
        };

        std::vector<T::Coordinate> polygon = {{-0.5, -0.5},
                                              {-0.5, rows - 0.5},
                                              {cols - 0.5, rows - 0.5},
                                              {cols - 0.5, -0.5},
                                              {-0.5, -0.5}};
        double_vec ten = {10};

        const auto before = cacheReads();
        T::GridValueList list;
        msg->getGridValueListByPolygon(T::CoordinateTypeValue::GRID_COORDINATES, polygon,
                                       GRID::Operation::ADD, ten, list);
        const auto reads = cacheReads() - before;

        BOOST_TEST_REQUIRE(list.getLength() == cols * rows);
        BOOST_TEST(reads >= 1U, "the values were expected to come from the value cache");
        BOOST_TEST(reads <= 2U, reads << " value cache reads for " << list.getLength() << " points");
      });
}

// Asking for a message which does not exist must not lose the messages of the file

BOOST_AUTO_TEST_CASE(unknown_message_index)
{
  requireFixture(CONFIG);

  withFmiErrors(
      []
      {
        GRID::GridFile gf;
        gf.read(DIR + "/grib2_regular_ll_simple.grib");
        BOOST_TEST_REQUIRE(gf.getNumberOfMessages() == 1U);
        auto *msg = gf.getMessageByIndex(0);
        BOOST_TEST_REQUIRE(msg != nullptr);

        BOOST_TEST(gf.getMessageByIndex(1) == nullptr);
        BOOST_TEST(gf.getNumberOfMessages() == 1U);
        BOOST_TEST(gf.getMessageByIndex(0) == msg);
      });
}

// GRIB1 second order packing: group lengths whose sum overflows 32 bits must be rejected. Two
// groups of 0x80000000 values without second order values used to be written far past the values.

BOOST_AUTO_TEST_CASE(grib1_second_order_group_lengths_overflow)
{
  requireFixture(CONFIG);

  std::ifstream in(DIR + "/grib1_regular_ll_second_order.grib", std::ios::binary);
  std::string grib((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  BOOST_TEST_REQUIRE(grib.size() == 420U);

  // The data section starts at 92 and its packed data (octet 22) at 113: no bits for the widths,
  // 32 bits for the lengths, and the lengths of the three groups at octet NL = 34
  const std::size_t data = 92 + 21;
  BOOST_TEST_REQUIRE(int(grib[data + 1]) == 7);
  BOOST_TEST_REQUIRE(int(grib[data + 3]) == 34);
  grib[data] = 0;
  grib[data + 1] = 32;
  const unsigned char lengths[12] = {0x80, 0, 0, 0, 0x80, 0, 0, 0, 0, 0, 0, 0};
  for (int i = 0; i < 12; i++)
    grib[data + 12 + i] = static_cast<char>(lengths[i]);

  TempFile tmp(grib, "grib1secondorder");
  GRID::GridFile gf;
  gf.read(tmp.name());
  auto *msg = gf.getMessageByIndex(0);
  BOOST_TEST_REQUIRE(msg != nullptr);
  // A decoding error is printed and no values are returned
  T::ParamValue_vec values;
  msg->getGridValueVector(values);
  BOOST_TEST(values.empty());
}

// IEEE packing: a bitmap shorter than the grid must be rejected as with the other packings. Here
// the bitmap section has one octet of bitmap for 192 grid points, and the rest of the "bitmap"
// used to be read from the data section which follows it.

BOOST_AUTO_TEST_CASE(grib2_ieee_short_bitmap)
{
  requireFixture(CONFIG);

  std::ifstream in(DIR + "/grib2_regular_ll_bitmap_ieee.grib", std::ios::binary);
  std::string grib((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  BOOST_TEST_REQUIRE(grib.size() == 850U);

  // Section 6 is at 155 and has 30 octets: keep its first seven
  const std::size_t bms = 155;
  BOOST_TEST_REQUIRE(int(grib[bms + 3]) == 30);
  BOOST_TEST_REQUIRE(int(grib[bms + 4]) == 6);
  grib.erase(bms + 7, 23);
  grib[bms + 3] = 7;
  const std::size_t length = grib.size();
  grib[14] = static_cast<char>(length >> 8);
  grib[15] = static_cast<char>(length & 0xFF);

  TempFile tmp(grib, "grib2ieee");
  GRID::GridFile gf;
  gf.read(tmp.name());
  auto *msg = gf.getMessageByIndex(0);
  BOOST_TEST_REQUIRE(msg != nullptr);

  // A decoding error is printed and no values are returned
  T::ParamValue_vec values;
  msg->getGridValueVector(values);
  BOOST_TEST(values.empty());
}

// The same file id and message index can name another message: after a switch of the content
// source (the file ids of the other Redis) or when a deleted file is added again. The value
// caches must give the values of the message asked for, also when the first message object no
// longer exists.

BOOST_AUTO_TEST_CASE(value_caches_of_a_file_id_naming_another_file)
{
  requireFixture(CONFIG);

  withFmiErrors(
      []
      {
        const short linear = T::AreaInterpolationMethod::Linear;
        double_vec none;
        std::vector<T::Coordinate> coords = {T::Coordinate(20.3, 60.2),
                                             T::Coordinate(21.4, 61.7)};
        const T::FileId fileId = 876543210;

        auto byCoordinates = [&](GRID::Message *msg)
        {
          T::ParamValue_vec values;
          msg->getGridValueVectorByCoordinateList(T::CoordinateTypeValue::LATLON_COORDINATES,
                                                  coords, linear, 0, none, values);
          return values;
        };
        auto whole = [&](GRID::Message *msg)
        {
          T::ParamValue_vec values;
          msg->getGridValueVectorWithCaching(values);
          return values;
        };
        auto direct = [&](GRID::Message *msg)
        {
          T::ParamValue_vec values;
          msg->getGridValueVectorByLatLonCoordinateList(coords, linear, 0, none, values);
          return values;
        };
        auto directWhole = [&](GRID::Message *msg)
        {
          T::ParamValue_vec values;
          msg->getGridValueVector(values);
          return values;
        };

        // Both files alive (the old one still used by a request in flight)
        GRID::GridFile gfA;
        gfA.read(DIR + "/grib1_regular_ll.grib");
        gfA.setFileId(fileId);
        GRID::GridFile gfB;
        gfB.read(DIR + "/grib1_regular_ll_negative_decimal_scale.grib");
        gfB.setFileId(fileId);
        auto *msgA = gfA.getMessageByIndex(0);
        auto *msgB = gfB.getMessageByIndex(0);
        BOOST_TEST_REQUIRE(msgA != nullptr);
        BOOST_TEST_REQUIRE(msgB != nullptr);
        BOOST_TEST_REQUIRE((direct(msgA) != direct(msgB)));
        BOOST_TEST_REQUIRE((directWhole(msgA) != directWhole(msgB)));

        BOOST_TEST(byCoordinates(msgA) == direct(msgA), boost::test_tools::per_element());
        BOOST_TEST(whole(msgA) == directWhole(msgA), boost::test_tools::per_element());
        BOOST_TEST(byCoordinates(msgB) == direct(msgB), boost::test_tools::per_element());
        BOOST_TEST(whole(msgB) == directWhole(msgB), boost::test_tools::per_element());
        BOOST_TEST(byCoordinates(msgA) == direct(msgA), boost::test_tools::per_element());

        // The first file is gone before the other one is read
        T::ParamValue_vec expected;
        T::ParamValue_vec expectedWhole;
        {
          GRID::GridFile gfC;
          gfC.read(DIR + "/grib1_regular_ll_negative_decimal_scale.grib");
          expected = direct(gfC.getMessageByIndex(0));
          expectedWhole = directWhole(gfC.getMessageByIndex(0));
        }
        for (int i = 0; i < 5; i++)
        {
          T::ParamValue_vec cachedValues;
          T::ParamValue_vec cachedWhole;
          {
            auto gf = std::make_unique<GRID::GridFile>();
            gf->read(DIR + "/grib1_regular_ll.grib");
            gf->setFileId(fileId + 1);
            byCoordinates(gf->getMessageByIndex(0));
            whole(gf->getMessageByIndex(0));
          }
          auto gf = std::make_unique<GRID::GridFile>();
          gf->read(DIR + "/grib1_regular_ll_negative_decimal_scale.grib");
          gf->setFileId(fileId + 1);
          BOOST_TEST(byCoordinates(gf->getMessageByIndex(0)) == expected,
                     boost::test_tools::per_element());
          BOOST_TEST(whole(gf->getMessageByIndex(0)) == expectedWhole,
                     boost::test_tools::per_element());
        }
      });
}

// A reduced Gaussian grid has no column count, but it has a spatial reference

BOOST_DATA_TEST_CASE(reduced_gaussian_proj4,
                     bdata::make(std::vector<std::string>{"grib1_reduced_gg", "grib1_reduced_gg_pv",
                                                          "grib2_reduced_gg"}),
                     name)
{
  requireFixture(CONFIG);

  withFmiErrors(
      [&]
      {
        GRID::GridFile gf;
        gf.read(DIR + "/" + name + ".grib");
        auto *msg = gf.getMessageByIndex(0);
        BOOST_TEST_REQUIRE(msg != nullptr);

        std::string proj4;
        BOOST_CHECK_NO_THROW(proj4 = msg->getProj4());
        BOOST_TEST(proj4.find("+proj=longlat") != std::string::npos, proj4);
      });
}

// Transverse Mercator (GRIB2 template 3.12). ecCodes has no coordinates for the grid type, so
// the fixture has no reference file. The expected corners are from PROJ:
//
//   echo 200000 6600000 | proj -I -f %.7f +proj=tmerc +lat_0=0 +lon_0=27 +k=1 +x_0=500000 +ellps=WGS84
//
// The scale factor at the central meridian is one (Gauss-Krueger) and not 0.9996 as in UTM,
// which would move the corners 2.6 - 2.8 km to the north.

BOOST_AUTO_TEST_CASE(transverse_mercator)
{
  requireFixture(CONFIG);

  withFmiErrors(
      []
      {
        GRID::GridFile gf;
        gf.read(DIR + "/grib2_transverse_mercator.grib");
        BOOST_TEST_REQUIRE(gf.getNumberOfMessages() == 1U);
        auto *msg = gf.getMessageByIndex(0);
        BOOST_TEST_REQUIRE(msg != nullptr);

        BOOST_TEST(msg->getGridProjection() == T::GridProjectionValue::TransverseMercator);
        const auto d = msg->getGridDimensions();
        BOOST_TEST_REQUIRE(d.nx() == 14U);
        BOOST_TEST_REQUIRE(d.ny() == 10U);

        T::ParamValue_vec values;
        msg->getGridOriginalValueVector(values);
        BOOST_TEST_REQUIRE(values.size() == 140U);
        BOOST_TEST(std::fabs(values[0] - 250.0) < 1e-2);

        struct Corner
        {
          uint i;
          uint j;
          double x;
          double y;
          double lat;
          double lon;
        };
        const Corner corners[] = {{0, 0, 200000, 6600000, 59.4075989, 21.7141854},
                                  {13, 0, 850000, 6600000, 59.3690750, 33.1612967},
                                  {0, 9, 200000, 7050000, 63.4262700, 20.9852583},
                                  {13, 9, 850000, 7050000, 63.3807813, 34.0088503}};

        for (const auto &c : corners)
        {
          BOOST_TEST_CONTEXT("grid point " << c.i << "," << c.j)
          {
            double x = 0;
            double y = 0;
            BOOST_TEST(msg->getGridOriginalCoordinatesByGridPoint(c.i, c.j, x, y));
            BOOST_TEST(std::fabs(x - c.x) < 1e-3, "x " << x);
            BOOST_TEST(std::fabs(y - c.y) < 1e-3, "y " << y);

            double lat = 0;
            double lon = 0;
            BOOST_TEST(msg->getGridLatLonCoordinatesByGridPoint(c.i, c.j, lat, lon));
            BOOST_TEST(std::fabs(lat - c.lat) < 1e-5, "latitude " << lat << ", PROJ " << c.lat);
            BOOST_TEST(lonDiff(lon, c.lon) < 1e-5, "longitude " << lon << ", PROJ " << c.lon);

            double gi = -1;
            double gj = -1;
            BOOST_TEST(msg->getGridPointByLatLonCoordinatesNoCache(c.lat, c.lon, gi, gj));
            BOOST_TEST(std::fabs(gi - c.i) < 1e-3, "column " << gi);
            BOOST_TEST(std::fabs(gj - c.j) < 1e-3, "row " << gj);
          }
        }
      });
}

// Rotated and stretched Gaussian grids (GRIB2 templates 3.41 - 3.43) have no coordinates in
// grid-files, but the grid size and the values must be right. The fixtures have the field of
// grib2_regular_gg (32 x 16 points) and no reference files of their own.

BOOST_DATA_TEST_CASE(rotated_and_stretched_gaussian,
                     bdata::make({"grib2_rotated_gg", "grib2_stretched_gg",
                                  "grib2_stretched_rotated_gg"}),
                     name)
{
  requireFixture(CONFIG);

  withFmiErrors(
      [&]
      {
        const Reference ref = readReference(DIR + "/grib2_regular_gg.ref");
        BOOST_TEST_REQUIRE(ref.points.size() == 512U);

        GRID::GridFile gf;
        gf.read(DIR + "/" + name + ".grib");
        BOOST_TEST_REQUIRE(gf.getNumberOfMessages() == 1U);
        auto *msg = gf.getMessageByIndex(0);
        BOOST_TEST_REQUIRE(msg != nullptr);

        const auto d = msg->getGridDimensions();
        BOOST_TEST(d.nx() == 32U);
        BOOST_TEST(d.ny() == 16U);
        BOOST_TEST(msg->getGridColumnCount() == 32U);
        BOOST_TEST(msg->getGridRowCount() == 16U);
        BOOST_TEST(msg->getGridOriginalValueCount() == 512U);

        T::ParamValue_vec values;
        msg->getGridOriginalValueVector(values);
        BOOST_TEST_REQUIRE(values.size() == 512U);
        std::size_t bad = 0;
        for (std::size_t k = 0; k < values.size(); k++)
        {
          if (!sameValue(ref.points[k].value, values[k]))
            bad++;
        }
        BOOST_TEST(bad == 0U, bad << " values differ");

        // The last point of the grid
        BOOST_TEST(sameValue(ref.points[511].value, msg->getGridValueByGridPoint(31, 15)));
      });
}

// A point outside the grid in the j direction must not be accepted because of its i position

BOOST_DATA_TEST_CASE(point_outside_latlon_grid,
                     bdata::make({"grib1_regular_ll", "grib2_regular_ll_simple"}),
                     name)
{
  requireFixture(CONFIG);

  withFmiErrors(
      [&]
      {
        GRID::GridFile gf;
        gf.read(DIR + "/" + name + ".grib");
        auto *msg = gf.getMessageByIndex(0);
        BOOST_TEST_REQUIRE(msg != nullptr);

        // 16 x 12 points from 18E 58N in steps of one degree: 30E is column 12
        BOOST_TEST_REQUIRE(msg->getGridRowCount() == 12U);
        double i = 0;
        double j = 0;
        BOOST_TEST(msg->getGridPointByOriginalCoordinates(30.0, 60.0, i, j));
        BOOST_TEST(!msg->getGridPointByOriginalCoordinates(29.0, 80.0, i, j));
        BOOST_TEST(!msg->getGridPointByOriginalCoordinates(30.0, 80.0, i, j));
      });
}

// GRIB2 probability forecasts (templates 4.5 and 4.9): the probability fields are properties

BOOST_DATA_TEST_CASE(grib2_probability_properties, bdata::make({5, 9}), templateNumber)
{
  withFmiErrors(
      [&]
      {
        using Probability = GRIB2::Property::ProductSection::ProbabilitySettings;

        GRIB2::ProductSection section;
        section.setProductDefinition(templateNumber);

        Int64 expected = 1;
        for (uint id = Probability::FirstProperty; id <= Probability::LastProperty; id++)
        {
          BOOST_TEST(section.setProperty(id, expected), "property " << id << " is not set");
          Int64 value = -1;
          BOOST_TEST(section.getProperty(id, value), "property " << id << " is not found");
          BOOST_TEST(value == expected, "property " << id << " has the value " << value);
          expected++;
        }

        T::PropertySettingVec properties;
        section.getProperties(properties);
        expected = 1;
        for (uint id = Probability::FirstProperty; id <= Probability::LastProperty; id++)
        {
          std::size_t count = 0;
          for (const auto &property : properties)
          {
            if (property.propertyId == id)
            {
              count++;
              BOOST_TEST(property.propertyValue == std::to_string(expected));
            }
          }
          BOOST_TEST(count == 1U, "property " << id << " is listed " << count << " times");
          expected++;
        }
      });
}

// Value modification operations: operations without parameters work without parameters, missing
// values stay missing and whole numbers are their own ceiling

BOOST_AUTO_TEST_CASE(value_modification_operations)
{
  requireFixture(CONFIG);

  withFmiErrors(
      []
      {
        GRID::GridFile gf;
        gf.read(DIR + "/grib1_regular_ll_bitmap.grib");
        auto *msg = gf.getMessageByIndex(0);
        BOOST_TEST_REQUIRE(msg != nullptr);

        T::ParamValue_vec raw;
        msg->getGridValueVector(raw);
        const auto columns = msg->getGridColumnCount();
        BOOST_TEST_REQUIRE(raw.size() == 192U);
        BOOST_TEST_REQUIRE(raw[0] == ParamValueMissing);
        BOOST_TEST_REQUIRE(raw[1] != ParamValueMissing);

        double_vec none;
        double_vec ten = {10};

        struct Case
        {
          const char *name;
          uint operation;
          double_vec *parameters;
          double (*expected)(double);
        };
        const Case cases[] = {
            {"K2C", GRID::Operation::K2C, &none, [](double v) { return v - 273.15; }},
            {"NEG", GRID::Operation::NEG, &none, [](double v) { return -v; }},
            {"ABS", GRID::Operation::ABS, &none, [](double v) { return std::fabs(v); }},
            {"FLOOR", GRID::Operation::FLOOR, &none, [](double v) { return std::floor(v); }},
            {"ADD", GRID::Operation::ADD, &ten, [](double v) { return v + 10; }},
            {"MUL", GRID::Operation::MUL, &ten, [](double v) { return v * 10; }}};

        for (const auto &c : cases)
        {
          T::ParamValue_vec values;
          msg->getGridValueVector(c.operation, *c.parameters, values);
          BOOST_TEST_REQUIRE(values.size() == raw.size());
          std::size_t bad = 0;
          for (std::size_t k = 0; k < raw.size(); k++)
          {
            const auto single =
                msg->getGridValueByGridPoint(k % columns, k / columns, c.operation, *c.parameters);
            if (raw[k] == ParamValueMissing)
            {
              if (values[k] != ParamValueMissing || single != ParamValueMissing)
                bad++;
            }
            else if (std::fabs(values[k] - c.expected(raw[k])) > 1e-3 ||
                     std::fabs(single - c.expected(raw[k])) > 1e-3)
              bad++;
          }
          BOOST_TEST(bad == 0U, c.name << ": " << bad << " values are wrong");
        }

        // The NetCDF fixture has whole numbers: the first value is 270
        GRID::GridFile gf2;
        gf2.read(DIR + "/netcdf_latlon.nc");
        auto *msg2 = gf2.getMessageByIndex(0);
        BOOST_TEST_REQUIRE(msg2 != nullptr);
        T::ParamValue_vec raw2;
        T::ParamValue_vec ceiling;
        msg2->getGridValueVector(raw2);
        msg2->getGridValueVector(GRID::Operation::CEIL, none, ceiling);
        BOOST_TEST_REQUIRE(raw2.size() == 48U);
        BOOST_TEST(raw2[0] == 270);
        for (auto &value : raw2)
          value = std::ceil(value);
        BOOST_TEST(ceiling == raw2, boost::test_tools::per_element());
        BOOST_TEST(msg2->getGridValueByGridPoint(0, 0, GRID::Operation::CEIL, none) == 270);
      });
}

// The grid values inside a polygon path given in original coordinates are returned with their
// original coordinates (metres on a Lambert grid), as those inside a single polygon are

BOOST_AUTO_TEST_CASE(polygon_path_in_original_coordinates)
{
  requireFixture(CONFIG);

  withFmiErrors(
      []
      {
        GRID::GridFile gf;
        gf.read(DIR + "/grib2_lambert.grib");
        auto *msg = gf.getMessageByIndex(0);
        BOOST_TEST_REQUIRE(msg != nullptr);

        std::vector<T::Coordinate> polygon;
        for (auto p : {std::pair<int, int>{0, 0}, {0, 2}, {2, 2}, {2, 0}, {0, 0}})
        {
          double x = 0, y = 0;
          BOOST_TEST_REQUIRE(msg->getGridOriginalCoordinatesByGridPoint(p.first, p.second, x, y));
          polygon.emplace_back(x, y);
        }
        std::vector<std::vector<T::Coordinate>> path = {polygon};

        T::GridValueList byPolygon, byPath;
        msg->getGridValueListByPolygon(T::CoordinateTypeValue::ORIGINAL_COORDINATES, polygon,
                                       byPolygon);
        msg->getGridValueListByPolygonPath(T::CoordinateTypeValue::ORIGINAL_COORDINATES, path,
                                           byPath);
        BOOST_TEST_REQUIRE(byPolygon.getLength() >= 4U);
        BOOST_TEST_REQUIRE(byPath.getLength() == byPolygon.getLength());
        for (uint t = 0; t < byPolygon.getLength(); t++)
        {
          const T::GridValue *a = byPolygon.getGridValuePtrByIndex(t);
          const T::GridValue *b = byPath.getGridValuePtrByIndex(t);
          BOOST_TEST(b->mX == a->mX);
          BOOST_TEST(b->mY == a->mY);
          BOOST_TEST(b->mValue == a->mValue);
        }
      });
}

// GRIB1 rotated latlon grid whose direction increments are not given (all bits set): the
// increments come from the first and last grid points, and the grid is not a global one

BOOST_AUTO_TEST_CASE(grib1_rotated_latlon_increments_not_given)
{
  requireFixture(CONFIG);

  const std::string fixture = DIR + "/grib1_rotated_ll.grib";
  std::ifstream in(fixture, std::ios::binary);
  std::string grib((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  BOOST_TEST_REQUIRE(grib.size() > 100U);

  // The grid description section follows the indicator (8 octets) and product sections
  const std::size_t gds = 8 + static_cast<unsigned char>(grib[10]);
  BOOST_TEST_REQUIRE(int(grib[gds + 5]) == 10);  // rotated latlon
  grib[gds + 16] &= 0x7F;                         // octet 17: increments not given
  for (int i = 23; i < 27; i++)                   // octets 24-27: Di and Dj
    grib[gds + i] = static_cast<char>(0xFF);

  TempFile tmp(grib, "grib1rotated");

  withFmiErrors(
      [&]
      {
        GRID::GridFile original;
        original.read(fixture);
        GRID::GridFile patched;
        patched.read(tmp.name());
        auto *msg1 = original.getMessageByIndex(0);
        auto *msg2 = patched.getMessageByIndex(0);
        BOOST_TEST_REQUIRE(msg1 != nullptr);
        BOOST_TEST_REQUIRE(msg2 != nullptr);

        BOOST_TEST(!msg1->isGridGlobal());
        BOOST_TEST(!msg2->isGridGlobal());

        const auto dim = msg1->getGridDimensions();
        std::size_t bad = 0;
        for (uint j = 0; j < dim.ny(); j++)
          for (uint i = 0; i < dim.nx(); i++)
          {
            double x1 = 0, y1 = 0, x2 = 0, y2 = 0;
            BOOST_TEST_REQUIRE(msg1->getGridOriginalCoordinatesByGridPoint(i, j, x1, y1));
            BOOST_TEST_REQUIRE(msg2->getGridOriginalCoordinatesByGridPoint(i, j, x2, y2));
            if (std::fabs(x1 - x2) > 1e-6 || std::fabs(y1 - y2) > 1e-6)
              bad++;
          }
        BOOST_TEST(bad == 0U, bad << " grid points have wrong original coordinates");

        // Outside the grid there is no value (a global grid would wrap around)
        BOOST_TEST(msg2->getGridValueByGridPoint(dim.nx(), 0) == ParamValueMissing);
      });
}

// GRIB2 latlon grid scanned from east to west whose direction increments are not given: the
// increments come from the first and last grid points

BOOST_AUTO_TEST_CASE(grib2_east_to_west_increments_not_given)
{
  requireFixture(CONFIG);

  const std::string fixture = DIR + "/grib2_regular_ll_east_to_west.grib";
  std::ifstream in(fixture, std::ios::binary);
  std::string grib((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  BOOST_TEST_REQUIRE(grib.size() > 120U);

  // Section 3 follows the indicator (16 octets) and identification (21 octets) sections
  const std::size_t gds = 37;
  BOOST_TEST_REQUIRE(int(grib[gds + 4]) == 3);
  BOOST_TEST_REQUIRE(int(grib[gds + 54]) == 0x30);
  grib[gds + 54] = 0;              // octet 55: increments not given
  for (int i = 63; i < 71; i++)    // octets 64-71: Di and Dj
    grib[gds + i] = static_cast<char>(0xFF);

  TempFile tmp(grib, "grib2eastwest");

  withFmiErrors(
      [&]
      {
        GRID::GridFile original;
        original.read(fixture);
        GRID::GridFile patched;
        patched.read(tmp.name());
        auto *msg1 = original.getMessageByIndex(0);
        auto *msg2 = patched.getMessageByIndex(0);
        BOOST_TEST_REQUIRE(msg1 != nullptr);
        BOOST_TEST_REQUIRE(msg2 != nullptr);

        const auto dim = msg1->getGridDimensions();
        std::size_t bad = 0;
        for (uint j = 0; j < dim.ny(); j++)
          for (uint i = 0; i < dim.nx(); i++)
          {
            double lat1 = 0, lon1 = 0, lat2 = 0, lon2 = 0;
            BOOST_TEST_REQUIRE(msg1->getGridLatLonCoordinatesByGridPoint(i, j, lat1, lon1));
            BOOST_TEST_REQUIRE(msg2->getGridLatLonCoordinatesByGridPoint(i, j, lat2, lon2));
            if (std::fabs(lat1 - lat2) > 1e-6 || std::fabs(lon1 - lon2) > 1e-6)
            {
              if (bad++ < 3)
                BOOST_ERROR("grid point (" << i << "," << j << "): " << lat2 << "," << lon2
                                           << ", expected " << lat1 << "," << lon1);
            }
          }
        BOOST_TEST(bad == 0U, bad << " grid points have wrong coordinates");
      });
}

// The GRIB2 simple packing encoder must write values which decode back, also with a decimal scale
// factor (the reference value is the smallest value scaled by 10^D) and when the number of bits
// is chosen by the encoder

BOOST_AUTO_TEST_CASE(grib2_simple_packing_round_trip)
{
  struct Case
  {
    const char *name;
    int decimalScale;
    int bits;  // 0 = chosen by the encoder
    std::vector<float> values;
  };
  const Case cases[] = {{"D=0", 0, 16, {250, 251, 260, 300}},
                        {"D=1", 1, 12, {250, 250.5, 260.1, 300}},
                        {"D=1 negative values", 1, 16, {-5, -4.5, 0, 3.2}},
                        {"D=-1", -1, 16, {100, 150, 200, 1000}},
                        {"D=0 automatic bits", 0, 0, {0, 1, 2, 3, 4}},
                        {"D=1 automatic bits", 1, 0, {1, 1.5, 2, 3.3}},
                        {"D=1 constant field", 1, 0, {5.5, 5.5, 5.5}}};

  withFmiErrors(
      [&]
      {
        using namespace GRIB2;
        for (const auto &c : cases)
        {
          BOOST_TEST_CONTEXT(c.name)
          {
            GRIB2::Message msg;
            msg.setProperty(Property::RepresentationSection::RepresentationTemplateNumber,
                            Int64(RepresentationSection::Template::GridDataRepresentation));
            msg.setProperty(Property::RepresentationSection::Packing::BinaryScaleFactor, Int64(0));
            msg.setProperty(Property::RepresentationSection::Packing::DecimalScaleFactor,
                            Int64(c.decimalScale));
            if (c.bits > 0)
              msg.setProperty(Property::RepresentationSection::Packing::BitsPerValue, Int64(c.bits));

            T::ParamValue_vec values(c.values.begin(), c.values.end());
            msg.setGridValues(values);

            auto section = msg.getRepresentationSection();
            BOOST_TEST_REQUIRE(bool(section));
            for (std::size_t i = 0; i < c.values.size(); i++)
            {
              T::ParamValue value = ParamValueMissing;
              BOOST_TEST_REQUIRE(section->getValueByIndex(i, value));
              BOOST_TEST(std::fabs(value - c.values[i]) < 1e-3,
                         "value " << i << " is " << value << ", expected " << c.values[i]);
            }
          }
        }
      });
}

// The reference value of the simple packing is a float. When the smallest value scaled by 10^D
// is not a float, the reference value must be rounded down: rounded up, the smallest values were
// packed as negative numbers, which wrapped around (here D=3 and E=-10, i.e. a packing finer than
// the precision of a float at 123456.7)

BOOST_AUTO_TEST_CASE(simple_packing_reference_value_is_not_above_the_smallest_value)
{
  requireFixture(CONFIG);

  const std::vector<float> testValues = {123456.7F, 123456.8F, 123457.5F, 123460.0F};

  withFmiErrors(
      [&]
      {
        // GRIB1
        {
          using namespace GRIB1;
          GRID::GridFile gf;
          gf.read(DIR + "/grib1_regular_ll.grib");
          auto *original = dynamic_cast<GRIB1::Message *>(gf.getMessageByIndex(0));
          BOOST_TEST_REQUIRE(original != nullptr);
          const std::size_t size = original->getGridOriginalValueCount();

          GRIB1::Message msg(*original);
          msg.setProperty(Property::DataSection::BinaryScaleFactor, Int64(-10));
          msg.setProperty(Property::ProductSection::DecimalScaleFactor, Int64(3));
          msg.setProperty(Property::DataSection::BitsPerValue, Int64(0));

          T::ParamValue_vec values;
          for (std::size_t i = 0; i < size; i++)
            values.push_back(testValues[i % testValues.size()]);
          msg.setGridValues(values);

          auto section = msg.getDataSection();
          BOOST_TEST_REQUIRE(bool(section));
          T::ParamValue_vec decoded;
          section->decodeValues(decoded);
          BOOST_TEST_REQUIRE(decoded.size() == size);
          for (std::size_t i = 0; i < testValues.size(); i++)
            BOOST_TEST(std::fabs(decoded[i] - values[i]) < 0.02,
                       "GRIB1 value " << i << " is " << decoded[i] << ", expected " << values[i]);
        }

        // GRIB2
        {
          using namespace GRIB2;
          GRIB2::Message msg;
          msg.setProperty(Property::RepresentationSection::RepresentationTemplateNumber,
                          Int64(RepresentationSection::Template::GridDataRepresentation));
          msg.setProperty(Property::RepresentationSection::Packing::BinaryScaleFactor, Int64(-10));
          msg.setProperty(Property::RepresentationSection::Packing::DecimalScaleFactor, Int64(3));

          T::ParamValue_vec values(testValues.begin(), testValues.end());
          msg.setGridValues(values);

          auto section = msg.getRepresentationSection();
          BOOST_TEST_REQUIRE(bool(section));
          for (std::size_t i = 0; i < testValues.size(); i++)
          {
            T::ParamValue value = ParamValueMissing;
            BOOST_TEST_REQUIRE(section->getValueByIndex(i, value));
            BOOST_TEST(std::fabs(value - testValues[i]) < 0.02,
                       "GRIB2 value " << i << " is " << value << ", expected " << testValues[i]);
          }
        }
      });
}

// An IBM float has 21-24 significant bits and ieee2ibm cuts the extra bits of a float, so the
// largest and the nearest value an IBM float stores exactly are calculated separately

BOOST_AUTO_TEST_CASE(ibm_float_floor_and_round)
{
  const std::vector<double> testValues = {101325.03, -70000.1,  -37123.456, 0.001234567, -0.001234567,
                                          1.0,       -1.0,      16.0,       -16.0,       1048576.0,
                                          273.15,    -273.15,   1e-20,      -1e20,       0.0};
  for (double value : testValues)
  {
    const float lo = ibmFloatFloor(value);
    const float nearest = ibmFloatRound(value);
    const double unit = std::fabs(value) / 1048576;  // an IBM float has at least 21 bits

    BOOST_TEST(lo <= value, "floor of " << value << " is " << lo);
    BOOST_TEST(value - lo <= unit, "floor of " << value << " is " << lo);
    BOOST_TEST(std::fabs(value - nearest) <= unit / 2, "nearest of " << value << " is " << nearest);
    BOOST_TEST(ibm2ieee(ieee2ibm(lo)) == lo, "floor " << lo << " changes as an IBM float");
    BOOST_TEST(ibm2ieee(ieee2ibm(nearest)) == nearest,
               "nearest " << nearest << " changes as an IBM float");
  }

  // Values an IBM float stores exactly stay as they are
  BOOST_TEST(ibmFloatFloor(-70000.0625) == -70000.0625F);
  BOOST_TEST(ibmFloatFloor(101325.0625) == 101325.0625F);
  BOOST_TEST(ibmFloatRound(0.5) == 0.5F);
}

// The reference value of GRIB1 is written as an IBM float. The values must be packed with the
// reference value the file will have: packed with a float which loses bits as an IBM float, all
// the values were read back with another reference value, which with a negative smallest value
// was also above it.

BOOST_AUTO_TEST_CASE(grib1_simple_packing_reference_value_is_an_ibm_float)
{
  requireFixture(CONFIG);

  withFmiErrors(
      [&]
      {
        using namespace GRIB1;
        GRID::GridFile gf;
        gf.read(DIR + "/grib1_regular_ll.grib");
        auto *original = dynamic_cast<GRIB1::Message *>(gf.getMessageByIndex(0));
        BOOST_TEST_REQUIRE(original != nullptr);
        const std::size_t size = original->getGridOriginalValueCount();

        struct Case
        {
          std::vector<float> values;
          int decimalScaleFactor;
          double tolerance;
        };
        const std::vector<Case> cases = {{{-70.0001F, -70.0F, -20.5F, 3.25F}, 3, 1e-4},
                                         {{101325.03F, 101326.5F, 101400.0F, 99999.0F}, 0, 0.02},
                                         {{101325.03F}, 0, 0.04}};  // a constant field: 1/16 units

        for (const auto &c : cases)
        {
          GRIB1::Message msg(*original);
          msg.setProperty(Property::DataSection::BinaryScaleFactor, Int64(-10));
          msg.setProperty(Property::ProductSection::DecimalScaleFactor, Int64(c.decimalScaleFactor));
          msg.setProperty(Property::DataSection::BitsPerValue, Int64(0));

          T::ParamValue_vec values;
          for (std::size_t i = 0; i < size; i++)
            values.push_back(c.values[i % c.values.size()]);
          msg.setGridValues(values);

          auto section = msg.getDataSection();
          BOOST_TEST_REQUIRE(bool(section));

          const float reference = section->getReferenceValue();
          BOOST_TEST(ibm2ieee(ieee2ibm(reference)) == reference,
                     "The reference value " << reference << " is written as "
                                            << ibm2ieee(ieee2ibm(reference)));
          if (c.values.size() > 1)
          {
            const double smallest = *std::min_element(c.values.begin(), c.values.end()) *
                                    std::pow(10.0, c.decimalScaleFactor);
            BOOST_TEST(reference <= smallest,
                       "The reference value " << reference << " is above " << smallest);
          }

          T::ParamValue_vec decoded;
          section->decodeValues(decoded);
          BOOST_TEST_REQUIRE(decoded.size() == size);
          for (std::size_t i = 0; i < c.values.size(); i++)
            BOOST_TEST(std::fabs(decoded[i] - values[i]) < c.tolerance,
                       "Value " << i << " is " << decoded[i] << ", expected " << values[i]);
        }
      });
}

// CCSDS packing: the "MSB first" and "3 byte samples" flags of the message describe the unpacked
// samples of the encoder, not the packed data, so the values do not depend on them (ecCodes
// ignores them as well)

BOOST_DATA_TEST_CASE(grib2_ccsds_sample_flags,
                     bdata::make({"grib2_regular_ll_ccsds", "grib2_regular_ll_ccsds_24_bits"}) *
                         bdata::make({8, 10, 12}),
                     name,
                     flags)
{
  requireFixture(CONFIG);

  const std::string fixture = DIR + "/" + name + ".grib";
  std::ifstream in(fixture, std::ios::binary);
  std::string grib((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  BOOST_TEST_REQUIRE(grib.size() > 170U);

  // Section 5 follows sections 0 (16 octets), 1 (21), 3 (72) and 4 (34); octet 22 has the flags
  const std::size_t drs = 143;
  BOOST_TEST_REQUIRE(int(grib[drs + 4]) == 5);
  BOOST_TEST_REQUIRE(int(grib[drs + 10]) == 42);
  BOOST_TEST_REQUIRE(int(grib[drs + 21]) == 14);
  grib[drs + 21] = static_cast<char>(flags);

  TempFile tmp(grib, "grib2ccsds");

  withFmiErrors(
      [&]
      {
        GRID::GridFile original;
        original.read(fixture);
        GRID::GridFile patched;
        patched.read(tmp.name());
        T::ParamValue_vec values1;
        T::ParamValue_vec values2;
        original.getMessageByIndex(0)->getGridValueVector(values1);
        patched.getMessageByIndex(0)->getGridValueVector(values2);
        BOOST_TEST_REQUIRE(values1.size() == 192U);
        BOOST_TEST(values1 == values2, boost::test_tools::per_element());
      });
}

// A grid whose spatial reference cannot be made must fail every time: the unfinished spatial
// reference of the first attempt must not be found in the cache by the next message of the grid

BOOST_AUTO_TEST_CASE(grib2_failed_spatial_reference_is_not_cached)
{
  requireFixture(CONFIG);

  std::ifstream in(DIR + "/grib2_lambert.grib", std::ios::binary);
  std::string grib((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  BOOST_TEST_REQUIRE(grib.size() > 120U);

  // Octets 66-69 of section 3 (at 37): Latin1 is missing
  const std::size_t gds = 37;
  BOOST_TEST_REQUIRE(int(grib[gds + 4]) == 3);
  BOOST_TEST_REQUIRE(int(grib[gds + 13]) == 30);
  for (int i = 65; i < 69; i++)
    grib[gds + i] = static_cast<char>(0xFF);

  TempFile tmp(grib, "grib2lambert");
  for (int attempt = 1; attempt <= 2; attempt++)
  {
    BOOST_TEST_CONTEXT("attempt " << attempt)
    {
      GRID::GridFile gf;
      BOOST_CHECK_THROW(gf.read(tmp.name()), Fmi::Exception);
    }
  }
}

// The GRIB1 simple packing encoder must write values which decode back, also with a decimal scale
// factor (the reference value is the smallest value scaled by 10^D) and when the number of bits
// is chosen by the encoder

BOOST_AUTO_TEST_CASE(grib1_simple_packing_round_trip)
{
  requireFixture(CONFIG);

  struct Case
  {
    const char *name;
    int decimalScale;
    int bits;  // 0 = chosen by the encoder
    std::vector<float> values;
  };
  const Case cases[] = {{"D=0", 0, 16, {250, 251, 260, 300}},
                        {"D=1", 1, 12, {250, 250.5, 260.1, 300}},
                        {"D=1 negative values", 1, 16, {-5, -4.5, 0, 3.2}},
                        {"D=-1", -1, 16, {100, 150, 200, 1000}},
                        {"D=0 automatic bits", 0, 0, {0, 1, 2, 3, 4}},
                        {"D=1 automatic bits", 1, 0, {1, 1.5, 2, 3.3}},
                        {"D=1 constant field", 1, 0, {5.5, 5.5, 5.5}}};

  withFmiErrors(
      [&]
      {
        using namespace GRIB1;
        GRID::GridFile gf;
        gf.read(DIR + "/grib1_regular_ll.grib");
        auto *original = dynamic_cast<GRIB1::Message *>(gf.getMessageByIndex(0));
        BOOST_TEST_REQUIRE(original != nullptr);
        const std::size_t size = original->getGridOriginalValueCount();
        BOOST_TEST_REQUIRE(size > 8U);

        for (const auto &c : cases)
        {
          BOOST_TEST_CONTEXT(c.name)
          {
            GRIB1::Message msg(*original);
            msg.setProperty(Property::DataSection::BinaryScaleFactor, Int64(0));
            msg.setProperty(Property::ProductSection::DecimalScaleFactor, Int64(c.decimalScale));
            msg.setProperty(Property::DataSection::BitsPerValue, Int64(c.bits));

            // The values of the case are repeated over the grid
            T::ParamValue_vec values;
            for (std::size_t i = 0; i < size; i++)
              values.push_back(c.values[i % c.values.size()]);
            msg.setGridValues(values);

            auto section = msg.getDataSection();
            BOOST_TEST_REQUIRE(bool(section));

            T::ParamValue_vec decoded;
            section->decodeValues(decoded);
            BOOST_TEST_REQUIRE(decoded.size() == size);

            std::size_t bad = 0;
            for (std::size_t i = 0; i < size; i++)
            {
              T::ParamValue value = ParamValueMissing;
              BOOST_TEST_REQUIRE(section->getValueByIndex(i, value));
              if (std::fabs(value - values[i]) >= 1e-3 || std::fabs(decoded[i] - values[i]) >= 1e-3)
              {
                if (bad++ == 0)
                  BOOST_TEST_MESSAGE("value " << i << " is " << value << " / " << decoded[i]
                                              << ", expected " << values[i]);
              }
            }
            BOOST_TEST(bad == 0U, bad << " values do not decode back");
          }
        }
      });
}

namespace
{
// The GRIB1 Lambert fixture as a grid of another type with the same octets (8 = Albers, 13 =
// oblique Lambert), optionally with another LoV (octets 18-20, millidegrees) and southern pole
// (octets 35-40). The grid description section follows the indicator (8 octets) and product
// sections.

std::string grib1LambertAs(int gridType, int loV = 15000, bool southPole = false)
{
  std::ifstream in(DIR + "/grib1_lambert.grib", std::ios::binary);
  std::string grib((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  BOOST_TEST_REQUIRE(grib.size() > 110U);

  const std::size_t gds = 8 + static_cast<unsigned char>(grib[10]);
  BOOST_TEST_REQUIRE(int(grib[gds + 5]) == 3);
  grib[gds + 5] = static_cast<char>(gridType);

  BOOST_TEST_REQUIRE(int(grib[gds + 17]) == 0);
  BOOST_TEST_REQUIRE(int(grib[gds + 18]) == 0x3A);
  BOOST_TEST_REQUIRE(int(static_cast<unsigned char>(grib[gds + 19])) == 0x98);
  grib[gds + 17] = static_cast<char>(loV >> 16);
  grib[gds + 18] = static_cast<char>(loV >> 8);
  grib[gds + 19] = static_cast<char>(loV);

  for (int i = 34; i < 40; i++)
    BOOST_TEST_REQUIRE(int(grib[gds + i]) == 0);
  if (southPole)
  {
    // The latitude -90000 millidegrees: the sign is the first bit
    grib[gds + 34] = static_cast<char>(0x81);
    grib[gds + 35] = static_cast<char>(0x5F);
    grib[gds + 36] = static_cast<char>(0x90);
  }
  return grib;
}
}  // namespace

// GRIB1 grids without a geometry string (Gaussian, oblique Lambert, Albers, ...) must not share
// a cached spatial reference: an oblique Lambert grid read after a Gaussian one, another oblique
// Lambert grid with a different central meridian, and the Gaussian grid again

BOOST_AUTO_TEST_CASE(grib1_spatial_reference_of_grids_without_a_geometry_string)
{
  requireFixture(CONFIG);

  TempFile tmp1(grib1LambertAs(13), "grib1oblique");
  TempFile tmp2(grib1LambertAs(13, 25000), "grib1oblique");

  withFmiErrors(
      [&]
      {
        GRID::GridFile gg;
        gg.read(DIR + "/grib1_regular_gg.grib");
        auto *msg = gg.getMessageByIndex(0);
        BOOST_TEST_REQUIRE(msg != nullptr);
        const std::string wkt = msg->getWKT();
        BOOST_TEST(wkt.find("PROJECTION") == std::string::npos, wkt);

        GRID::GridFile gf1;
        gf1.read(tmp1.name());
        auto *msg1 = gf1.getMessageByIndex(0);
        BOOST_TEST_REQUIRE(msg1 != nullptr);
        BOOST_TEST(msg1->getGridGeometryString().empty());
        const std::string wkt1 = msg1->getWKT();
        BOOST_TEST(wkt1.find("PROJECTION[\"Lambert_Conformal_Conic") != std::string::npos, wkt1);
        BOOST_TEST(wkt1.find("PARAMETER[\"central_meridian\",15]") != std::string::npos, wkt1);

        GRID::GridFile gf2;
        gf2.read(tmp2.name());
        auto *msg2 = gf2.getMessageByIndex(0);
        BOOST_TEST_REQUIRE(msg2 != nullptr);
        const std::string wkt2 = msg2->getWKT();
        BOOST_TEST(wkt2.find("PARAMETER[\"central_meridian\",25]") != std::string::npos, wkt2);

        GRID::GridFile gg2;
        gg2.read(DIR + "/grib1_regular_gg.grib");
        auto *msg3 = gg2.getMessageByIndex(0);
        BOOST_TEST_REQUIRE(msg3 != nullptr);
        const std::string wkt3 = msg3->getWKT();
        BOOST_TEST(wkt3.find("PROJECTION") == std::string::npos, wkt3);
      });
}

// A GRIB1 Albers grid whose southern pole octets are 0 0, as ecCodes writes them, is decoded as
// ecCodes does: the southern pole is not checked, as in the Lambert projections. (The spatial
// reference of every GRIB1 grid can now be made, so the earlier test of a failed spatial
// reference that used such a grid has no trigger left.)

BOOST_AUTO_TEST_CASE(grib1_albers_with_a_zero_southern_pole)
{
  requireFixture(CONFIG);

  TempFile tmp(grib1LambertAs(8), "grib1albers");
  for (int attempt = 1; attempt <= 2; attempt++)
  {
    BOOST_TEST_CONTEXT("attempt " << attempt)
    {
      GRID::GridFile gf;
      gf.read(tmp.name());
      auto *msg = gf.getMessageByIndex(0);
      BOOST_TEST_REQUIRE(msg != nullptr);
      BOOST_TEST_REQUIRE(int(msg->getGridProjection()) == int(T::GridProjectionValue::Albers));
      BOOST_CHECK_NO_THROW(msg->initSpatialReference());
      BOOST_TEST(msg->getSpatialReference());
      const std::string wkt = msg->getWKT();
      BOOST_TEST(wkt.find("PROJECTION[\"Albers_Conic_Equal_Area\"]") != std::string::npos, wkt);
    }
  }
}

// GRIB1 Albers grid: the latitudes and longitudes are given in millidegrees, also the southern
// pole (-90000 0 when the pole is not rotated)

BOOST_AUTO_TEST_CASE(grib1_albers_projection)
{
  requireFixture(CONFIG);

  TempFile tmp(grib1LambertAs(8, 15000, true), "grib1albers");

  withFmiErrors(
      [&]
      {
        GRID::GridFile gf;
        gf.read(tmp.name());
        auto *msg = gf.getMessageByIndex(0);
        BOOST_TEST_REQUIRE(msg != nullptr);
        BOOST_TEST_REQUIRE(int(msg->getGridProjection()) == int(T::GridProjectionValue::Albers));
        msg->initSpatialReference();
        const std::string wkt = msg->getWKT();
        BOOST_TEST(wkt.find("PROJECTION[\"Albers_Conic_Equal_Area\"]") != std::string::npos, wkt);
        BOOST_TEST(wkt.find("PARAMETER[\"standard_parallel_1\",63]") != std::string::npos, wkt);
        BOOST_TEST(wkt.find("PARAMETER[\"standard_parallel_2\",63]") != std::string::npos, wkt);
        BOOST_TEST(wkt.find("PARAMETER[\"latitude_of_center\",63]") != std::string::npos, wkt);
        BOOST_TEST(wkt.find("PARAMETER[\"longitude_of_center\",15]") != std::string::npos, wkt);
      });
}

// The temporary value cache of getGridValueVectorByCoordinateList must not return the values of
// another file, of another value modification or of another coordinate list

BOOST_AUTO_TEST_CASE(coordinate_list_value_cache_key)
{
  requireFixture(CONFIG);

  withFmiErrors(
      []
      {
        const short linear = T::AreaInterpolationMethod::Linear;
        double_vec none;
        double_vec ten = {10};

        // Uncached reference values
        auto direct = [&](GRID::Message *msg, std::vector<T::Coordinate> coordinates,
                          uint operation, double_vec &parameters)
        {
          T::ParamValue_vec values;
          msg->getGridValueVectorByLatLonCoordinateList(coordinates, linear, operation,
                                                        parameters, values);
          return values;
        };
        auto cached = [&](GRID::Message *msg, std::vector<T::Coordinate> coordinates,
                          uint operation, double_vec &parameters)
        {
          T::ParamValue_vec values;
          msg->getGridValueVectorByCoordinateList(T::CoordinateTypeValue::LATLON_COORDINATES,
                                                  coordinates, linear, operation, parameters,
                                                  values);
          return values;
        };

        const std::vector<T::Coordinate> coords = {T::Coordinate(20.3, 60.2),
                                                   T::Coordinate(21.4, 61.7)};
        const std::vector<T::Coordinate> swapped = {T::Coordinate(21.4, 60.2),
                                                    T::Coordinate(20.3, 61.7)};

        // Two files read locally: no file ids
        GRID::GridFile gfA;
        gfA.read(DIR + "/grib1_regular_ll.grib");
        GRID::GridFile gfB;
        gfB.read(DIR + "/grib1_regular_ll_negative_decimal_scale.grib");
        auto *msgA = gfA.getMessageByIndex(0);
        auto *msgB = gfB.getMessageByIndex(0);
        BOOST_TEST_REQUIRE(msgA != nullptr);
        BOOST_TEST_REQUIRE(msgB != nullptr);
        BOOST_TEST_REQUIRE((direct(msgA, coords, 0, none) != direct(msgB, coords, 0, none)));

        BOOST_TEST(cached(msgA, coords, 0, none) == direct(msgA, coords, 0, none),
                   boost::test_tools::per_element());
        BOOST_TEST(cached(msgB, coords, 0, none) == direct(msgB, coords, 0, none),
                   boost::test_tools::per_element());

        // A registered file: the cache is used
        GRID::GridFile gfC;
        gfC.read(DIR + "/grib1_regular_ll_bitmap.grib");
        gfC.setFileId(987654321);
        auto *msgC = gfC.getMessageByIndex(0);
        BOOST_TEST_REQUIRE(msgC != nullptr);

        BOOST_TEST(cached(msgC, coords, GRID::Operation::ADD, ten) ==
                       direct(msgC, coords, GRID::Operation::ADD, ten),
                   boost::test_tools::per_element());
        BOOST_TEST(cached(msgC, coords, 0, none) == direct(msgC, coords, 0, none),
                   boost::test_tools::per_element());

        BOOST_TEST_REQUIRE((direct(msgC, coords, 0, none) != direct(msgC, swapped, 0, none)));
        BOOST_TEST(cached(msgC, swapped, 0, none) == direct(msgC, swapped, 0, none),
                   boost::test_tools::per_element());
      });
}

// Shape of the Earth 5 is WGS84 (inverse flattening 298.257223563), not GRS80 (298.257222101)

BOOST_AUTO_TEST_CASE(grib2_wgs84_earth_flattening)
{
  requireFixture(CONFIG);

  withFmiErrors(
      []
      {
        GRID::GridFile gf;
        gf.read(DIR + "/grib2_lambert_wgs84.grib");
        auto *msg = gf.getMessageByIndex(0);
        BOOST_TEST_REQUIRE(msg != nullptr);

        const std::string wkt = msg->getWKT();
        BOOST_TEST(wkt.find("6378137,298.257223563") != std::string::npos, wkt);
      });
}

// A corner of a crop area on a grid point selects the point whatever the rounding errors of the
// grid coordinates are. The grid step of a GRIB1 grid is calculated from the corners of the grid:
// on this grid of 0.1 degrees 0.4E is at the grid coordinate 4.000000000000001, and the first
// column and the first row of the crop area were cropped out.

BOOST_AUTO_TEST_CASE(crop_corners_on_grid_points)
{
  requireFixture(CONFIG);

  withFmiErrors(
      []
      {
        const std::string name = "grib1_regular_ll_tenths";
        const Reference ref = readReference(DIR + "/" + name + ".ref");

        GRID::GridFile gf;
        gf.read(DIR + "/" + name + ".grib");
        auto *msg = gf.getMessageByIndex(0);
        BOOST_TEST_REQUIRE(msg != nullptr);

        // 13 x 9 points from 0E 60N in steps of 0.1 degrees
        BOOST_TEST_REQUIRE(msg->getGridColumnCount() == 13U);
        BOOST_TEST_REQUIRE(msg->getGridRowCount() == 9U);
        BOOST_TEST_REQUIRE(ref.points.size() == 13U * 9U);

        T::AttributeList attr;
        attr.setAttribute("grid.crs", "crop");
        attr.setAttribute("grid.llbox", "0.4,60.2,0.9,60.6");

        T::ParamValue_vec values;
        msg->getGridValueVectorByGeometry(attr, values);

        // Columns 4 ... 9 of the rows 2 ... 6
        const char *width = attr.getAttributeValue("grid.width");
        const char *height = attr.getAttributeValue("grid.height");
        const char *llbox = attr.getAttributeValue("grid.crop.llbox");
        BOOST_TEST_REQUIRE(width != nullptr);
        BOOST_TEST_REQUIRE(height != nullptr);
        BOOST_TEST_REQUIRE(llbox != nullptr);
        BOOST_TEST(std::string(width) == "6");
        BOOST_TEST(std::string(height) == "5");
        BOOST_TEST_REQUIRE(values.size() == 30U);

        std::size_t bad = 0;
        for (std::size_t row = 0; row < 5; row++)
          for (std::size_t column = 0; column < 6; column++)
            if (!sameValue(ref.points[(row + 2) * 13 + column + 4].value, values[row * 6 + column]))
              bad++;
        BOOST_TEST(bad == 0U, bad << " values differ");

        std::vector<std::string> corners;
        boost::algorithm::split(corners, llbox, boost::algorithm::is_any_of(","));
        BOOST_TEST_REQUIRE(corners.size() == 4U);
        BOOST_TEST(std::fabs(std::stod(corners[0]) - 0.4) < 1e-9, llbox);
        BOOST_TEST(std::fabs(std::stod(corners[1]) - 60.2) < 1e-9, llbox);
        BOOST_TEST(std::fabs(std::stod(corners[2]) - 0.9) < 1e-9, llbox);
        BOOST_TEST(std::fabs(std::stod(corners[3]) - 60.6) < 1e-9, llbox);
      });
}

// The rows of a grid stored from north to south are returned from south to north when the grid
// is fetched with its own geometry. The corners of the returned grid are then the first and the
// last point of the returned rows. They were the first and the last stored point, which are the
// other two corners of a rotated or a projected grid: the grid was placed from its top left
// corner although its first row was the southernmost one.

BOOST_AUTO_TEST_CASE(native_grid_stored_from_north_to_south)
{
  requireFixture(CONFIG);

  withFmiErrors(
      []
      {
        // Each grid is stored in both row orders
        for (const std::string name : {"grib2_rotated_ll", "grib2_lambert"})
        {
          BOOST_TEST_CONTEXT(name)
          {
            const Reference ref = readReference(DIR + "/" + name + ".ref");

            GRID::GridFile gf;
            gf.read(DIR + "/" + name + "_north_to_south.grib");
            auto *msg = gf.getMessageByIndex(0);
            BOOST_TEST_REQUIRE(msg != nullptr);
            BOOST_TEST_REQUIRE(msg->reverseYDirection());

            const uint nx = msg->getGridColumnCount();
            const uint ny = msg->getGridRowCount();
            BOOST_TEST_REQUIRE(ref.points.size() == std::size_t(nx) * ny);

            // The stored rows are the rows of the grid stored from south to north in the
            // reverse order

            std::size_t bad = 0;
            for (uint j = 0; j < ny; j++)
              for (uint i = 0; i < nx; i++)
              {
                double lat = 0;
                double lon = 0;
                BOOST_TEST_REQUIRE(msg->getGridLatLonCoordinatesByGridPoint(i, j, lat, lon));
                const auto &point = ref.points[std::size_t(ny - 1 - j) * nx + i];
                if (std::fabs(lat - point.lat) > 1e-5 || lonDiff(lon, point.lon) > 1e-5)
                  bad++;
              }
            BOOST_TEST(bad == 0U, bad << " grid points are not at the coordinates of the grid "
                                         "stored from south to north");

            T::ParamValue_vec original;
            msg->getGridOriginalValueVector(original);
            BOOST_TEST_REQUIRE(original.size() == ref.points.size());

            // The grid is fetched with its own geometry

            msg->setGridGeometryId(4711);

            T::AttributeList attr;
            attr.setAttribute("grid.crs", "data");
            attr.setAttribute("grid.geometryId", "4711");

            T::ParamValue_vec values;
            msg->getGridValueVectorByGeometry(attr, values);

            const char *width = attr.getAttributeValue("grid.width");
            const char *height = attr.getAttributeValue("grid.height");
            const char *llbox = attr.getAttributeValue("grid.llbox");
            BOOST_TEST_REQUIRE(width != nullptr);
            BOOST_TEST_REQUIRE(height != nullptr);
            BOOST_TEST_REQUIRE(llbox != nullptr);
            BOOST_TEST(std::string(width) == std::to_string(nx));
            BOOST_TEST(std::string(height) == std::to_string(ny));
            BOOST_TEST_REQUIRE(values.size() == original.size());

            // The rows are returned from south to north

            bad = 0;
            for (uint j = 0; j < ny; j++)
              for (uint i = 0; i < nx; i++)
                if (values[std::size_t(j) * nx + i] != original[std::size_t(ny - 1 - j) * nx + i])
                  bad++;
            BOOST_TEST(bad == 0U, bad << " values are not in the rows from south to north");

            // The corners are the bottom left and the top right corner of the grid: the first
            // and the last point of the grid stored from south to north

            std::vector<std::string> corners;
            boost::algorithm::split(corners, llbox, boost::algorithm::is_any_of(","));
            BOOST_TEST_REQUIRE(corners.size() == 4U);
            BOOST_TEST(lonDiff(std::stod(corners[0]), ref.points.front().lon) < 1e-5, llbox);
            BOOST_TEST(std::fabs(std::stod(corners[1]) - ref.points.front().lat) < 1e-5, llbox);
            BOOST_TEST(lonDiff(std::stod(corners[2]), ref.points.back().lon) < 1e-5, llbox);
            BOOST_TEST(std::fabs(std::stod(corners[3]) - ref.points.back().lat) < 1e-5, llbox);
          }
        }
      });
}

// A preload uses the temporary cache wrapper. Geometry queries can reach
// the same message directly, without holding the wrapper's message lock.
BOOST_DATA_TEST_CASE(concurrent_jpeg_reads_share_one_cache_insert,
                     bdata::make({"grib2_regular_ll_jpeg", "grib2_regular_ll_bitmap_jpeg"}),
                     name)
{
  requireFixture(CONFIG);
  withFmiErrors(
      [&]
      {
        GRID::GridFile file;
        file.read(DIR + "/" + name + ".grib");
        auto *message = file.getMessageByIndex(0);
        BOOST_REQUIRE(message != nullptr);
        auto inserts = []()
        {
          Fmi::Cache::CacheStatistics stats;
          GRID::valueCache.getCacheStats(stats);
          return stats.at("Grid-files::gridData_cache").inserts;
        };
        const auto before = inserts();
        constexpr int readers = 12;
        // Release the waiters before joining them even if a thread fails to launch.
        std::vector<std::future<T::ParamValue_vec>> jobs;
        std::promise<void> release;
        auto start = release.get_future().share();
        for (int i = 0; i < readers; ++i)
          jobs.emplace_back(std::async(std::launch::async, [message, start, i]()
          {
            T::ParamValue_vec values;
            start.wait();
            if (i == 0)
              message->getGridValueVectorWithCaching(values);
            else if (i % 2 == 0)
              message->getGridOriginalValueVector(values);
            else
              message->getGridValueVector(values);
            return values;
          }));

        release.set_value();
        const auto expected = jobs.front().get();
        BOOST_REQUIRE(!expected.empty());
        for (int i = 1; i < readers; ++i)
        {
          const auto got = jobs[i].get();
          BOOST_REQUIRE_EQUAL(got.size(), expected.size());
          BOOST_CHECK_EQUAL(std::memcmp(got.data(), expected.data(), got.size() * sizeof(got[0])), 0);
        }
        BOOST_CHECK_EQUAL(inserts() - before, 1U);
      });
}
