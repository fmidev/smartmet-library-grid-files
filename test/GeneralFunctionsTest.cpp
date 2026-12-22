// Tests for the general, graph and network helper functions of src/common

#define BOOST_TEST_MODULE GeneralFunctionsTest
#include <boost/test/included/unit_test.hpp>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <thread>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#include <string>
#include <vector>
#include "TestCommon.h"
#include "../src/common/BitLine.h"
#include "../src/common/DataFetcher_network.h"
#include "../src/common/GeneralFunctions.h"
#include "../src/common/Point.h"
#include "../src/common/GraphFunctions.h"
#include "../src/common/ImageFunctions.h"
#include "../src/common/ImagePaint.h"
#include "../src/common/Log.h"
#include "../src/common/Typedefs.h"
#include "../src/common/XmlElement.h"

using namespace SmartMet;

// UTC times do not depend on the time zone of the process

BOOST_AUTO_TEST_CASE(utc_time_ignores_the_tz_variable)
{
  setenv("TZ", "Europe/Helsinki", 1);
  BOOST_CHECK_EQUAL(utcTimeToTimeT("20240101T000000"), 1704067200);
  BOOST_CHECK_EQUAL(utcTimeToTimeT(2024, 1, 1, 0, 0, 0), 1704067200);
  // Does not exist in Finnish local time
  BOOST_CHECK_EQUAL(utcTimeToTimeT("20240331T033000"), 1711855800);
  unsetenv("TZ");
  BOOST_CHECK_EQUAL(utcTimeToTimeT("20240101T000000"), 1704067200);
}

// A streamline is cut into lines of lineLen - 4 points: a shorter line length must not loop forever

BOOST_AUTO_TEST_CASE(streamlines_with_a_too_short_line_length)
{
  const int width = 10;
  const int height = 10;
  T::ParamValue_vec directions(width * height, 90);
  std::vector<T::Coordinate> coordinates;
  for (int y = 0; y < height; y++)
    for (int x = 0; x < width; x++)
      coordinates.emplace_back(x, y);

  for (int lineLen = -1; lineLen <= 4; lineLen++)
  {
    T::ByteData_vec streamlines;
    getStreamlines(directions, &coordinates, width, height, 2, 20, lineLen, 5, 5, streamlines);
    BOOST_CHECK(!streamlines.empty());
    BOOST_CHECK(streamlines.size() < 1000);
    for (const auto& wkb : streamlines)
    {
      // byte order, type, number of points, the points
      BOOST_REQUIRE(wkb.size() >= 9);
      const uint points = (wkb[5] << 24) + (wkb[6] << 16) + (wkb[7] << 8) + wkb[8];
      BOOST_CHECK(points >= 1);
      BOOST_CHECK_EQUAL(wkb.size(), 9 + points * 16);
    }
  }
}

// A point has the same header as the other geometries

BOOST_AUTO_TEST_CASE(paint_wkb_point)
{
  uchar wkb[21] = {1, 1, 0, 0, 0};
  const double x = 3;
  const double y = 4;
  memcpy(wkb + 5, &x, 8);
  memcpy(wkb + 13, &y, 8);

  ImagePaint paint(10, 10, 0, 1, 1, false, false);
  paint.paintWkb(1, 1, 0, 0, wkb, 21);
  BOOST_CHECK_EQUAL(paint.getPixel(3, 4), 1U);

  // A multipoint with two points
  uchar multi[51] = {1, 4, 0, 0, 0, 2, 0, 0, 0};
  memcpy(multi + 9, wkb, 21);
  memcpy(multi + 30, wkb, 21);
  const double x2 = 6;
  memcpy(multi + 35, &x2, 8);
  ImagePaint paint2(10, 10, 0, 1, 1, false, false);
  paint2.paintWkb(1, 1, 0, 0, multi, 51);
  BOOST_CHECK_EQUAL(paint2.getPixel(3, 4), 1U);
  BOOST_CHECK_EQUAL(paint2.getPixel(6, 4), 1U);

  double minX = 0, minY = 0, maxX = 0, maxY = 0;
  paint.countPaintWkbArea(wkb, 21, minX, minY, maxX, maxY);
  BOOST_CHECK_EQUAL(minX, 3);
  BOOST_CHECK_EQUAL(maxY, 4);
}

// Server names can be long (a bucket name of 63 characters and the S3 endpoint)

class TestFetcher : public DataFetcher_network
{
 public:
  using DataFetcher_network::getClient;
};

