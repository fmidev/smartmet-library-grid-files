#include "GeneralFunctions.h"
#include <arpa/inet.h>
#include <dirent.h>
#include <fnmatch.h>
#include <macgyver/StringConversion.h>
#include <macgyver/TimeParser.h>
#include <macgyver/LocalDateTime.h>
#include <macgyver/TimeZones.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <unistd.h>
#include <zlib.h>
#include <boost/algorithm/string.hpp>
#include <boost/archive/iterators/base64_from_binary.hpp>
#include <boost/archive/iterators/binary_from_base64.hpp>
#include <boost/archive/iterators/transform_width.hpp>
#include <openssl/sha.h>
#include <openssl/hmac.h>
#include <openssl/err.h>
#include <macgyver/Exception.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <set>
#include <sstream>
#include <string>
#include <vector>
#include <cctype>
#include <ctime>
#include <exception>
#include <utility>
#include "Coordinate.h"
#include "../grid/Typedefs.h"
#include <fmt/format.h>

#define NUM(a) ((a)-'0')


namespace fs = std::filesystem;

namespace SmartMet
{

namespace
{
Fmi::TimeZones itsTimeZones;
}  // namespace


/*! \brief Converts an unsigned 64-bit integer to a hexadecimal string. */

std::string uint64_toHex(UInt64 value)
{
  try
  {
    std::string st = fmt::format("0x{:X}", value);
    return std::string(st);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}

#if 0
int num_compare(uint& v1, uint& v2)
{
  try
  {
    if (v1 == v2) return 0;

    if (v1 < v2) return -1;

    return 1;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}

int num_compare(char& v1, char& v2)
{
  try
  {
    if (v1 == v2) return 0;

    if (v1 < v2) return -1;

    return 1;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}

int num_compare(uchar& v1, uchar& v2)
{
  try
  {
    if (v1 == v2) return 0;

    if (v1 < v2) return -1;

    return 1;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}

int num_compare(short& v1, short& v2)
{
  try
  {
    if (v1 == v2) return 0;

    if (v1 < v2) return -1;

    return 1;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}

int num_compare(ushort& v1, ushort& v2)
{
  try
  {
    if (v1 == v2) return 0;

    if (v1 < v2) return -1;

    return 1;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}

int num_compare(int& v1, int& v2)
{
  try
  {
    if (v1 == v2) return 0;

    if (v1 < v2) return -1;

    return 1;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}

int num_compare(UInt64& v1, UInt64& v2)
{
  try
  {
    if (v1 == v2) return 0;

    if (v1 < v2) return -1;

    return 1;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}

int num_compare(Int64& v1, Int64& v2)
{
  try
  {
    if (v1 == v2) return 0;

    if (v1 < v2) return -1;

    return 1;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}

int num_compare(float& v1, float& v2)
{
  try
  {
    if (v1 == v2) return 0;

    if (v1 < v2) return -1;

    return 1;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}

int num_compare(double& v1, double& v2)
{
  try
  {
    if (v1 == v2) return 0;

    if (v1 < v2) return -1;

    return 1;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}

int time_compare(time_t v1, time_t v2)
{
  try
  {
    if (v1 == v2) return 0;

    if (v1 < v2) return -1;

    return 1;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}
#endif


/*! \brief Sleeps for the specified number of seconds and microseconds. */

void time_usleep(int _sec, int _usec)
{
  timespec r1{};
  timespec r2{};
  r1.tv_sec = _sec;
  r1.tv_nsec = _usec;  // * 1000;
  nanosleep(&r1, &r2);
}



/*! \brief Computes x raised to an integer power y. */

double int_power(double x, int y)
{
  try
  {
    double value = 0;
    if (y < 0)
    {
      y = -y;
      x = 1.0 / x;
    }
    value = 1.0;

    while (y)
    {
      if (y & 1)
      {
        value *= x;
      }
      x = x * x;
      y >>= 1;
    }
    return value;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Converts IEEE floating-point values to IBM floating-point format. */

void ieee2ibm(void *to, void *from, int len)
{
  unsigned fr = 0; /* fraction */
  int exp = 0;     /* exponent */
  int sgn = 0;     /* sign */

  for (; len-- > 0; to = (char *)to + 4, from = (char *)from + 4)
  {
    /* split into sign, exponent, and fraction */
    memcpy(&fr, from, 4);   /* pick up value (a cast would break the aliasing rules, and
                               an optimizing compiler may then convert every value to zero) */
    sgn = fr >> 31;         /* save sign */
    fr <<= 1;               /* shift sign out */
    exp = fr >> 24;         /* save exponent */
    fr <<= 8;               /* shift exponent out */

    if (exp == 255)
    { /* infinity (or NAN) - map to largest */
      fr = 0xffffff00;
      exp = 0x7f;
      goto done;
    }
    else if (exp > 0) /* add assumed digit */
      fr = (fr >> 1) | 0x80000000;
    else if (fr == 0) /* short-circuit for zero */
      goto done;

    /* adjust exponent from base 2 offset 127 radix point after first digit
       to base 16 offset 64 radix point before first digit */
    exp += 130;
    fr >>= -exp & 3;
    exp = (exp + 3) >> 2;

    /* (re)normalize */
    while (fr < 0x10000000)
    { /* never executed for normalized input */
      --exp;
      fr <<= 4;
    }

  done:
    /* put the pieces back together and return it */
    fr = (fr >> 8) | (exp << 24) | (sgn << 31);
    fr = htonl(fr);
    memcpy(to, &fr, 4);
  }
}



/*! \brief Converts a single IEEE float to IBM float format. */

float ieee2ibm(float value)
{
  try
  {
    float f = 0;
    ieee2ibm(&f, &value, 1);
    return f;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Converts an IBM float to IEEE float format. */

float ibm2ieee(float ibmFloat)
{
  try
  {
    auto *v = reinterpret_cast<unsigned char *>(&ibmFloat);
    unsigned char a = v[0];
    unsigned char b = v[1];
    unsigned char c = v[2];
    unsigned char d = v[3];

    int mant = (b & 0xFF) << 16 | (c & 0xFF) << 8 | (d & 0xFF);
    if (mant == 0) return 0.0;

    int sgn = -(((a & 128) >> 6) - 1);
    int exp = (a & 127) - 64;

    return (float)(sgn * int_power(16.0, exp - 6) * mant);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



namespace
{
// The value as a multiple of the unit of its IBM float: an IBM float is a 24 bit fraction
// times a power of 16, so a value below 16^e has the unit 16^(e-6).

double ibmFloatUnit(double value)
{
  int k = 0;
  std::frexp(value, &k);                      // |value| < 2^k
  int e = (k >= 0 ? (k + 3) / 4 : -((-k) / 4));   // the smallest e with 2^k <= 16^e
  return std::ldexp(1.0, 4 * (e - 6));
}
}  // namespace



/*! \brief Returns the largest value not above the given value which an IBM float stores
           exactly (ieee2ibm cuts the extra bits of a float instead, i.e. rounds towards zero). */

float ibmFloatFloor(double value)
{
  try
  {
    if (value == 0 || !std::isfinite(value))
      return C_FLOAT(value);

    double unit = ibmFloatUnit(value);
    return C_FLOAT(std::floor(value / unit) * unit);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Returns the value nearest to the given value which an IBM float stores exactly. */

float ibmFloatRound(double value)
{
  try
  {
    if (value == 0 || !std::isfinite(value))
      return C_FLOAT(value);

    double unit = ibmFloatUnit(value);
    return C_FLOAT(std::round(value / unit) * unit);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Computes n raised to the power s as used by the GRIB scaling formula. */

double grib_power(long s, long n)
{
  try
  {
    double divisor = 1.0;
    while (s < 0)
    {
      divisor = divisor / C_DOUBLE(n);
      s++;
    }
    while (s > 0)
    {
      divisor = divisor * C_DOUBLE(n);
      s--;
    }
    return divisor;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Returns an indentation string of 2*size spaces. */

std::string space(uint size)
{
  try
  {
    return std::string(2*size, ' ');
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Returns the current wall-clock time in microseconds since the epoch. */

UInt64 getTime()
{
  try
  {
    struct timeval tt{};
    gettimeofday(&tt, nullptr);
    return 1000000 * tt.tv_sec + tt.tv_usec;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Returns the modification time of the given file. */

time_t getFileModificationTime(const char *filename)
{
  try
  {
    struct stat buf{};
    if (stat(filename, &buf) == 0) return buf.st_mtime;

    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Copies a source file to a target file, aborting if shutdown is requested. */

void copyFile(const char *sourceFileName,const char *targetFileName,const bool& shutdownRequested)
{
  try
  {
    FILE *sFile = fopen(sourceFileName,"r");
    if (sFile == nullptr)
    {
      Fmi::Exception exception(BCP, "Cannot open file for reading!", nullptr);
      exception.addParameter("sourceFileName",sourceFileName);
      throw exception;
    }

    FILE *tFile = fopen(targetFileName,"w");
    if (tFile == nullptr)
    {
      (void)fclose(sFile);
      Fmi::Exception exception(BCP, "Cannot open file for writing!", nullptr);
      exception.addParameter("targetFileName",targetFileName);
      throw exception;
    }

    std::vector<char> bufVec(1000000);
    char *buf = bufVec.data();
    int nr = 0;
    while (!shutdownRequested && (nr = fread(buf,1,1000000,sFile)) > 0)
    {
      if (!shutdownRequested && fwrite(buf,1,nr,tFile) != static_cast<size_t>(nr))
      {
        (void)fclose(sFile);
        (void)fclose(tFile);
        Fmi::Exception exception(BCP, "File write failed!", nullptr);
        exception.addParameter("targetFileName",targetFileName);
        throw exception;
      }
    }

    (void)fclose(sFile);
    if (fclose(tFile) != 0)
      throw Fmi::Exception(BCP, "Failed to close the output file");

    // Checking that the source file and the target file have the same size.

    struct stat s1{};
    struct stat s2{};
    if (stat(sourceFileName, &s1) == 0 && stat(targetFileName, &s2) == 0  &&  s1.st_size == s2.st_size)
      return;

    Fmi::Exception exception(BCP, "File copy failed!", nullptr);
    exception.addParameter("sourceFileName",sourceFileName);
    exception.addParameter("targetFileName",targetFileName);
    throw exception;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}




/*! \brief Returns the size in bytes of the named file, or -1 on error. */

Int64 getFileSize(const char *filename)
{
  try
  {
    if (filename == nullptr)
      return -1;

    struct stat buf{};
    if (stat(filename, &buf) == 0)
      return (Int64)buf.st_size;

    return -1;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Returns the size in bytes of an open FILE stream, or -1 on error. */

Int64 getFileSize(FILE *file)
{
  try
  {
    if (file == nullptr)
      return -1;

    int fd = fileno(file);

    struct stat buf{};
    if (fstat(fd, &buf) == 0)
      return (Int64)buf.st_size;

    return -1;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Replaces all occurrences of a substring within a string. */

std::string stringReplaceAll(const std::string& st,const std::string& oldStr,const std::string& newStr)
{
  try
  {
    std::string s = st;
    if (oldStr.empty())
      return s;

    // The search continues after the replacement, which may contain the old string
    std::size_t fp = s.find(oldStr);
    while (fp != std::string::npos)
    {
      s.replace(fp,oldStr.length(),newStr);
      fp = s.find(oldStr,fp + newStr.length());
    }
    return s;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Computes a numeric hash id from the first len characters of a string. */

uint stringToId(const char *str, uint len)
{
  try
  {
    if (str == nullptr) return 0;

    UInt64 id = 0;
    uint idx = 0;

    while (str[idx] != '\0' && idx < len)
    {
      id = id + C_UINT(str[idx]) * (idx + 123) + str[idx];
      idx++;
    }
    return C_UINT(id & 0xFFFFFFFF);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Computes a numeric hash id from a null-terminated string. */

uint stringToId(const char *str)
{
  try
  {
    if (str == nullptr) return 0;

    uint len = strlen(str);
    return stringToId(str, len);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Extracts an integer from a substring of a C string. */

int getInt(const char *str, uint startIdx, uint len)
{
  try
  {
    std::string buf(str + startIdx, strnlen(str + startIdx, len));
    return toInt32(buf.c_str());
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Converts a broken-down local time in the given timezone to a UTC time_t. */

time_t mktime_tz(struct tm *tm, const char *tzone)
{
  try
  {
    const char *tzo = "UTC";
    if (tzone == nullptr || tzone[0] == '\0')
      tzone = getenv("TZ");

    if (tzone == nullptr || tzone[0] == '\0')
      tzone = (char*)tzo;

    auto zone = itsTimeZones.time_zone_from_string(tzone);

    Fmi::TimeDuration td(tm->tm_hour,tm->tm_min,tm->tm_sec,0);
    Fmi::Date d(tm->tm_year + 1900,tm->tm_mon + 1,tm->tm_mday);
    Fmi::DateTime pt(d, td);

    Fmi::LocalDateTime ldt(pt.date(), pt.time_of_day(), zone, Fmi::LocalDateTime::EXCEPTION_ON_ERROR);
    Fmi::DateTime t = ldt.utc_time();

    time_t tt = (t - Fmi::date_time::from_time_t(0)).total_seconds();
    return tt;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Fills a tm struct with the local time in the given timezone. */

struct tm *localtime_tz(time_t t, struct tm *tt, const char *tzone)
{
  try
  {
    const char *tzo = "UTC";
    if (tzone == nullptr || tzone[0] == '\0')
      tzone = getenv("TZ");

    if (tzone == nullptr || tzone[0] == '\0')
      tzone = (char*)tzo;

    auto zone = itsTimeZones.time_zone_from_string(tzone);

    Fmi::DateTime pt(Fmi::Date(1970,1,1));
    pt = pt + Fmi::Seconds(static_cast<long>(t));
    Fmi::LocalDateTime ldt(pt, zone);
    Fmi::DateTime ltp = ldt.local_time();


    std::tm timetm = Fmi::date_time::to_tm(ltp.date());
    Fmi::TimeDuration td = ltp.time_of_day();

    tt->tm_year = timetm.tm_year;
    tt->tm_mon = timetm.tm_mon;
    tt->tm_mday = timetm.tm_mday;
    tt->tm_year = timetm.tm_year;
    tt->tm_hour = static_cast<int>(td.hours());
    tt->tm_min = static_cast<int>(td.minutes());
    tt->tm_sec = static_cast<int>(td.seconds());
    tt->tm_isdst = timetm.tm_isdst; // -1; // -1 used when dst info is unknown

    return tt;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Converts a local ISO timestamp string in the given timezone to a UTC time_t. */

time_t localTimeToTimeT(const std::string& localTime, const char *tzone)
{
  try
  {
    if (localTime.length() != 15)
    {
      Fmi::Exception exception(BCP,"Invalid timestamp format (expected YYYYMMDDTHHMMSS)!");
      exception.addParameter("timestamp", localTime);
      throw exception;
    }

    const char *str = localTime.c_str();

    struct tm tt{};
    tt.tm_year = getInt(str, 0, 4) - 1900; /* Year - 1900 */
    tt.tm_mon = getInt(str, 4, 2) - 1;     /* Month (0-11) */
    tt.tm_mday = getInt(str, 6, 2);        /* Day of the month (1-31) */
    tt.tm_hour = getInt(str, 9, 2);
    /* Hours (0-23) */
    tt.tm_min = getInt(str, 11, 2);
    /* Minutes (0-59) */
    tt.tm_sec = getInt(str, 13, 2);
    /* Seconds (0-60) */
    tt.tm_isdst = -1; /* Daylight saving time */

    return mktime_tz(&tt, tzone);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Converts a UTC ISO timestamp C string to a time_t. */

time_t utcTimeToTimeT(const char *utcTime)
{
  try
  {
    if (utcTime == nullptr || strlen(utcTime) != 15)
      throw Fmi::Exception(BCP, "Invalid timestamp format (expected YYYYMMDDTHHMMSS)!");

    struct tm tt{};
    tt.tm_year = getInt(utcTime, 0, 4) - 1900; /* Year - 1900 */
    tt.tm_mon = getInt(utcTime, 4, 2) - 1;     /* Month (0-11) */
    tt.tm_mday = getInt(utcTime, 6, 2);        /* Day of the month (1-31) */
    tt.tm_hour = getInt(utcTime, 9, 2);
    /* Hours (0-23) */
    tt.tm_min = getInt(utcTime, 11, 2);
    /* Minutes (0-59) */
    tt.tm_sec = getInt(utcTime, 13, 2);
    /* Seconds (0-60) */
    tt.tm_isdst = -1; /* Daylight saving time */

    return mktime_tz(&tt, "UTC");
  }
  catch (...)
  {
    Fmi::Exception exception(BCP, "Operation failed!", nullptr);
    exception.addParameter("utcTime",utcTime);
    throw exception;
  }
}




/*! \brief Converts a UTC ISO timestamp std::string to a time_t. */

time_t utcTimeToTimeT(const std::string& utcTime)
{
  try
  {
    return utcTimeToTimeT(utcTime.c_str());
  }
  catch (...)
  {
    Fmi::Exception exception(BCP, "Operation failed!", nullptr);
    exception.addParameter("utcTime",utcTime);
    throw exception;
  }
}



/*! \brief Converts year/month/day/hour/minute/second UTC components to a time_t. */

time_t utcTimeToTimeT(int year,int month,int day,int hour,int minute,int second)
{
  try
  {
    struct tm tt{};
    tt.tm_year = year - 1900;
    tt.tm_mon = month - 1;
    tt.tm_mday = day;
    tt.tm_hour = hour;
    tt.tm_min = minute;
    tt.tm_sec = second;
    tt.tm_isdst = -1;

    return mktime_tz(&tt, "UTC");
  }
  catch (...)
  {
    Fmi::Exception exception(BCP, "Operation failed!", nullptr);
    throw exception;
  }
}



/*! \brief Splits an ISO timestamp into year, month, day, hour, minute and second integers. */

void splitTimeString(const std::string& timeStr, int &year, int &month, int &day, int &hour, int &minute, int &second)
{
  try
  {
    if (timeStr.length() != 15)
      throw Fmi::Exception(BCP, "Invalid timestamp format (expected YYYYMMDDTHHMMSS)!");

    const char *str = timeStr.c_str();

    year = getInt(str, 0, 4);
    month = getInt(str, 4, 2);
    day = getInt(str, 6, 2);
    hour = getInt(str, 9, 2);
    minute = getInt(str, 11, 2);
    second = getInt(str, 13, 2);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Splits an ISO timestamp into compact short/uchar date and time components. */

void splitTimeString(const std::string& timeStr, short &year, uchar &month, uchar &day, uchar &hour, uchar &minute, uchar &second)
{
  try
  {
    if (timeStr.length() != 15)
      throw Fmi::Exception(BCP, "Invalid timestamp format (expected YYYYMMDDTHHMMSS)!");

    const char *str = timeStr.c_str();

    year = C_SHORT(getInt(str, 0, 4));
    month = C_UCHAR(getInt(str, 4, 2));
    day = C_UCHAR(getInt(str, 6, 2));
    hour = C_UCHAR(getInt(str, 9, 2));
    minute = C_UCHAR(getInt(str, 11, 2));
    second = C_UCHAR(getInt(str, 13, 2));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Formats a time_t as a local-time ISO timestamp string in the given timezone. */

std::string localTimeFromTimeT(time_t t, const char *tzone)
{
  try
  {
    struct tm tt{};
    localtime_tz(t, &tt, tzone);

    std::string buf = fmt::format("{:04d}{:02d}{:02d}T{:02d}{:02d}{:02d}",
            tt.tm_year + 1900,
            tt.tm_mon + 1,
            tt.tm_mday,
            tt.tm_hour,
            tt.tm_min,
            tt.tm_sec);
    std::string str = buf;
    return str;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Formats a time_t as a UTC ISO timestamp string. */

std::string utcTimeFromTimeT(time_t t)
{
  try
  {
    return Fmi::to_iso_string(t);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Converts a local DateTime in the given timezone to UTC. */

Fmi::DateTime localTimeToUtc(const Fmi::DateTime& localTime,const Fmi::TimeZonePtr& tz)
{
  // Used inteentionally boost::(local|posix_time) here to force update
  // after macgyver changes (AP)
  try
  {
    auto lTime = Fmi::TimeParser::make_time(localTime.date(), localTime.time_of_day(), tz);
    return lTime.utc_time();
  }
  catch(const std::exception&)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}


/*! \brief Converts a local-time ISO string in the given timezone to a UTC ISO string. */

std::string localTimeToUtc(const std::string& localTime, const Fmi::TimeZonePtr& tz)
{
  try
  {
    auto ptime = Fmi::TimeParser::parse_iso(localTime);
    Fmi::LocalDateTime localTime(ptime, tz);
    auto lTime = Fmi::TimeParser::make_time(localTime.date(), localTime.time_of_day(), tz);
    return Fmi::to_iso_string(lTime.utc_time());
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Converts an Fmi::DateTime to a time_t. */

time_t toTimeT(const Fmi::DateTime& tim)
{
  try
  {
    return tim.as_time_t();
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Returns the given UTC ISO timestamp shifted by the specified number of seconds. */

std::string addSeconds(const std::string& timeStr, int seconds)
{
  try
  {
    time_t t = utcTimeToTimeT(timeStr);
    t = t + seconds;
    return utcTimeFromTimeT(t);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Parses a C string into an 8-bit signed integer. */

char toInt8(const char *str)
{
  try
  {
    if (str == nullptr || str[0] == '\0') return 0;

    return static_cast<char>(strtoll(str, nullptr, 10));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr).addDetail(str);
  }
}



/*! \brief Parses a C string into a 16-bit signed integer. */

short toInt16(const char *str)
{
  try
  {
    if (str == nullptr || str[0] == '\0') return 0;

    return static_cast<short>(strtoll(str, nullptr, 10));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr).addDetail(str);
  }
}



/*! \brief Parses a C string into a 32-bit signed integer. */

int toInt32(const char *str)
{
  try
  {
    if (str == nullptr || str[0] == '\0') return 0;

    return static_cast<int>(strtoll(str, nullptr, 10));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr).addDetail(str);
  }
}



/*! \brief Parses a C string into a 64-bit signed integer. */

Int64 toInt64(const char *str)
{
  try
  {
    if (str == nullptr || str[0] == '\0') return 0;

    return strtoll(str, nullptr, 10);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr).addDetail(str);
  }
}



/*! \brief Parses a C string into a size_t value. */

size_t toSize_t(const char *str)
{
  try
  {
    if (str == nullptr || str[0] == '\0') return 0;

    return static_cast<size_t>(strtoll(str, nullptr, 10));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr).addDetail(str);
  }
}



/*! \brief Parses a C string into an 8-bit unsigned integer. */

uchar toUInt8(const char *str)
{
  try
  {
    if (str == nullptr || str[0] == '\0') return 0;

    return static_cast<uchar>(strtoll(str, nullptr, 10));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr).addDetail(str);
  }
}



/*! \brief Parses a C string into a 16-bit unsigned integer. */

ushort toUInt16(const char *str)
{
  try
  {
    if (str == nullptr || str[0] == '\0') return 0;

    return static_cast<ushort>(strtoll(str, nullptr, 10));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr).addDetail(str);
  }
}



/*! \brief Parses a C string into a 32-bit unsigned integer. */

uint toUInt32(const char *str)
{
  try
  {
    if (str == nullptr || str[0] == '\0') return 0;

    return static_cast<uint>(strtoll(str, nullptr, 10));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr).addDetail(str);
  }
}



/*! \brief Parses a C string into a 64-bit unsigned integer. */

UInt64 toUInt64(const char *str)
{
  try
  {
    if (str == nullptr || str[0] == '\0') return 0;

    return std::stoull(str);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr).addDetail(str);
  }
}



/*! \brief Parses a C string into a float. */

float toFloat(const char *str)
{
  try
  {
    // Make sure that the environment variable LC_NUMERIC is defined
    // correctly (export LC_NUMERIC="en_US.UTF-8").

    if (str == nullptr)
      return 0.0;

    return C_FLOAT(strtod(str, nullptr));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr).addDetail(str);
  }
}




/*! \brief Parses a C string into a double. */

double toDouble(const char *str)
{
  try
  {
    // Make sure that the environment variable LC_NUMERIC is defined
    // correctly (export LC_NUMERIC="en_US.UTF-8").

    if (str == nullptr)
      return 0.0;

    return strtod(str, nullptr);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr).addDetail(str);
  }
}




/*! \brief Parses an std::string into an 8-bit signed integer. */

char toInt8(const std::string &str)
{
  try
  {
    return toInt8(str.c_str());
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr).addDetail(str);
  }
}



/*! \brief Parses an std::string into a 16-bit signed integer. */

short toInt16(const std::string &str)
{
  try
  {
    return toInt16(str.c_str());
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr).addDetail(str);
  }
}



/*! \brief Parses an std::string into a 32-bit signed integer. */

int toInt32(const std::string &str)
{
  try
  {
    return toInt32(str.c_str());
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr).addDetail(str);
  }
}



/*! \brief Parses an std::string into a 64-bit signed integer. */

Int64 toInt64(const std::string &str)
{
  try
  {
    return toInt64(str.c_str());
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr).addDetail(str);
  }
}



/*! \brief Parses an std::string into an 8-bit unsigned integer. */

uchar toUInt8(const std::string &str)
{
  try
  {
    return toUInt8(str.c_str());
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr).addDetail(str);
  }
}



/*! \brief Parses an std::string into a 16-bit unsigned integer. */

ushort toUInt16(const std::string &str)
{
  try
  {
    return toUInt16(str.c_str());
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr).addDetail(str);
  }
}



/*! \brief Parses an std::string into a 32-bit unsigned integer. */

uint toUInt32(const std::string &str)
{
  try
  {
    return toUInt32(str.c_str());
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr).addDetail(str);
  }
}



/*! \brief Parses an std::string into a 64-bit unsigned integer. */

UInt64 toUInt64(const std::string &str)
{
  try
  {
    return toUInt64(str.c_str());
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr).addDetail(str);
  }
}



/*! \brief Parses an std::string into a float. */

float toFloat(const std::string &str)
{
  try
  {
    return toFloat(str.c_str());
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr).addDetail(str);
  }
}



/*! \brief Parses an std::string into a double. */

double toDouble(const std::string &str)
{
  try
  {
    return toDouble(str.c_str());
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr).addDetail(str);
  }
}



/*! \brief Parses an std::string into a size_t value. */

size_t toSize_t(const std::string &str)
{
  try
  {
    return toSize_t(str.c_str());
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr).addDetail(str);
  }
}



/*! \brief Returns a placeholder string for a 16-byte char array value. */

std::string toString(std::array<char, 16> /*value*/)
{
  try
  {
    std::string str = "Array[16]";
    return str;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Converts an int8_t value to its string representation. */

std::string toString(std::int8_t value)
{
  try
  {
    return Fmi::to_string(C_INT(value));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Converts an int16_t value to its string representation. */

std::string toString(std::int16_t value)
{
  try
  {
    return Fmi::to_string(value);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Converts an int32_t value to its string representation. */

std::string toString(std::int32_t value)
{
  try
  {
    return Fmi::to_string(value);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Converts an int64_t value to its string representation. */

std::string toString(std::int64_t value)
{
  try
  {
    return Fmi::to_string(value);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Converts a uint8_t value to its string representation. */

std::string toString(std::uint8_t value)
{
  try
  {
    return Fmi::to_string(C_UINT(value));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Converts a uint16_t value to its string representation. */

std::string toString(std::uint16_t value)
{
  try
  {
    return Fmi::to_string(value);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Converts a uint32_t value to its string representation. */

std::string toString(std::uint32_t value)
{
  try
  {
    return Fmi::to_string(value);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Converts a uint64_t value to its string representation. */

std::string toString(std::uint64_t value)
{
  try
  {
    return Fmi::to_string(value);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Converts a float value to a string with three decimal digits. */

std::string toString(float value)
{
  try
  {
    std::string tmp = fmt::format("{:.3f}", value);
    return std::string(tmp);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Converts a double value to a string with three decimal digits. */

std::string toString(double value)
{
  try
  {
    std::string tmp = fmt::format("{:.3f}", value);
    return std::string(tmp);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Returns the given string unchanged. */

std::string toString(const std::string& value)
{
  try
  {
    return value;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Converts an optional UInt8 to a string, returning empty if unset. */

std::string toString(T::UInt8_opt value)
{
  try
  {
    if (!value) return std::string("");

    return Fmi::to_string(C_UINT(*value));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Converts an optional UInt16 to a string, returning empty if unset. */

std::string toString(T::UInt16_opt value)
{
  try
  {
    if (!value) return std::string("");

    return Fmi::to_string(*value);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Converts an optional UInt32 to a string, returning empty if unset. */

std::string toString(T::UInt32_opt value)
{
  try
  {
    if (!value) return std::string("");

    return Fmi::to_string(*value);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Converts an optional UInt64 to a string, returning empty if unset. */

std::string toString(T::UInt64_opt value)
{
  try
  {
    if (!value) return std::string("");

    return Fmi::to_string(*value);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Converts an optional Int8 to a string, returning empty if unset. */

std::string toString(T::Int8_opt value)
{
  try
  {
    if (!value) return std::string("");

    return Fmi::to_string(C_INT(*value));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Converts an optional Int16 to a string, returning empty if unset. */

std::string toString(T::Int16_opt value)
{
  try
  {
    if (!value) return std::string("");

    return Fmi::to_string(*value);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Converts an optional Int32 to a string, returning empty if unset. */

std::string toString(T::Int32_opt value)
{
  try
  {
    if (!value) return std::string("");

    return Fmi::to_string(*value);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Converts an optional Int64 to a string, returning empty if unset. */

std::string toString(T::Int64_opt value)
{
  try
  {
    if (!value) return std::string("");

    return Fmi::to_string(*value);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}


/*! \brief Converts an Fmi::DateTime to an ISO timestamp string. */

std::string toString(const Fmi::DateTime& time)
{
  try
  {
    return Fmi::to_iso_string(time);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Returns a lower-case copy of the given C string. */

std::string toLowerString(const char *sourceString)
{
  try
  {
    std::string s(sourceString);
    return toLowerString(s);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Returns a lower-case copy of the given std::string. */

std::string toLowerString(const std::string& sourceString)
{
  try
  {
    std::string destinationString;

    // Allocate the destination space
    destinationString.resize(sourceString.size());

    // Convert the source string to lower case storing the result in destination string
    std::transform(sourceString.begin(), sourceString.end(), destinationString.begin(), ::tolower);

    return destinationString;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Returns an upper-case copy of the given C string. */

std::string toUpperString(const char *sourceString)
{
  try
  {
    std::string s(sourceString);
    return toUpperString(s);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Returns an upper-case copy of the given std::string. */

std::string toUpperString(const std::string& sourceString)
{
  try
  {
    std::string destinationString;

    // Allocate the destination space
    destinationString.resize(sourceString.size());

    // Convert the source string to lower case storing the result in destination string
    std::transform(sourceString.begin(), sourceString.end(), destinationString.begin(), ::toupper);

    return destinationString;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}




/*! \brief Parses an ISO time string into an Fmi::DateTime value. */

Fmi::DateTime toTimeStamp(const T::TimeString& timeStr)
{
  try
  {
    if (timeStr.length() <  15)
    {
      Fmi::Exception exception(BCP, "Invalid time string!");
      exception.addParameter("timeStr",timeStr);
      throw exception;
    }

    const char *s = timeStr.c_str();

    int year = NUM(s[0])*1000 + NUM(s[1])*100 + NUM(s[2])*10 + NUM(s[3]);
    int month = NUM(s[4])*10 + NUM(s[5]);
    int day = NUM(s[6])*10 + NUM(s[7]);
    int hour = NUM(s[9])*10 + NUM(s[10]);
    int minute = NUM(s[11])*10 + NUM(s[12]);
    int second = NUM(s[13])*10 + NUM(s[14]);

    return Fmi::DateTime(Fmi::Date(year, month, day),
                                      Fmi::Hours(hour) +
                                          Fmi::Minutes(minute) +
                                          Fmi::Seconds(second));
  }
  catch (...)
  {
    Fmi::Exception exception(BCP, "Operation failed!", nullptr);
    exception.addParameter("timeStr",timeStr);
    throw exception;
  }
}



/*! \brief Compresses a memory buffer using zlib. */

int compressData(void *_data, uint _dataSize, void *_compressedData, uint &_compressedDataSize)
{
  try
  {
    auto comprLen = (uLongf)_compressedDataSize;
    int res = compress((Bytef *)_compressedData, &comprLen, (Bytef *)_data, (uLong)_dataSize);

    if (res == Z_OK  &&  comprLen > 0)
    {
      _compressedDataSize = comprLen;
      return 0;
    }

    _compressedDataSize = 0;
    return -1;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Decompresses a zlib-compressed memory buffer. */

int decompressData(void *_compressedData,
                   uint _compressedDataSize,
                   void *_decompressedData,
                   uint &_decompressedDataSize)
{
  try
  {
    auto len = (uLongf)_decompressedDataSize;
    int res = uncompress((Bytef *)_decompressedData, &len, (Bytef *)_compressedData, (uLong)_compressedDataSize);
    _decompressedDataSize = len;

    if (res < 0)
    {
      _decompressedDataSize = 0;
      return -1;
    }

    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Parses a delimited latitude/longitude string into a coordinate vector. */

void parseLatLonCoordinates(const std::string& latLonCoordinates, std::vector<T::Coordinate> &coordinates)
{
  try
  {
    std::string stStr(latLonCoordinates);
    char *st = stStr.data();
    char *field[1000];
    uint c = 1;
    field[0] = st;
    char *p = st;
    while (*p != '\0' && c < 1000)
    {
      if (*p == ';' || *p == ',')
      {
        *p = '\0';
        p++;
        field[c] = p;
        c++;
      }
      else
      {
        p++;
      }
    }

    if ((c % 2) == 0)
    {
      for (uint t = 0; t < c; t = t + 2)
      {
        coordinates.emplace_back(toDouble(field[t + 1]), toDouble(field[t]));
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Splits a unit string into a numeric value and a unit name. */

void parseUnits(const char *unitString,double& value,std::string& units)
{
  try
  {
    const char *p = unitString;
    std::string val;
    std::string unit;

    while (*p != '\0')
    {
      // A decimal point belongs to the number when a digit follows it
      if (isdigit(*p) || (*p == '.' && isdigit(*(p+1))))
        val += *p;

      if (isalpha(*p))
        unit += *p;

      p++;
    }

    value = strtod(val.c_str(), nullptr);
    units = unit;
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    throw exception;
  }
}



/*! \brief Parses a NetCDF time-unit string into reference date components and unit size. */

void parseNetCdfTime(const std::string& timeStr,int& year,int& month,int& day,int& hour,int& minute,int& second,time_t& unitSize)
{
  try
  {
    std::vector<std::string> partList;
    splitString(timeStr,' ',partList);

    // The reference time may be followed by a time zone, which is expected to be UTC
    if (partList.size() >= 3)
    {
      if (strncasecmp(partList[0].c_str(),"day",3) == 0)
        unitSize = 3600*24;
      else if (strncasecmp(partList[0].c_str(),"hour",4) == 0)
        unitSize = 3600;
      else if (strncasecmp(partList[0].c_str(),"minute",6) == 0)
        unitSize = 60;
      if (strncasecmp(partList[0].c_str(),"second",6) == 0)
        unitSize = 1;


      std::vector<int> d;

      splitString(partList[2],'-',d);
      if (d.size() == 3)
      {
        year = d[0];
        month = d[1];
        day = d[2];
      }

      if (partList.size() >= 4)
      {
        std::vector<float> t;
        splitString(partList[3],':',t);

        if (t.size() == 3)
        {
          hour = t[0];
          minute = t[1];
          second = (int)t[2];
        }
      }
    }
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    throw exception;
  }
}




/*! \brief Splits a C string by a separator into a vector of strings. */

void splitString(const char *str, char separator, std::vector<std::string> &partList)
{
  try
  {
    std::string buf;
    char *p = const_cast<char *>(str);

    bool ind = false;
    while (*p != '\0' && *p != '\n')
    {
      if (*p == '"') ind = !ind;

      if (*p == separator && !ind)
      {
        partList.emplace_back(buf);
        buf.clear();
      }
      else
      {
        buf += *p;
      }
      p++;
    }
    if (!buf.empty())
    {
      partList.emplace_back(buf);
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Splits an std::string by a separator into a vector of strings. */

void splitString(const std::string& str, char separator, std::vector<std::string> &partList)
{
  try
  {
    splitString(str.c_str(), separator, partList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Splits a C string by a separator into a set of strings. */

void splitString(const char *str, char separator, std::set<std::string> &partList)
{
  try
  {
    std::string buf;
    char *p = const_cast<char *>(str);

    bool ind = false;
    while (*p != '\0' && *p != '\n')
    {
      if (*p == '"') ind = !ind;

      if (*p == separator && !ind)
      {
        partList.insert(buf);
        buf.clear();
      }
      else
      {
        buf += *p;
      }
      p++;
    }
    if (!buf.empty())
    {
      partList.insert(buf);
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Splits an std::string by a separator into a set of strings. */

void splitString(const std::string& str, char separator, std::set<std::string> &partList)
{
  try
  {
    splitString(str.c_str(), separator, partList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Splits a C string by a separator into a vector of unsigned integers. */

void splitString(const char *str, char separator, std::vector<uint> &partList)
{
  try
  {
    std::string buf;
    char *p = const_cast<char *>(str);

    bool ind = false;
    while (*p != '\0' && *p != '\n')
    {
      if (*p == '"') ind = !ind;

      if (*p == separator && !ind)
      {
        partList.emplace_back(toUInt32(buf.c_str()));
        buf.clear();
      }
      else
      {
        buf += *p;
      }
      p++;
    }
    if (!buf.empty())
    {
      partList.emplace_back(toUInt32(buf.c_str()));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Splits an std::string by a separator into a vector of unsigned integers. */

void splitString(const std::string& str, char separator, std::vector<uint> &partList)
{
  try
  {
    splitString(str.c_str(), separator, partList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Splits a C string by a separator into a vector of integers. */

void splitString(const char *str, char separator, std::vector<int> &partList)
{
  try
  {
    std::string buf;
    char *p = const_cast<char *>(str);

    bool ind = false;
    while (*p != '\0' && *p != '\n')
    {
      if (*p == '"') ind = !ind;

      if (*p == separator && !ind)
      {
        partList.emplace_back(toInt32(buf.c_str()));
        buf.clear();
      }
      else
      {
        buf += *p;
      }
      p++;
    }
    if (!buf.empty())
    {
      partList.emplace_back(toInt32(buf.c_str()));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Splits an std::string by a separator into a vector of integers. */

void splitString(const std::string& str, char separator, std::vector<int> &partList)
{
  try
  {
    splitString(str.c_str(), separator, partList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Splits a C string by a separator into a vector of doubles. */

void splitString(const char *str, char separator, std::vector<double> &partList)
{
  try
  {
    std::string buf;
    char *p = const_cast<char *>(str);

    bool ind = false;
    while (*p != '\0' && *p != '\n')
    {
      if (*p == '"') ind = !ind;

      if (*p == separator && !ind)
      {
        partList.emplace_back(toDouble(buf.c_str()));
        buf.clear();
      }
      else
      {
        buf += *p;
      }
      p++;
    }
    if (!buf.empty())
    {
      partList.emplace_back(toDouble(buf.c_str()));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Splits an std::string by a separator into a vector of doubles. */

void splitString(const std::string& str, char separator, std::vector<double> &partList)
{
  try
  {
    splitString(str.c_str(), separator, partList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Splits a C string by a separator into a vector of floats. */

void splitString(const char *str, char separator, std::vector<float> &partList)
{
  try
  {
    std::string buf;
    char *p = const_cast<char *>(str);

    bool ind = false;
    while (*p != '\0' && *p != '\n')
    {
      if (*p == '"') ind = !ind;

      if (*p == separator && !ind)
      {
        partList.emplace_back(toDouble(buf.c_str()));
        buf.clear();
      }
      else
      {
        buf += *p;
      }
      p++;
    }
    if (!buf.empty())
    {
      partList.emplace_back(toDouble(buf.c_str()));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Splits an std::string by a separator into a vector of floats. */

void splitString(const std::string& str, char separator, std::vector<float> &partList)
{
  try
  {
    splitString(str.c_str(), separator, partList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Splits a C string by a separator into a set of floats. */

void splitString(const char *str, char separator, std::set<float> &partList)
{
  try
  {
    std::string buf;
    char *p = const_cast<char *>(str);

    bool ind = false;
    while (*p != '\0' && *p != '\n')
    {
      if (*p == '"') ind = !ind;

      if (*p == separator && !ind)
      {
        partList.insert(toDouble(buf.c_str()));
        buf.clear();
      }
      else
      {
        buf += *p;
      }
      p++;
    }
    if (!buf.empty())
    {
      partList.insert(toDouble(buf.c_str()));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Splits an std::string by a separator into a set of floats. */

void splitString(const std::string& str, char separator, std::set<float> &partList)
{
  try
  {
    splitString(str.c_str(), separator, partList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Splits a C string by a separator into a set of integers. */

void splitString(const char *str, char separator, std::set<int> &partList)
{
  try
  {
    std::string buf;
    char *p = const_cast<char *>(str);

    bool ind = false;
    while (*p != '\0' && *p != '\n')
    {
      if (*p == '"') ind = !ind;

      if (*p == separator && !ind)
      {
        partList.insert(toInt32(buf.c_str()));
        buf.clear();
      }
      else
      {
        buf += *p;
      }
      p++;
    }
    if (!buf.empty())
    {
      partList.insert(toInt32(buf.c_str()));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Splits an std::string by a separator into a set of integers. */

void splitString(const std::string& str, char separator, std::set<int> &partList)
{
  try
  {
    splitString(str.c_str(), separator, partList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Splits a C string by a separator into a set of doubles. */

void splitString(const char *str, char separator, std::set<double> &partList)
{
  try
  {
    std::string buf;
    char *p = const_cast<char *>(str);

    bool ind = false;
    while (*p != '\0' && *p != '\n')
    {
      if (*p == '"') ind = !ind;

      if (*p == separator && !ind)
      {
        partList.insert(toDouble(buf.c_str()));
        buf.clear();
      }
      else
      {
        buf += *p;
      }
      p++;
    }
    if (!buf.empty())
    {
      partList.insert(toDouble(buf.c_str()));
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Splits an std::string by a separator into a set of doubles. */

void splitString(const std::string& str, char separator, std::set<double> &partList)
{
  try
  {
    splitString(str.c_str(), separator, partList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Expands a slash- and dash-delimited number range string into a list of numbers. */

void splitNumbers(const char *str,std::vector<std::string>& numbers)
{
  std::vector<std::string> parts;
  splitString(str,'/',parts);

  for (auto& part : parts)
  {
    std::vector<std::string> nums;
    splitString(part.c_str(),'-',nums);

    if (nums.size() == 2  &&  nums[0] > " ")
    {
      int startp = toInt32(nums[0]);
      int endp = toInt32(nums[1]);
      // Bound the expansion: a request-controlled range such as 0-2147483647 would
      // otherwise allocate one string per integer (and overflow startp++) until the
      // process runs out of memory. Reject absurd ranges. (DoS hardening.)
      if (endp >= startp  &&  (static_cast<long>(endp) - static_cast<long>(startp)) <= 100000)
      {
        while (startp <= endp)
        {
          numbers.emplace_back(Fmi::to_string(startp));
          startp++;
        }
      }
      else
      {
        throw Fmi::Exception(BCP,"Numeric range is empty or too wide (max 100000)")
            .addParameter("Range",part);
      }
    }
    else
    {
      numbers.emplace_back(part);
    }
  }
}


/*! \brief Splits a C string into separate lines by newline characters. */

void lineSplit(const char *str,std::vector<std::string> &lines)
{
  try
  {
    std::string buf;
    char *p = const_cast<char *>(str);

    bool ind = false;
    while (*p != '\0')
    {
      if (*p == '"') ind = !ind;

      if (*p == '\n' && !ind)
      {
        lines.emplace_back(buf);
        buf.clear();
      }
      else
      {
        buf += *p;
      }
      p++;
    }
    if (!buf.empty())
    {
      lines.emplace_back(buf);
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Returns the canonical absolute path for the given filename. */

std::string getAbsoluteFilePath(const std::string& filename)
{
  try
  {
    if (!filename.empty() && fs::exists(filename))
    {
      fs::path path(filename);
      if (!path.is_absolute())
      {
        path = fs::canonical(path);
        return path.string();
      }
      return path.string();
    }
    return filename;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Returns the directory part of the given file path. */

std::string getFileDir(const std::string& filename)
{
  try
  {
    std::string fname = getAbsoluteFilePath(filename);
    std::string::size_type n = fname.rfind('/');
    if (n != std::string::npos) return fname.substr(0, n);

    n = fname.rfind('\\');
    if (n != std::string::npos) return fname.substr(0, n);

    return std::string("");
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Returns true if the string matches any of the supplied glob patterns. */

bool patternMatch(const char *str, const std::vector<std::string> &patterns)
{
  try
  {
    for (const auto& pattern : patterns)
    {
      if (fnmatch(pattern.c_str(), str, 0) == 0) return true;
    }

    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



namespace
{
/*! \brief The type of a directory entry. */

enum class DirEntryType
{
  Directory,
  File,
  Other
};



/*! \brief Checks if the entry is "." or "..". */

bool isDotDirEntry(const struct dirent *ep)
{
  return (strcmp(ep->d_name, "..") == 0  ||  strcmp(ep->d_name, ".") == 0);
}



/*! \brief Classifies the directory entry. Directories are reported only when subdirectories
    are included. */

DirEntryType classifyDirEntry(const struct dirent *ep,const char *fullName,bool includeSubDirs)
{
  if (includeSubDirs && ep->d_type == DT_DIR && !isDotDirEntry(ep))
    return DirEntryType::Directory;

  if (ep->d_type == DT_REG)
    return DirEntryType::File;

  if (ep->d_type != DT_UNKNOWN)
    return DirEntryType::Other;

  struct stat s{};
  if (stat(fullName, &s) != 0)
    return DirEntryType::Other;

  if (includeSubDirs && (s.st_mode & S_IFDIR) != 0 && !isDotDirEntry(ep))
    return DirEntryType::Directory;

  if (s.st_mode & S_IFREG)
    return DirEntryType::File;

  return DirEntryType::Other;
}
}  // namespace





/*! \brief Recursively lists files in a directory that match the given patterns. */

void getFileList(const char *dirName,
                 std::vector<std::string> &filePatterns,
                 bool includeSubDirs,
                 std::set<std::string> &dirList,
                 std::vector<std::pair<std::string, std::string>> &fileList)
{
  try
  {
    char *real = realpath(dirName, nullptr);
    if (real == nullptr)
    {
      return;
    }
    const std::string path(real);
    free(real);

    // Directories are identified by their real path, which also stops symbolic link loops
    if (dirList.find(path) != dirList.end())
      return;  // Dir already processed

    DIR *dp = opendir(dirName);
    if (dp == nullptr)
    {
      return;
    }

    dirList.insert(path);

    bool ind = true;

    while (ind)
    {
      struct dirent *ep = readdir(dp);
      if (ep != nullptr)
      {
        char fullName[2000];
        int len = snprintf(fullName, sizeof(fullName), "%s/%s", path.c_str(), ep->d_name);
        if (len < 0 || len >= C_INT(sizeof(fullName)))
          continue;  // Name does not fit

        DirEntryType type = classifyDirEntry(ep,fullName,includeSubDirs);

        if (type == DirEntryType::Directory)
        {
          getFileList(fullName, filePatterns, includeSubDirs, dirList, fileList);
        }
        else if (type == DirEntryType::File  &&  (filePatterns.empty() || patternMatch(ep->d_name, filePatterns)))
        {
          fileList.emplace_back(path, ep->d_name);
        }
      }
      else
      {
        ind = false;
      }
    }
    closedir(dp);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Parses a time period string such as "5m" or "2h" into seconds. */

int timePeriodToSeconds(const char *timePeriod)
{
  try
  {
    // The unit is the first letter after the number ("5m", "5min", "5 minutes"); minutes by default
    char *p = nullptr;
    int value = static_cast<int>(strtol(timePeriod, &p, 10));
    while (*p == ' ')
      p++;

    switch (tolower(*p))
    {
      case 's':
        return value;
      case 'h':
        return value * 3600;
      case 'd':
        return value * 3600 * 24;
      default:
        return value * 60;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Joins a list of strings with the given separator. */

std::string toString(std::list<std::string> &parts, char separator)
{
  try
  {
    std::ostringstream output;
    for (auto s = parts.begin(); s != parts.end(); ++s)
    {
      if (s != parts.begin()) output << separator;

      output << *s;
    }
    return output.str();
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Joins a set of integers with the given separator. */

std::string toString(const std::set<int> &parts, char separator)
{
  try
  {
    std::ostringstream output;
    for (auto s = parts.begin(); s != parts.end(); ++s)
    {
      if (s != parts.begin()) output << separator;

      output << *s;
    }
    return output.str();
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Joins a set of floats with the given separator. */

std::string toString(const std::set<float> &parts, char separator)
{
  try
  {
    std::ostringstream output;
    for (auto s = parts.begin(); s != parts.end(); ++s)
    {
      if (s != parts.begin()) output << separator;

      output << *s;
    }
    return output.str();
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Serialises area coordinates as a string with two-level separators. */

std::string toString(T::AreaCoordinates &coordinates, char separator1, char separator2)
{
  try
  {
    std::ostringstream output;
    for (auto s = coordinates.begin(); s != coordinates.end(); ++s)
    {
      if (s != coordinates.begin()) output << separator2;

      for (auto a = s->begin(); a != s->end(); ++a)
      {
        if (a != s->begin()) output << separator1;

        output << a->x() << separator1 << a->y();
      }
    }
    return output.str();
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Parses an area coordinate string into nested coordinate lists. */

void parseCoordinates(const std::string& coordinateStr,
                      char separator1,
                      char separator2,
                      T::AreaCoordinates &coordinates)
{
  try
  {
    std::vector<std::string> partList;

    splitString(coordinateStr, separator2, partList);
    for (auto& it : partList)
    {
      T::Coordinate_vec coordinateList;

      std::vector<double> cList;
      splitString(it, separator1, cList);
      size_t sz = cList.size();
      if ((sz % 2) == 0)
      {
        for (size_t t = 0; t < sz; t = t + 2)
          coordinateList.emplace_back(cList[t], cList[t + 1]);
      }
      coordinates.emplace_back(coordinateList);
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Adjusts the level range so the new level fits inside it by scaling by powers of ten. */

void tuneLevels(int &level1, int &level2, int newLevel)
{
  level2 = std::max(level1, level2);

  if (level1 <= newLevel && newLevel <= level2) return;

  int l1 = level1;
  int l2 = level2;

  for (int i = 0; (newLevel > l2) && (i < 10); i++)
  {
    l1 = l1 * 10;
    l2 = l2 * 10;

    if (l1 <= newLevel && newLevel <= l2)
    {
      level1 = l1;
      level2 = l2;
      return;
    }
  }
  for (int i = 0; (newLevel < l1) && (l1 > 0) && (i < 10); i++)
  {
    l1 = l1 / 10;
    l2 = l2 / 10;

    if (l1 <= newLevel && newLevel <= l2)
    {
      level1 = l1;
      level2 = l2;
      return;
    }
  }
}



/*! \brief Encodes a binary buffer as a base64 string. */

std::string base64_encode(unsigned char *data, size_t dataSize)
{
  try
  {
    namespace bai = boost::archive::iterators;

    const std::string base64_padding[] = {"", "==", "="};
    std::stringstream os;

    // convert binary values to base64 characters
    using base64_enc = bai::base64_from_binary
        // retrieve 6 bit integers from a sequence of 8 bit bytes
        <bai::transform_width<const char *, 6, 8>>;

    std::copy(base64_enc(data), base64_enc(data + dataSize), std::ostream_iterator<char>(os));

    os << base64_padding[dataSize % 3];
    return os.str();
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Reads a file and returns its contents as a base64-encoded string. */

std::string fileToBase64(const char *filename)
{
  try
  {
    Int64 size = getFileSize(filename);
    if (size <= 0)
    {
      Fmi::Exception exception(BCP, "Invalid file size!");
      exception.addParameter("Filename", filename);
      exception.addParameter("Size", std::to_string(size));
      throw exception;
    }

    FILE *file = fopen(filename, "r");
    if (file == nullptr)
    {
      Fmi::Exception exception(BCP, "Cannot open the file!");
      exception.addParameter("Filename", filename);
      throw exception;
    }

    auto *data = new unsigned char[size + 1];
    size_t n = fread(data, 1, size, file);
    if (n <= 0)
    {
      (void)fclose(file);
      delete[] data;
      Fmi::Exception exception(BCP, "File read failed!");
      exception.addParameter("Filename", filename);
      throw exception;
    }

    (void)fclose(file);

    std::string st = base64_encode(data, size);
    delete[] data;

    return st;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}





namespace
{

/*! \brief Splits a semicolon-separated CSV line into fields and appends them as a record. */

void splitCsvLine(char *st,std::vector<std::vector<std::string>>& records)
{
  std::vector<std::string> fields;
  bool ind = false;
  char *field[1000];
  uint c = 1;
  field[0] = st;
  char *p = st;
  char lastSeparator = '\0';
  while (*p != '\0'  &&  c < 100)
  {
    if (*p == '"')
      ind = !ind;

    if ((*p == ';'  || *p == '\n') && !ind)
    {
      lastSeparator = *p;
      *p = '\0';
      //printf("[%s]",field[c-1]);
      p++;
      field[c] = p;
      c++;
    }
    else
    {
      p++;
    }
  }

  // The last line of a file may end without a newline: its last field is then not ended
  // yet, also when it is an empty field after a separator
  if (*field[c-1] != '\0'  ||  lastSeparator == ';')
    c++;

  //printf("\n");
  if (c > 1)
  {
    c--;
    for (uint t=0; t<c; t++)
      fields.emplace_back(field[t]);

    records.emplace_back(fields);
  }
}

}  // namespace



/*! \brief Reads a semicolon-separated CSV file into rows of fields. */

void readCsvFile(const char *filename,std::vector<std::vector<std::string>>& records)
{
  try
  {
    FILE *file = fopen(filename,"re");
    if (file == nullptr)
    {
      Fmi::Exception exception(BCP,"Cannot open file!");
      exception.addParameter("Filename",std::string(filename));
      throw exception;
    }

    char st[10000];

    while (fgets(st,10000,file) != nullptr)
    {
      if (st[0] != '#')
        splitCsvLine(st,records);
    }
    (void)fclose(file);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Reads the last N lines from the end of a text file. */

void readEofLines(const char *filename,uint numberOfLines,std::vector<std::string>& lines)
{
  try
  {
    Int64 size = getFileSize(filename);
    if (size <= 0)
      return;

    std::size_t fSize = C_UINT64(size);

    FILE *file = fopen(filename,"re");
    if (file == nullptr)
    {
      Fmi::Exception exception(BCP,"Cannot open file!");
      exception.addParameter("Filename",std::string(filename));
      throw exception;
    }

    std::vector<std::string> tmpLines;

    // Reading from the end of the file, assuming first 100 bytes per line. A bigger
    // part is read if it does not contain enough lines.

    std::size_t s = C_UINT64(numberOfLines) * 100;

    char st[10000];
    while (true)
    {
      std::size_t startPos = 0;
      if (fSize > s)
        startPos = fSize - s;

      if (fseek(file,startPos,SEEK_SET) != 0)
      {
        (void)fclose(file);
        throw Fmi::Exception(BCP, "Failed to seek in the file");
      }

      tmpLines.clear();
      bool first = true;
      while (fgets(st,10000,file) != nullptr)
      {
        // The first line is most likely incomplete if we did not start from the beginning
        if (first  &&  startPos > 0)
        {
          first = false;
          if (strstr(st,"\n") == nullptr)
            first = true;   // The line continues
          continue;
        }

        char *p = strstr(st,"\n");
        if (p)
          *p ='\0';

        tmpLines.emplace_back(st);
      }

      if (startPos == 0  ||  tmpLines.size() >= numberOfLines)
        break;

      s = s * 2;
    }
    (void)fclose(file);

    for (auto it = tmpLines.rbegin(); it != tmpLines.rend(); it++)
    {
      lines.push_back(*it);
      if (lines.size() == numberOfLines)
        return;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Reads an 8-bit unsigned integer from a memory buffer at the given offset. */

std::uint8_t read_uint8(unsigned char *dataPtr,UInt64 dataSize,UInt64 readPos)
{
  try
  {
    if ((readPos + 1) > dataSize)
    {
      Fmi::Exception exception(BCP,"Trying to read outside of the given memory area!");
      exception.addParameter("Read position",uint64_toHex(readPos));
      exception.addParameter("Data size",std::to_string(dataSize));
      exception.addParameter("Bytes requested","1");
      throw exception;
    }

    unsigned char* rPtr = dataPtr + readPos;
    unsigned char val = rPtr[0];

    return val;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Reads a 16-bit big-endian unsigned integer from a memory buffer. */

std::uint16_t read_uint16(unsigned char *dataPtr,UInt64 dataSize,UInt64 readPos)
{
  try
  {
    if ((readPos + 2) > dataSize)
    {
      Fmi::Exception exception(BCP,"Trying to read outside of the given memory area!");
      exception.addParameter("Read position",uint64_toHex(readPos));
      exception.addParameter("Data size",std::to_string(dataSize));
      exception.addParameter("Bytes requested","2");
      throw exception;
    }

    unsigned char* rPtr = dataPtr + readPos;
    unsigned short a = rPtr[0];
    unsigned short b = rPtr[1];
    auto val = static_cast<unsigned short>((a << 8 | b));

    return val;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Reads a 24-bit big-endian unsigned integer from a memory buffer. */

std::uint32_t read_uint24(unsigned char *dataPtr,UInt64 dataSize,UInt64 readPos)
{
  try
  {
    if ((readPos + 3) > dataSize)
    {
      Fmi::Exception exception(BCP,"Trying to read outside of the given memory area!");
      exception.addParameter("Read position",uint64_toHex(readPos));
      exception.addParameter("Data size",std::to_string(dataSize));
      exception.addParameter("Bytes requested","3");
      throw exception;
    }

    unsigned char* rPtr = dataPtr + readPos;
    uint a = rPtr[0];
    uint b = rPtr[1];
    uint c = rPtr[2];
    uint val =  static_cast<unsigned int>((a << 16 | b << 8 | c));

    return val;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Reads a 32-bit big-endian unsigned integer from a memory buffer. */

std::uint32_t read_uint32(unsigned char *dataPtr,UInt64 dataSize,UInt64 readPos)
{
  try
  {
    if ((readPos + 4) > dataSize)
    {
      Fmi::Exception exception(BCP,"Trying to read outside of the given memory area!");
      exception.addParameter("Read position",uint64_toHex(readPos));
      exception.addParameter("Data size",std::to_string(dataSize));
      exception.addParameter("Bytes requested","4");
      throw exception;
    }

    unsigned char* rPtr = dataPtr + readPos;

    uint a = rPtr[0];
    uint b = rPtr[1];
    uint c = rPtr[2];
    uint d = rPtr[3];
    uint val =  static_cast<unsigned int>((a << 24 | b << 16 | c << 8 | d));

    return val;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Reads a 64-bit big-endian unsigned integer from a memory buffer. */

std::uint64_t read_uint64(unsigned char *dataPtr,UInt64 dataSize,UInt64 readPos)
{
  try
  {
    if ((readPos + 8) > dataSize)
    {
      Fmi::Exception exception(BCP,"Trying to read outside of the given memory area!");
      exception.addParameter("Read position",uint64_toHex(readPos));
      exception.addParameter("Data size",std::to_string(dataSize));
      exception.addParameter("Bytes requested","8");
      throw exception;
    }

    unsigned char* rPtr = dataPtr + readPos;

    UInt64 a = rPtr[0];
    UInt64 b = rPtr[1];
    UInt64 c = rPtr[2];
    UInt64 d = rPtr[3];
    UInt64 e = rPtr[4];
    UInt64 f = rPtr[5];
    UInt64 g = rPtr[6];
    UInt64 h = rPtr[7];
    UInt64 val =  (a << 56 | b << 48 | c << 40 | d << 32 | e << 24 | f << 16 | g << 8 | h);

    return val;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Reads an 8-bit signed integer from a memory buffer. */

std::int8_t read_int8(unsigned char *dataPtr,UInt64 dataSize,UInt64 readPos)
{
  try
  {
    if ((readPos + 1) > dataSize)
    {
      Fmi::Exception exception(BCP,"Trying to read outside of the given memory area!");
      exception.addParameter("Read position",uint64_toHex(readPos));
      exception.addParameter("Data size",std::to_string(dataSize));
      exception.addParameter("Bytes requested","1");
      throw exception;
    }

    unsigned char* rPtr = dataPtr + readPos;
    unsigned char a = rPtr[0];
    unsigned char val = static_cast<char>((1 - ((a & 128) >> 6)) * (a & 127));

    return val;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Reads a 16-bit big-endian signed integer from a memory buffer. */

std::int16_t read_int16(unsigned char *dataPtr,UInt64 dataSize,UInt64 readPos)
{
  try
  {
    if ((readPos + 2) > dataSize)
    {
      Fmi::Exception exception(BCP,"Trying to read outside of the given memory area!");
      exception.addParameter("Read position",uint64_toHex(readPos));
      exception.addParameter("Data size",std::to_string(dataSize));
      exception.addParameter("Bytes requested","2");
      throw exception;
    }

    unsigned char* rPtr = dataPtr + readPos;

    unsigned char a = rPtr[0];
    unsigned char b = rPtr[1];
    auto val = static_cast<short>((1 - ((a & 128) >> 6)) * ((a & 127) << 8 | b));

    return val;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Reads a 24-bit big-endian signed integer from a memory buffer. */

std::int32_t read_int24(unsigned char *dataPtr,UInt64 dataSize,UInt64 readPos)
{
  try
  {
    if ((readPos + 3) > dataSize)
    {
      Fmi::Exception exception(BCP,"Trying to read outside of the given memory area!");
      exception.addParameter("Read position",uint64_toHex(readPos));
      exception.addParameter("Data size",std::to_string(dataSize));
      exception.addParameter("Bytes requested","3");
      throw exception;
    }

    unsigned char* rPtr = dataPtr + readPos;
    unsigned char a = rPtr[0];
    unsigned char b = rPtr[1];
    unsigned char c = rPtr[2];
    int val =  ((1 - ((a & 128) >> 6)) * ((a & 127) << 24 | b << 16 | c << 8));

    val = val / 256;

    return val;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Reads a 32-bit big-endian signed integer from a memory buffer. */

std::int32_t read_int32(unsigned char *dataPtr,UInt64 dataSize,UInt64 readPos)
{
  try
  {
    if ((readPos + 4) > dataSize)
    {
      Fmi::Exception exception(BCP,"Trying to read outside of the given memory area!");
      exception.addParameter("Read position",uint64_toHex(readPos));
      exception.addParameter("Data size",std::to_string(dataSize));
      exception.addParameter("Bytes requested","4");
      throw exception;
    }

    unsigned char* rPtr = dataPtr + readPos;
    unsigned char a = rPtr[0];
    unsigned char b = rPtr[1];
    unsigned char c = rPtr[2];
    unsigned char d = rPtr[3];
    int val =  ((1 - ((a & 128) >> 6)) * ((a & 127) << 24 | b << 16 | c << 8 | d));

    return val;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Reads a 32-bit float in reversed byte order from a memory buffer. */

std::float_t read_float(unsigned char *dataPtr,UInt64 dataSize,UInt64 readPos)
{
  try
  {
    if ((readPos + 4) > dataSize)
    {
      Fmi::Exception exception(BCP,"Trying to read outside of the given memory area!");
      exception.addParameter("Read position",uint64_toHex(readPos));
      exception.addParameter("Data size",std::to_string(dataSize));
      exception.addParameter("Bytes requested","4");
      throw exception;
    }

    float val = 0.0;

    auto* f = reinterpret_cast<unsigned char*>(&val);

    unsigned char* rPtr = dataPtr + readPos;

    f[0] = rPtr[3];
    f[1] = rPtr[2];
    f[2] = rPtr[1];
    f[3] = rPtr[0];

    return val;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Reads a 64-bit double in reversed byte order from a memory buffer. */

std::double_t read_double(unsigned char *dataPtr,UInt64 dataSize,UInt64 readPos)
{
  try
  {
    if ((readPos + 8) > dataSize)
    {
      Fmi::Exception exception(BCP,"Trying to read outside of the given memory area!");
      exception.addParameter("Read position",uint64_toHex(readPos));
      exception.addParameter("Data size",std::to_string(dataSize));
      exception.addParameter("Bytes requested","8");
      throw exception;
    }

    double val = 0.0;

    auto* f = reinterpret_cast<unsigned char*>(&val);

    unsigned char* rPtr = dataPtr + readPos;

    f[0] = rPtr[7];
    f[1] = rPtr[6];
    f[2] = rPtr[5];
    f[3] = rPtr[4];
    f[4] = rPtr[3];
    f[5] = rPtr[2];
    f[6] = rPtr[1];
    f[7] = rPtr[0];

    return val;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Reads a 4-byte IBM-format float from a memory buffer and converts it to IEEE. */

std::float_t read_ibmFloat(unsigned char *dataPtr,UInt64 dataSize,UInt64 readPos)
{
  try
  {
    if ((readPos + 4) > dataSize)
    {
      Fmi::Exception exception(BCP,"Trying to read outside of the given memory area!");
      exception.addParameter("Read position",uint64_toHex(readPos));
      exception.addParameter("Data size",std::to_string(dataSize));
      exception.addParameter("Bytes requested","4");
      throw exception;
    }

    unsigned char* rPtr = dataPtr + readPos;

    unsigned char a = rPtr[0];
    unsigned char b = rPtr[1];
    unsigned char c = rPtr[2];
    unsigned char d = rPtr[3];

    int mant = ( b &0xFF) << 16 | (c & 0xFF ) << 8 | ( d & 0xFF);
    if (mant == 0)
      return 0.0;

    int sgn = -(((a & 128) >> 6) - 1);
    int exp = (a & 127) - 64;

    return (float) (sgn * int_power(16.0, exp - 6) * mant);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Returns the mathematical floor-based modulo of x by y. */

namespace
{
double mod(double x,double y)
{
  return (x - y * floor(x / y));
}



/*! \brief Returns true if the given year is a Gregorian leap year. */

bool isGregorianLeapYear(int year)
{
    return ((year % 4) == 0) && (((year % 100) != 0) || ((year % 400) == 0));
}




/*! \brief Converts a Gregorian date to a Julian day number. */

double gregorian_to_jd(int year, int month, int day)
{
  try
  {
    int monthCorrection = 0;
    if (month > 2)
      monthCorrection = (isGregorianLeapYear(year) ? -1 : -2);

    return (1721425.5 - 1) +
           (365.0 * (year - 1.0)) +
           floor((year - 1) / 4) +
           (-floor((year - 1) / 100)) +
           floor((year - 1) / 400) +
           floor((((367 * month) - 362) / 12) +
           monthCorrection +
           day);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}
}  // namespace



// Calculate Gregorian calendar date from Julian day number

/*! \brief Converts a Julian day number into a Gregorian year/month/day. */

void jdnToGregorian(double jd,int& year, int& month, int& day)
{
  try
  {
    // The year must fit into an int
    if (!std::isfinite(jd) || std::fabs(jd) > 1e9)
      throw Fmi::Exception(BCP,"Julian day number is out of range!");

    double wjd = floor(jd - 0.5) + 0.5;
    double depoch = wjd - 1721425.5;
    double quadricent = floor(depoch / 146097);
    double dqc = mod(depoch, 146097);
    double cent = floor(dqc / 36524);
    double dcent = mod(dqc, 36524);
    double quad = floor(dcent / 1461);
    double dquad = mod(dcent, 1461);
    double yindex = floor(dquad / 365);

    year = (quadricent * 400) + (cent * 100) + (quad * 4) + yindex;
    if ((cent != 4) && (yindex != 4))
      year++;

    double yearday = wjd - gregorian_to_jd(year, 1, 1);
    double leapadj = 0;
    if (wjd >= gregorian_to_jd(year, 3, 1))
    {
      if (isGregorianLeapYear(year))
        leapadj = 1;
      else
        leapadj = 2;
    }

    month = floor((((yearday + leapadj) * 12) + 373) / 367);
    day = (wjd - gregorian_to_jd(year, month, 1)) + 1;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Converts a Gregorian date to a Julian day number using an integer formula. */

double gregorianToJdn(int year, int month, int day)
{
  try
  {
    return (1461 * (year + 4800 + (month - 14)/12))/4 +(367 * (month - 2 - 12 * ((month - 14)/12)))/12 - (3 * ((year + 4900 + (month - 14)/12)/100))/4 + day - 32075;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Converts a Julian-calendar date to a Julian day number. */

double julianToJdn(int year, int month, int day)
{
  try
  {
    return (367 * year - (7 * (year + 5001 + (month - 9)/7))/4 + (275 * month)/9 + day + 1729777);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Converts a Julian day number to a Julian-calendar year/month/day. */

void jdnToJulian(double J,int& year, int& month, int& day)
{
  try
  {
    int y = 4716;
    int v = 3;
    int j = 1401;
    int u = 5;
    int m = 2;
    int s = 153;
    int n = 12;
    int w = 2;
    int r = 4;
    //int B = 274277;
    int p = 1461;
    //int C = -38;
    int f =  J + j;
    int e = r * f + v;
    int g = mod(e, p) / r;
    int h = u * g + w;
    day = (mod(h, s)) / u + 1;
    month = mod(h / s + m, n) + 1;
    year = (e / p) - y + (n + m - month) / n;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Returns a time_t offset from a reference date, handling Julian and Gregorian calendars. */

time_t getGregorianTimeT(int refYear, int refMonth, int refDay,int refHour, int refMinute, int refSecond,time_t plusSeconds)
{
  try
  {
    if (refYear > 1582 || (refYear == 1582  &&  refMonth > 10) || (refYear == 1582  &&  refMonth == 10  && refDay >= 15))
    {
      // The reference time is Gregorian

      time_t tt = utcTimeToTimeT(refYear,refMonth,refDay,refHour,refMinute,refSecond);
      return (tt + plusSeconds);
    }


    // The reference time is Julian

    double jdn = julianToJdn(refYear,refMonth,refDay);

    time_t refSec = refHour*3600 + refMinute*60 + refSecond;
    time_t dayLen = 24*3600;
    time_t plusDays = plusSeconds / dayLen;
    time_t plusSec = plusSeconds % dayLen;
    time_t additionalSec = refSec + plusSec;

    if (additionalSec >= dayLen)
    {
      plusDays++;
      additionalSec = additionalSec - dayLen;
    }

    double newJdn = jdn + (double)plusDays;

    int year = 0;
    int month = 0;
    int day = 0;
    jdnToGregorian(newJdn,year,month,day);
    int hour = additionalSec / 3600;
    time_t t = additionalSec % 3600;
    int minute = t / 60;
    int second = t % 60;

    time_t tt = utcTimeToTimeT(year,month,day,hour,minute,second);
    return tt;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the closest index in an ascending float vector for the given value. */

int getClosestIndexPos(FloatVec& values,float value)
{
  try
  {
    int low = 0;
    int len = values.size();
    int high = len-1;
    int mid = 0;

    while (low <= high)
    {
      mid = (low + high) / 2;

      int res = num_compare(values[mid],value);

      if (res == 0)
        return mid;

      if (res < 0)
        low = mid + 1;
      else
        high = mid - 1;
    }

    if (mid >= 0  &&  mid < len)
    {
      if (num_compare(values[mid],value) < 0)
      {
        while (mid < len  &&  num_compare(values[mid],value) < 0)
          mid++;

        return mid-1;
      }
      else
      {
        while (mid > 0  &&  num_compare(values[mid],value) > 0)
          mid--;

        return mid;
      }
    }
    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Returns the closest index in a descending float vector for the given value. */

int getClosestIndexNeg(FloatVec& values,float value)
{
  //FUNCTION_TRACE
  try
  {
    int low = 0;
    int len = values.size();
    int high = len-1;
    int mid = 0;

    while (low <= high)
    {
      mid = (low + high) / 2;

      int res = num_compare(value,values[mid]);

      if (res == 0)
        return mid;

      if (res < 0)
        low = mid + 1;
      else
        high = mid - 1;
    }

    if (mid >= 0  &&  mid < len)
    {
      if (num_compare(value,values[mid]) < 0)
      {
        while (mid < len  &&  num_compare(value,values[mid]) < 0)
          mid++;

        return mid-1;
      }
      else
      {
        while (mid > 0  &&  num_compare(value,values[mid]) > 0)
          mid--;

        return mid;
      }
    }
    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Returns the closest index in a sorted float vector for the given value. */

int getClosestIndex(FloatVec& values,float value)
{
  try
  {
    if (values.empty())
      return 0;

    if (values[0] <= values[values.size()-1])
      return getClosestIndexPos(values,value);

    return getClosestIndexNeg(values,value);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Parses an Int64 from the given field index of a CSV-style line. */

Int64 getCsvInt64Field(const char *csv,uint fieldIndex)
{
  try
  {
    const char *p = csv;
    uint cnt = 0;
    Int64 val = 0;
    bool neg = false;
    while (true)
    {

      if (*p == ';' || *p == '\n' || *p == '\0')
      {
        if (cnt == fieldIndex)
          return neg ? -val : val;

        if (*p == '\0')
          return 0;

        cnt++;
      }
      else
      if (cnt == fieldIndex)
      {
        if (*p == '-')
        {
          neg = true;
        }
        else
        {
          val = val * 10;
          val = val + (*p - '0');
        }
      }

      if (*p == '\0')
        return 0;

      p++;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Compares the given field of a CSV-style line to a value using strcmp. */

int getCsvCompare(const char *csv,uint fieldIndex,const char *value)
{
  try
  {
    const char *p = csv;
    uint cnt = 0;
    uint len = 0;
    char buf[1000];
    char *b = buf;
    while (true)
    {

      if (*p == ';' || *p == '\n' || *p == '\0')
      {
        if (cnt == fieldIndex)
        {
          *b = '\0';
          return strcmp(buf,value);
        }

        if (*p == '\0')
          return -2;

        cnt++;
      }
      else
      {
        if (cnt == fieldIndex  && len < 999)
        {
          *b = *p;
          b++;
          len++;
        }
      }


      if (*p == '\0')
        return -2;

      p++;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Compares the given field of a CSV-style line to a value case-insensitively. */

int getCsvCaseCompare(const char *csv,uint fieldIndex,const char *value)
{
  try
  {
    const char *p = csv;
    uint cnt = 0;
    uint len = 0;
    char buf[1000];
    char *b = buf;
    while (true)
    {

      if (*p == ';' || *p == '\n' || *p == '\0')
      {
        if (cnt == fieldIndex)
        {
          *b = '\0';
          return strcasecmp(buf,value);
        }

        if (*p == '\0')
          return -2;

        cnt++;
      }
      else
      {
        if (cnt == fieldIndex  && len < 999)
        {
          *b = *p;
          b++;
          len++;
        }
      }


      if (*p == '\0')
        return -2;

      p++;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}


/*! \brief Packs year/month/day/hour/min/sec/usec components into a single 64-bit value. */

time_t timeToValue(uint year,uint month,uint day,uint hour,uint min,uint sec,uint usec)
{
  time_t val = year;
  val = (val << 4) + month;
  val = (val << 5) + day;
  val = (val << 5) + hour;
  val = (val << 7) + min;
  val = (val << 7) + sec;
  val = (val << 20) + usec;

  return val;
}


/*! \brief Unpacks a packed time_t value into year/month/day/hour/min/sec/usec components. */

void valueToTime(time_t value,uint& year,uint& month,uint& day,uint& hour,uint& min,uint& sec,uint& usec)
{
  year  = (value & 0x7FFF000000000000) >> 48;
  month = (value & 0x0000F00000000000) >> 44;
  day   = (value & 0x00000F8000000000) >> 39;
  hour  = (value & 0x0000007C00000000) >> 34;
  min   = (value & 0x00000003F8000000) >> 27;
  sec   = (value & 0x0000000007F00000) >> 20;
  usec  =  value & 0x00000000000FFFFF;
}




/*! \brief Computes an HMAC-SHA256 of the input using the given secret key. */

int hmac_sha256(const uint8_t *secretKey,int secretKeyLen,const uint8_t *input,int inputSize,uint8_t *output)
{
  uint outputSize = 32;
  if (!HMAC(EVP_sha256(), secretKey,secretKeyLen, input, inputSize, output, &outputSize))
  {
    return 0;
  }
  return outputSize;
}




/*! \brief Computes an AWS S3 v4 request signature as a hexadecimal string. */

int signature_aws_s3_v4(const char * /*username*/,
                 const char *password,
                 const char *date,
                 const char *dateRegion,
                 const char *dateRegionService,
                 const char *stringToSign,
                 std::string& hexSignature)
{
  const char *signing = "aws4_request";
  int passwordLen = strlen(password);
  std::string secret = std::string("AWS4") + password;
  const auto *secretKey = reinterpret_cast<const unsigned char*>(secret.data());

  uint8_t dateKey[32];
  uint8_t dateRegionKey[32];
  uint8_t dateRegionServiceKey[32];
  uint8_t signingKey[32];
  uint8_t signature[32];

  if (hmac_sha256(secretKey,passwordLen+4,(const unsigned char*)date,strlen(date),dateKey) != 32)
    return -1;

  //for (uint t=0; t<32; t++) printf("%02x",dateKey[t]); printf("\n");

  if (hmac_sha256(dateKey,32,(const unsigned char*)dateRegion,strlen(dateRegion),dateRegionKey) != 32)
    return -2;

  //for (uint t=0; t<32; t++) printf("%02x",dateRegionKey[t]); printf("\n");

  if (hmac_sha256(dateRegionKey,32,(const unsigned char*)dateRegionService,strlen(dateRegionService),dateRegionServiceKey) != 32)
    return -3;

  //for (uint t=0; t<32; t++) printf("%02x",dateRegionServiceKey[t]); printf("\n");

  if (hmac_sha256(dateRegionServiceKey,32,(const unsigned char*)signing,strlen(signing),signingKey) != 32)
    return -4;

  //for (uint t=0; t<32; t++) printf("%02x",signingKey[t]); printf("\n");

  if (hmac_sha256(signingKey,32,(const unsigned char*)stringToSign,strlen(stringToSign),signature) != 32)
    return -5;

  //for (uint t=0; t<32; t++) printf("%02x",signature[t]); printf("\n");

  hexSignature.clear();
  for (unsigned char t : signature)
    hexSignature += fmt::format("{:02x}",t);

  return 0;
}



/*! \brief Computes a SHA-256 hash of the input and writes it as a hexadecimal string. */

void hash_sha256(uchar *input,int inputLen,std::string& hexHash)
{
  unsigned char hash[SHA256_DIGEST_LENGTH];
  SHA256_CTX sha256;
  SHA256_Init(&sha256);
  SHA256_Update(&sha256, input, inputLen);
  SHA256_Final(hash, &sha256);

  hexHash.clear();
  for (unsigned char t : hash)
    hexHash += fmt::format("{:02x}",t);
}



/*! \brief Substitutes $(name) tokens in a string with values from the variable map. */

std::string replaceVariables(const std::string& str,std::map<std::string,std::string>& variables)
{
  try
  {
    std::string val = str;

    std::size_t p1 = 0;
    while (p1 != std::string::npos)
    {
      p1 = val.find("$(");
      if (p1 != std::string::npos)
      {
        std::size_t p2 = val.find(')',p1+1);
        if (p2 != std::string::npos)
        {
          std::string var = val.substr(p1+2,p2-p1-2);
          std::string varValue;

          // Variable can contain a default value $(variableName=defaultValue)

          std::vector<std::string> partList;
          splitString(var,'=',partList);
          if (partList.size() == 2)
          {
            var = partList[0];
            varValue = partList[1];
          }

          // Searching a value for the variable
          auto varRec = variables.find(var);
          if (varRec != variables.end())
          {
            std::string newVal = val.substr(0,p1) + varRec->second + val.substr(p2+1);
            val = newVal;
          }
          else
          {
            std::string newVal = val.substr(0,p1) + varValue + val.substr(p2+1);
            val = newVal;
          }
        }
        else
        {
          Fmi::Exception exception(BCP,"Expecting the character ')' at the end of the variable name!");
          exception.addParameter("Value",str);
          throw exception;
        }
      }
    }

    return val;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




}  // Namespace SmartMet
