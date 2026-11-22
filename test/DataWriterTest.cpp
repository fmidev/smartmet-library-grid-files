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

BOOST_AUTO_TEST_CASE(write_int8_keeps_negative_values)
{
  uchar buffer[16] = {0};
  MemoryWriter writer(buffer, 16, false);
  writer.write_int8(-5);
  writer.write_int8(5);

  BOOST_CHECK_EQUAL(static_cast<int>(buffer[0]), 0x85);
  BOOST_CHECK_EQUAL(static_cast<int>(buffer[1]), 0x05);
}
