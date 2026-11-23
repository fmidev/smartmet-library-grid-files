// Tests for the general, graph and network helper functions of src/common

#define BOOST_TEST_MODULE GeneralFunctionsTest
#include <boost/test/included/unit_test.hpp>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include "TestCommon.h"
#include "../src/common/DataFetcher_network.h"
#include "../src/common/GeneralFunctions.h"
#include "../src/common/GraphFunctions.h"
#include "../src/common/ImagePaint.h"
#include "../src/common/Typedefs.h"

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
