// Tests for the binary writers and readers and for number formatting

#define BOOST_TEST_MODULE DataWriterTest
#include <boost/test/included/unit_test.hpp>
#include <cstring>
#include <string>
#include <vector>
#include "TestCommon.h"
#include "../src/common/BitArrayReader.h"
#include "../src/common/BitArrayWriter.h"
#include "../src/common/GeneralFunctions.h"
#include "../src/common/MemoryReader.h"
#include "../src/common/MemoryWriter.h"
#include "../src/common/Typedefs.h"
#include "../src/grid/GridPointValueList.h"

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

// The last lines of a file, the last one first

BOOST_AUTO_TEST_CASE(read_eof_lines_of_a_small_file)
{
  GridTest::TempFile file("first\nsecond\nthird\n", "eoflines");
  std::vector<std::string> lines;
  readEofLines(file.name().c_str(), 100, lines);

  const std::vector<std::string> expected = {"third", "second", "first"};
  BOOST_CHECK_EQUAL_COLLECTIONS(lines.begin(), lines.end(), expected.begin(), expected.end());
}

BOOST_AUTO_TEST_CASE(read_eof_lines_of_a_big_file)
{
  // Both short lines and lines longer than the 100 bytes per line the function expects
  for (const std::string &padding : {std::string(), std::string(700, 'x')})
  {
    std::string contents;
    for (int i = 0; i < 3000; i++)
      contents += "line " + std::to_string(i) + padding + "\n";
    GridTest::TempFile file(contents, "eoflines");

    std::vector<std::string> lines;
    readEofLines(file.name().c_str(), 10, lines);

    std::vector<std::string> expected;
    for (int i = 2999; i > 2989; i--)
      expected.push_back("line " + std::to_string(i) + padding);
    BOOST_CHECK_EQUAL_COLLECTIONS(lines.begin(), lines.end(), expected.begin(), expected.end());
  }
}

// A missing file has no lines (getFileSize returns -1 for it)

BOOST_AUTO_TEST_CASE(read_eof_lines_of_a_missing_file)
{
  std::vector<std::string> lines;
  BOOST_CHECK_NO_THROW(readEofLines("/nonexistent/gridfilestest/missing.log", 10, lines));
  BOOST_CHECK(lines.empty());
}

// writeBits accepts up to 64 bits

BOOST_AUTO_TEST_CASE(write_more_than_32_bits)
{
  uchar buffer[16] = {0};
  BitArrayWriter writer(buffer, 128);
  writer.writeBits(40, 0x8000000001ULL);
  writer.writeBits(64, 0x8123456789ABCDEFULL);

  const uchar expected[13] = {0x80, 0, 0, 0, 1, 0x81, 0x23, 0x45, 0x67, 0x89, 0xAB, 0xCD, 0xEF};
  BOOST_CHECK_EQUAL_COLLECTIONS(buffer, buffer + 13, expected, expected + 13);

  // Bit 31 must not be extended to the upper bits
  uchar buffer2[8] = {0};
  BitArrayWriter writer2(buffer2, 64);
  writer2.writeBits(34, 0x80000000ULL);
  const uchar expected2[5] = {0x20, 0, 0, 0, 0};
  BOOST_CHECK_EQUAL_COLLECTIONS(buffer2, buffer2 + 5, expected2, expected2 + 5);
}

// An index at or after the end of a grid point value list has no value

BOOST_AUTO_TEST_CASE(grid_point_value_list_index_out_of_range)
{
  T::GridPointValueList list;
  BOOST_TEST(list.getGridPointValueByIndex(0) == nullptr);

  list.addGridPointValue(new T::GridPointValue(1, 0, 25.0, 60.0, 0, 0, 1.5));
  BOOST_TEST(list.getLength() == 1U);
  BOOST_TEST(list.getGridPointValueByIndex(0) != nullptr);
  BOOST_TEST(list.getGridPointValueByIndex(1) == nullptr);
}

// A buffer can be filled up to its last byte

BOOST_AUTO_TEST_CASE(write_data_fills_the_buffer)
{
  uchar buffer[8] = {0};
  uchar data[8] = {1, 2, 3, 4, 5, 6, 7, 8};
  MemoryWriter writer(buffer, 8, false);
  writer.write_data(data, 8);
  BOOST_CHECK_EQUAL_COLLECTIONS(buffer, buffer + 8, data, data + 8);
  BOOST_CHECK_EQUAL(writer.getWritePosition(), 8U);

  // One byte too much
  MemoryWriter writer2(buffer, 8, false);
  writer2.write_uint8(0);
  BOOST_CHECK_THROW(writer2.write_data(data, 8), Fmi::Exception);
}
