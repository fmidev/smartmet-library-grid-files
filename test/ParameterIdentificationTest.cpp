// The GRIB parameter id of a message is the parameter definition matching the message with
// the most attributes. The definitions of the 2 metre temperature (id 167) extend those of the
// temperature (id 130) with the level, so the result must not depend on which of the two kinds
// of messages was identified first.

#define BOOST_TEST_MODULE ParameterIdentificationTest
#include <boost/test/included/unit_test.hpp>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
#include "TestCommon.h"
#include "../src/grid/GridFile.h"
#include "../src/grid/Message.h"
#include "../src/identification/GridDef.h"

using namespace SmartMet;
using namespace GridTest;

namespace
{
using Bytes = std::vector<unsigned char>;

Bytes readFile(const std::string &file)
{
  std::ifstream in(file, std::ios::binary);
  return Bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

T::GribParamId parameterId(const std::string &file)
{
  GRID::GridFile gf;
  gf.read(file);
  BOOST_TEST_REQUIRE(gf.getNumberOfMessages() == 1U);
  return gf.getMessageByIndex(0)->getGribParameterId();
}

// The temperature at 2 metres above ground changed into the temperature at 850 hPa
std::string grib1PressureLevel(Bytes grib)
{
  // The product definition section follows the 8 byte indicator section
  BOOST_TEST_REQUIRE(int(grib[8 + 9]) == 105);  // indicatorOfTypeOfLevel
  grib[8 + 9] = 100;
  grib[8 + 10] = 850 >> 8;
  grib[8 + 11] = 850 & 0xFF;
  return std::string(grib.begin(), grib.end());
}

std::string grib2PressureLevel(Bytes grib)
{
  std::size_t pos = 16;
  while (grib[pos + 4] != 4)
    pos += (grib[pos] << 24) + (grib[pos + 1] << 16) + (grib[pos + 2] << 8) + grib[pos + 3];

  // Product definition template 4.0: octet 23 is the type of the first fixed surface, octet 24
  // the scale factor and octets 25-28 the scaled value of the surface
  BOOST_TEST_REQUIRE(int(grib[pos + 22]) == 103);
  const std::uint32_t pascals = 85000;
  grib[pos + 22] = 100;
  grib[pos + 23] = 0;
  for (int i = 0; i < 4; i++)
    grib[pos + 24 + i] = static_cast<unsigned char>(pascals >> (8 * (3 - i)));
  return std::string(grib.begin(), grib.end());
}

void check(const std::string &surfaceFile, const std::string &pressureLevelData)
{
  requireFixture(CONFIG);
  requireFixture(surfaceFile);

  withFmiErrors(
      [&]
      {
        Identification::gridDef.init(CONFIG);

        TempFile pressureLevelFile(pressureLevelData, "paramident");

        // The less specific definition is identified (and cached) first
        BOOST_TEST(parameterId(pressureLevelFile.name()) == 130U);
        BOOST_TEST(parameterId(surfaceFile) == 167U);
        BOOST_TEST(parameterId(pressureLevelFile.name()) == 130U);
        BOOST_TEST(parameterId(surfaceFile) == 167U);
      });
}
}  // namespace

BOOST_AUTO_TEST_CASE(grib1_most_specific_definition)
{
  const std::string file = "synthetic/grib1_regular_ll.grib";
  check(file, grib1PressureLevel(readFile(file)));
}

BOOST_AUTO_TEST_CASE(grib2_most_specific_definition)
{
  const std::string file = "synthetic/grib2_regular_ll_simple.grib";
  check(file, grib2PressureLevel(readFile(file)));
}