BOOST_AUTO_TEST_CASE(client_of_a_long_server_name)
{
  const std::string server = std::string(63, 'b') + ".s3.dualstack.eu-central-1.amazonaws.com" +
                             std::string(200, 'x');
  TestFetcher fetcher;
  Client* client = fetcher.getClient(server.c_str(), 1, DataFetcher_network::Protocol::HTTP);
  BOOST_REQUIRE(client != nullptr);
  client->setActive(false);
  // The same client is reused
  BOOST_CHECK(fetcher.getClient(server.c_str(), 1, DataFetcher_network::Protocol::HTTP) == client);
}

// The number in front of a unit may have decimals; a long unit text is not a number and a unit

BOOST_AUTO_TEST_CASE(units_with_a_decimal_number)
{
  double value = 0;
  std::string units;
  parseUnits("100 km", value, units);
  BOOST_CHECK_EQUAL(value, 100);
  BOOST_CHECK_EQUAL(units, "km");

  parseUnits("0.5 km", value, units);
  BOOST_CHECK_EQUAL(value, 0.5);
  BOOST_CHECK_EQUAL(units, "km");

  parseUnits("km", value, units);
  BOOST_CHECK_EQUAL(value, 0);
  BOOST_CHECK_EQUAL(units, "km");

  const std::string longUnits(5000, 'm');
  parseUnits(longUnits.c_str(), value, units);
  BOOST_CHECK_EQUAL(units, longUnits);
}

// The new text may contain the old one

BOOST_AUTO_TEST_CASE(replace_all_when_the_new_text_contains_the_old_one)
{
  BOOST_CHECK_EQUAL(stringReplaceAll("a&b&c", "&", "&amp;"), "a&amp;b&amp;c");
  BOOST_CHECK_EQUAL(stringReplaceAll("aXXb", "X", "Y"), "aYYb");
  BOOST_CHECK_EQUAL(stringReplaceAll("abc", "", "Y"), "abc");
}

// Variables are replaced once: the values inserted are not searched for further variables

BOOST_AUTO_TEST_CASE(replace_variables_leaves_the_inserted_values_as_they_are)
{
  std::map<std::string,std::string> variables = {{"a", "$(b)"}, {"b", "x"}, {"c", "$(d"}};
  BOOST_CHECK_EQUAL(replaceVariables("<$(a)> $(b)", variables), "<$(b)> x");
  BOOST_CHECK_EQUAL(replaceVariables("$(c) $(b)", variables), "$(d x");
  BOOST_CHECK_EQUAL(replaceVariables("$(e=1)$(b=2)$(f)!", variables), "1x!");
  BOOST_CHECK_EQUAL(replaceVariables("no variables", variables), "no variables");
  BOOST_CHECK_THROW(replaceVariables("$(b", variables), Fmi::Exception);
}

// A value may name its own variable

BOOST_AUTO_TEST_CASE(replace_variables_with_a_value_naming_its_own_variable)
{
  std::map<std::string,std::string> variables = {{"radius", "$(radius)"}, {"w", "$(w)$(w)"}};
  BOOST_CHECK_EQUAL(replaceVariables("r=\"$(radius=3)\"", variables), "r=\"$(radius)\"");
  BOOST_CHECK_EQUAL(replaceVariables("$(w)", variables), "$(w)$(w)");
}

// The closest index is searched from vectors in ascending and in descending order

BOOST_AUTO_TEST_CASE(closest_index_in_ascending_and_descending_vectors)
{
  FloatVec ascending = {1, 2, 3, 4, 5, 6, 7, 8};
  FloatVec descending = {8, 7, 6, 5, 4, 3, 2, 1};
  for (int i = 0; i < 8; i++)
  {
    BOOST_CHECK_EQUAL(getClosestIndex(ascending, ascending[i]), i);
    BOOST_CHECK_EQUAL(getClosestIndex(descending, descending[i]), i);
  }
}

// Compression into a too small buffer is an error

BOOST_AUTO_TEST_CASE(compress_into_a_too_small_buffer)
{
  std::vector<uchar> data(10000);
  unsigned int seed = 1;
  for (auto& d : data)
    d = rand_r(&seed) & 0xFF;

  std::vector<uchar> compressed(20000);
  uint size = 100;
  BOOST_CHECK(compressData(data.data(), data.size(), compressed.data(), size) != 0);

  size = compressed.size();
  BOOST_CHECK_EQUAL(compressData(data.data(), data.size(), compressed.data(), size), 0);
  std::vector<uchar> decompressed(20000);
  uint decompressedSize = decompressed.size();
  BOOST_CHECK_EQUAL(decompressData(compressed.data(), size, decompressed.data(), decompressedSize), 0);
  BOOST_CHECK_EQUAL(decompressedSize, 10000U);
}

