// Tests for the binary writers and readers and for number formatting

#define BOOST_TEST_MODULE DataWriterTest
#include <boost/test/included/unit_test.hpp>
#include <cstring>
#include <string>
#include "../src/common/GeneralFunctions.h"
#include "../src/common/MemoryReader.h"
#include "../src/common/MemoryWriter.h"
#include "../src/common/Typedefs.h"

using namespace SmartMet;

BOOST_AUTO_TEST_CASE(write_uint64_keeps_all_bytes)
{
  uchar buffer[16] = {0};
  MemoryWriter writer(buffer, 16, false);
  writer.setLittleEndian(false);
  writer.write_uint64(0x0102030405060708ULL);

  const uchar expected[8] = {1, 2, 3, 4, 5, 6, 7, 8};
  BOOST_CHECK_EQUAL_COLLECTIONS(buffer, buffer + 8, expected, expected + 8);
}

BOOST_AUTO_TEST_CASE(write_uint64_little_endian)
{
  uchar buffer[16] = {0};
  MemoryWriter writer(buffer, 16, false);
  writer.setLittleEndian(true);
  writer.write_uint64(0x0102030405060708ULL);

  const uchar expected[8] = {8, 7, 6, 5, 4, 3, 2, 1};
  BOOST_CHECK_EQUAL_COLLECTIONS(buffer, buffer + 8, expected, expected + 8);
}

// Signed integers are written in sign-magnitude form like the wider ones

BOOST_AUTO_TEST_CASE(write_int8_keeps_negative_values)
{
  uchar buffer[16] = {0};
  MemoryWriter writer(buffer, 16, false);
  writer.write_int8(-5);
  writer.write_int8(5);

  BOOST_CHECK_EQUAL(static_cast<int>(buffer[0]), 0x85);
  BOOST_CHECK_EQUAL(static_cast<int>(buffer[1]), 0x05);
}

// A partial match must not hide a match starting at the next byte

BOOST_AUTO_TEST_CASE(search_string_after_partial_match)
{
  char data[] = "xxGGRIBxx";
  MemoryReader reader(reinterpret_cast<unsigned char*>(data), std::strlen(data));
  BOOST_CHECK(reader.search_string("GRIB") >= 0);

  char data2[] = "ababac";
  MemoryReader reader2(reinterpret_cast<unsigned char*>(data2), std::strlen(data2));
  BOOST_CHECK(reader2.search_string("abac") >= 0);
}

// Large values need more room than 100 characters with three decimals

BOOST_AUTO_TEST_CASE(tostring_of_a_huge_double)
{
  const std::string str = toString(1e200);
  BOOST_CHECK_EQUAL(str.size(), 204U);
  BOOST_CHECK_EQUAL(str.substr(0, 3), "999");
}