// A streamline image with the maximum length zero must not divide by zero

BOOST_AUTO_TEST_CASE(streamline_image_with_zero_maximum_length)
{
  const int width = 10;
  const int height = 10;
  std::vector<float> direction(width * height, 90);
  std::vector<uint> image(width * height, 0);
  getStreamlineImage(direction.data(), nullptr, image.data(), width, height, 5, 5, 2, 0, 0, 1,
                     0x000000, 0xFFFFFF, 0);
  BOOST_CHECK_EQUAL(image.size(), 100U);
}

// An end tag without a name ("</>") in an XML listing must not crash the parser

BOOST_AUTO_TEST_CASE(xml_end_tag_without_a_name)
{
  const char* xml = "<a><b>x</b></></a>";
  XmlElement root(xml, strlen(xml));
  BOOST_REQUIRE_EQUAL(root.elementList.size(), 1U);
  BOOST_CHECK_EQUAL(root.elementList[0]->tag, "a");
  BOOST_REQUIRE_EQUAL(root.elementList[0]->elementList.size(), 1U);
  BOOST_CHECK_EQUAL(root.elementList[0]->elementList[0]->value, "x");
}

// Truncating a log file with a long path must not overflow the temporary file name

BOOST_AUTO_TEST_CASE(truncate_a_log_file_with_a_long_name)
{
  char tmpl[] = "/tmp/gridfilestest-XXXXXX";
  const std::string dir = mkdtemp(tmpl);
  const std::string filename = dir + "/" + std::string(200, 'x') + ".log";
  {
    Log log;
    log.init(true, filename.c_str(), 1000, 500);
    log.open();
    for (int i = 0; i < 100; i++)
      log.print("a line of the log file for the truncate test\n");
    log.truncate();
    log.close();
  }
  const auto size = std::filesystem::file_size(filename);
  std::size_t files = 0;
  for (const auto& entry : std::filesystem::directory_iterator(dir))
  {
    (void)entry;
    files++;
  }
  std::filesystem::remove_all(dir);
  BOOST_CHECK(size > 0 && size <= 500);
  BOOST_CHECK_EQUAL(files, 1U);
}

// A bit line file with more changes than the file can hold is read as an empty line

BOOST_AUTO_TEST_CASE(bit_line_file_with_too_many_changes)
{
  const uint header[3] = {100, 1000, 7};
  GridTest::TempFile file(std::string(reinterpret_cast<const char*>(header), sizeof(header)));
  BitLine line;
  line.readFromFile(file.name().c_str());
  BOOST_CHECK_EQUAL(line.getChangeCount(), 0U);
  BOOST_CHECK(!line.getBit(10));
  BOOST_CHECK(!line.isAllOnes());
}

// A failed write of a JPEG file is reported with an exception, the process must not exit

BOOST_AUTO_TEST_CASE(jpeg_save_to_a_full_device)
{
  std::vector<uint> image(100 * 100, 0x123456);
  BOOST_CHECK_THROW(jpeg_save("/dev/full", image.data(), 100, 100, 90), Fmi::Exception);
}

// The change index equal to the number of changes is out of range

BOOST_AUTO_TEST_CASE(bit_line_change_index_out_of_range)
{
  // The line takes the array and uses the first three positions; the fourth is not a change
  auto* positions = new uint[4]{2, 5, 7, 99};
  BitLine line;
  line.setValue(10, positions, 3, true);
  BOOST_CHECK_EQUAL(line.getChange(2), 7U);
  BOOST_CHECK_EQUAL(line.getChange(3), 0U);
}

// An HTTP error page is not file content: a status of 400 or more is a read error

namespace
{
// Answers the given number of requests on a local port with 404 and an error page
class ErrorServer
{
 public:
  explicit ErrorServer(int requests)
  {
    mSocket = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = 0;
    BOOST_REQUIRE(bind(mSocket, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0);
    BOOST_REQUIRE(listen(mSocket, 4) == 0);
    socklen_t len = sizeof(addr);
    getsockname(mSocket, reinterpret_cast<sockaddr*>(&addr), &len);
    mPort = ntohs(addr.sin_port);
    mThread = std::thread(
        [this, requests]
        {
          for (int i = 0; i < requests; i++)
          {
            int fd = accept(mSocket, nullptr, nullptr);
            if (fd < 0)
              return;
            std::string request;
            char buf[1024];
            while (request.find("\r\n\r\n") == std::string::npos)
            {
              auto n = read(fd, buf, sizeof(buf));
              if (n <= 0)
                break;
              request.append(buf, n);
            }
            const std::string body = "<html>Not Found</html>";
            const std::string response =
                "HTTP/1.1 404 Not Found\r\nContent-Length: " + std::to_string(body.size()) +
                "\r\nContent-Range: bytes 0-0/22\r\nConnection: close\r\n\r\n" +
                (request.rfind("HEAD", 0) == 0 ? std::string() : body);
            auto ret = write(fd, response.data(), response.size());
            (void)ret;
            close(fd);
          }
        });
  }
  ~ErrorServer()
  {
    mThread.join();
    close(mSocket);
  }
  std::string server() const { return "127.0.0.1:" + std::to_string(mPort); }

 private:
  int mSocket = -1;
  int mPort = 0;
  std::thread mThread;
};
}  // namespace

BOOST_AUTO_TEST_CASE(http_error_status_is_a_read_error)
{
  ErrorServer server(2);
  TestFetcher fetcher;
  std::vector<char> data(100);
  int n = fetcher.getData(DataFetcher_network::ServerType::HTTPD,
                          DataFetcher_network::Protocol::HTTP, server.server().c_str(), "/file",
                          0, 10, data.data());
  BOOST_CHECK_EQUAL(n, 0);
  BOOST_CHECK_EQUAL(fetcher.getFileSize(DataFetcher_network::ServerType::HTTPD,
                                        DataFetcher_network::Protocol::HTTP,
                                        server.server().c_str(), "/file"),
                    -1);
}

// The reference time of NetCDF time units may end with a time zone

BOOST_AUTO_TEST_CASE(netcdf_time_units_with_a_time_zone)
{
  for (const char* units : {"hours since 2024-01-02 03:04:05", "hours since 2024-01-02 03:04:05 UTC",
                            "hours since 2024-01-02 03:04:05 +00:00"})
  {
    int year = 0, month = 0, day = 0, hour = 0, minute = 0, second = 0;
    time_t unitSize = 0;
    parseNetCdfTime(units, year, month, day, hour, minute, second, unitSize);
    BOOST_TEST_CONTEXT(units)
    {
      BOOST_CHECK_EQUAL(unitSize, 3600);
      BOOST_CHECK_EQUAL(year, 2024);
      BOOST_CHECK_EQUAL(month, 1);
      BOOST_CHECK_EQUAL(day, 2);
      BOOST_CHECK_EQUAL(hour, 3);
      BOOST_CHECK_EQUAL(minute, 4);
      BOOST_CHECK_EQUAL(second, 5);
    }
  }
}

// The last line of a CSV file does not need to end with a newline

BOOST_AUTO_TEST_CASE(csv_file_without_a_final_newline)
{
  GridTest::TempFile file("a;b;c\nd;e;f");
  std::vector<std::vector<std::string>> records;
  readCsvFile(file.name().c_str(), records);
  BOOST_REQUIRE_EQUAL(records.size(), 2U);
  BOOST_REQUIRE_EQUAL(records[0].size(), 3U);
  BOOST_REQUIRE_EQUAL(records[1].size(), 3U);
  BOOST_CHECK_EQUAL(records[0][2], "c");
  BOOST_CHECK_EQUAL(records[1][2], "f");
}

// An empty last field is kept also on a last line without a newline

BOOST_AUTO_TEST_CASE(csv_file_with_an_empty_last_field_and_no_final_newline)
{
  GridTest::TempFile file("a;b;\nd;e;");
  std::vector<std::vector<std::string>> records;
  readCsvFile(file.name().c_str(), records);
  BOOST_REQUIRE_EQUAL(records.size(), 2U);
  BOOST_REQUIRE_EQUAL(records[0].size(), 3U);
  BOOST_REQUIRE_EQUAL(records[1].size(), 3U);
  BOOST_CHECK_EQUAL(records[0][2], "");
  BOOST_CHECK_EQUAL(records[1][1], "e");
  BOOST_CHECK_EQUAL(records[1][2], "");
}

// A polygon reaching outside the grid gives only points of the grid

BOOST_AUTO_TEST_CASE(points_inside_a_polygon_reaching_outside_the_grid)
{
  T::Coordinate_vec polygon = {{-5, 2}, {15, 2}, {15, 14}, {-5, 14}, {-5, 2}};
  std::vector<T::Point> points;
  getPointsInsidePolygon(10, 10, polygon, points);

  // Rows 2..9 of all the ten columns
  BOOST_CHECK_EQUAL(points.size(), 80U);
  for (const auto& point : points)
  {
    BOOST_CHECK_MESSAGE(point.x() >= 0 && point.x() < 10 && point.y() >= 2 && point.y() < 10,
                        "point " << point.x() << "," << point.y() << " is outside the grid");
  }
}
