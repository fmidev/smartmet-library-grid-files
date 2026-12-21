#include "LatLonImpl.h"
#include <macgyver/Exception.h>
#include <ogr_spatialref.h>
#include <cpl_error.h>
#include <cmath>
#include <memory>
#include <cstdio>
#include <cstdint>
#include <ostream>
#include <vector>
#include "../Properties.h"
#include "../../common/GeneralFunctions.h"
#include "../../common/CoordinateConversions.h"
#include "../../grid/PrintOptions.h"
#include "../../common/Dimensions.h"
#include "../GridDefinition.h"
#include "../definition/GridAreaSettings.h"
#include "../definition/LatLon.h"
#include "../definition/ResolutionFlagsSettings.h"
#include "../definition/ScanningModeSettings.h"
#include <fmt/format.h>
#include <string>
#include <mutex>

namespace
{
// Serializes the lazy initialization of the objects of this file
std::recursive_mutex lazyInitMutex;
}  // namespace

namespace SmartMet
{
namespace GRIB1
{


/*! \brief The constructor of the class. */

LatLonImpl::LatLonImpl()
{
  mGridProjection = T::GridProjectionValue::LatLon;





}





/*! \brief The copy constructor of the class. */

LatLonImpl::LatLonImpl(const LatLonImpl& other)
:LatLon(other)
{
  try
  {
    mDx = other.mDx;
    mDy = other.mDy;
    mStartX = other.mStartX;
    mStartY = other.mStartY;
    mInitialized = other.mInitialized.load();
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The destructor of the class. */

LatLonImpl::~LatLonImpl() = default;





/*! \brief The method returns a duplicate of the current object. */

GridDefinition* LatLonImpl::createGridDefinition() const
{
  try
  {
    return (GridDefinition*)new LatLonImpl(*this);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method reads and initializes all data related to the current object.
    The purpose of this method is to get access to the read operation that takes place
    in the parent class (which is automatically generated). This means in practice that
    we first call the read operation in the parent class. After that we can ensure that
    the result of the read operation was correct (i.e. attribute values are valid, etc).
    We can also modify or update some attribute values if needed.

        \param memoryReader  This object controls the access to the memory mapped file.
*/

void LatLonImpl::read(MemoryReader& memoryReader)
{
  try
  {
    LatLon::read(memoryReader);

    if (mNi == 0xFFFF)
      mNi = 0; // ni missing

    if (mNj == 0xFFFF)
      mNj = 0; // nj missing

    if (mJDirectionIncrement == 0xFFFF)
      mJDirectionIncrement = 0;

    if (mIDirectionIncrement == 0xFFFF)
      mIDirectionIncrement = 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





namespace
{
// GRIB1 increments are whole millidegrees, so for example 0.249653 is coded as 0.250 and the
// coordinates drift by a grid cell over 720 rows. When the first and last grid points agree
// with the coded increment within that rounding, the increment is derived from them instead
// (as ecCodes does). Missing increments (0 or all bits set) are always derived.
double refinedIncrement(std::uint16_t coded, double first, double last, uint n)
{
  const double increment = coded / 1000.0;
  if (n < 2)
    return increment;

  const double derived = std::fabs(last - first) / (n - 1);
  if (coded == 0 || coded == 0xFFFF)
    return derived;

  if (std::fabs(derived - increment) <= 0.0005 + 1e-9)
    return derived;

  return increment;
}

// Longitude span of the grid in the scanning direction
double longitudeOfLastPoint(double first, double last, bool negativeScan)
{
  if (!negativeScan && last < first)
    return last + 360;
  if (negativeScan && last > first)
    return last - 360;
  return last;
}
}  // namespace



/*! \brief Initializes derived projection parameters (grid origin and direction increments). */

void LatLonImpl::init() const
{
  try
  {
    // The objects are shared by the request threads: only one of them initializes
    std::lock_guard<std::recursive_mutex> lock(lazyInitMutex);

    if (mInitialized)
      return;

    mStartY = C_DOUBLE(mGridArea.getLatitudeOfFirstGridPoint()) / 1000;
    mStartX = getLongitude(C_DOUBLE(mGridArea.getLongitudeOfFirstGridPoint()) / 1000);

    unsigned char scanMode = mScanningMode.getScanningMode();

    double mEndY = C_DOUBLE(mGridArea.getLatitudeOfLastGridPoint()) / 1000;
    double mEndX = longitudeOfLastPoint(mStartX,getLongitude(C_DOUBLE(mGridArea.getLongitudeOfLastGridPoint()) / 1000),(scanMode & 0x80) != 0);

    double dx = refinedIncrement(mIDirectionIncrement,mStartX,mEndX,mNi);
    double dy = refinedIncrement(mJDirectionIncrement,mStartY,mEndY,mNj);

    mDx = dx;
    mDy = dy;

    if ((scanMode & 0x80) != 0)
      mDx = -dx;

    if ((scanMode & 0x40) == 0)
      mDy = -dy;

    mInitialized = true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




// Match the repeated additions of getGridOriginalCoordinatesNoCache exactly.
bool LatLonImpl::getLatLonAxes(std::vector<double>& lon, std::vector<double>& lat) const
{
  if (!mNi || !mNj)
    return false;
  lon.resize(mNi);
  lat.resize(mNj);
  double x = mStartX;
  for (auto& value : lon)
  {
    value = getLongitude(x);
    x += mDx;
  }
  double y = mStartY;
  for (auto& value : lat)
  {
    value = y;
    y += mDy;
  }
  return true;
}

/*! \brief The method returns all grid coordinates as a coordinate vector.
    Notice that if the grid layout is "irregular" (i.e. its row lengths vary) then
    grid width is the same as the length of the longest grid row. I.e. the coordinates
    are returned as the grid would be a regular grid.

         \return   The grid coordinates.
*/

T::Coordinate_svec LatLonImpl::getGridOriginalCoordinatesNoCache() const
{
  try
  {
    T::Coordinate_svec coordinateList(new T::Coordinate_vec());

    if (mNi == 0 ||  mNj == 0)
      return coordinateList;

    coordinateList->reserve(mNi*mNj);

    double y = mStartY;
    for (uint j=0; j < mNj; j++)
    {
      double x = mStartX;
      for (uint i=0; i < mNi; i++)
      {
        coordinateList->emplace_back(getLongitude(x),y);
        x += mDx;
      }
      y += mDy;
    }

    return coordinateList;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}






/*! \brief The method returns all grid coordinates as a latlon coordinate vector. If the grid
    original coordinates were not latlon coordinates then the original coordinates are converted
    to the latlon coordinates.

        \return   The grid latlon coordinates.
*/

T::Coordinate_svec LatLonImpl::getGridLatLonCoordinates() const
{
  try
  {
    return getGridOriginalCoordinates();
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the grid geometry string. This string can be used for comparing
    geometries in different grid files. For example, is is possible that a GRIB 1 message has
    the same geometry string as a GRIB 2 message, which means that they have same geometries.
    This comparison is more reliable than the hash comparison.

        \return   The grid geometry string.
*/

std::string LatLonImpl::getGridGeometryString() const
{
  try
  {
    std::string buf;

    double y = C_DOUBLE(mGridArea.getLatitudeOfFirstGridPoint()) / 1000;
    double x = getLongitude(C_DOUBLE(mGridArea.getLongitudeOfFirstGridPoint()) / 1000);
    double dx = C_DOUBLE(mIDirectionIncrement) / 1000;
    double dy = C_DOUBLE(mJDirectionIncrement) / 1000;

    unsigned char scanningMode = mScanningMode.getScanningMode();

    std::string sm;
    if ((scanningMode & 0x80) != 0)
    {
      dx = -dx;
      sm += "-x";
    }
    else
    {
      sm += "+x";
    }

    if ((scanningMode & 0x40) == 0)
    {
      dy = -dy;
      sm += "-y";
    }
    else
    {
      sm += "+y";
    }


    buf = fmt::format("{:d};id;name;{:d};{:d};{:.6f};{:.6f};{:.6f};{:.6f};{};description",
      static_cast<int>(T::GridProjectionValue::LatLon),mNi,mNj,x,y,fabs(dx),fabs(dy),sm);

    return std::string(buf);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the grid dimensions (i.e. the width and the height).
    Notice that the grid might be irregular. For example, the number of rows might
    be specified while the number of columns is missing. This usually means that each
    row might have different number of columns.

        \return   The grid dimensions.
*/

T::Dimensions LatLonImpl::getGridDimensions() const
{
  try
  {
    return T::Dimensions(mNi,mNj);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the number of columns in the original grid. */

std::size_t LatLonImpl::getGridColumnCount() const
{
  try
  {
    return mNi;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Returns the number of rows in the original grid. */

std::size_t LatLonImpl::getGridRowCount() const
{
  try
  {
    return mNj;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Returns the metric grid cell width and height. */

bool LatLonImpl::getGridMetricCellSize(double& width,double& height) const
{
  try
  {
    width = C_DOUBLE(mIDirectionIncrement) / 1000;
    height = C_DOUBLE(mJDirectionIncrement) / 1000;
    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the grid original (projection) coordinates by the given latlon position.

        \param lat  The latitude value.
        \param lon  The longitude value.
        \param x    The x-coordinate in the original projection is returned in this parameter.
        \param y    The y-coordinate in the original projection is returned in this parameter.
        \return     The method return true if the original coordinates were successfully returned.
*/


bool LatLonImpl::getGridOriginalCoordinatesByLatLonCoordinates(double lat,double lon,double& x,double& y) const
{
  try
  {
    x = lon;
    y = lat;

    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the grid latlon coordinates according the grid original (projection) coordinates.

        \param x       The x-coordinate in the original projection.
        \param y       The y-coordinate in the original projection.
        \param lat     The latitude value is returned in this parameter.
        \param lon     The longitude value is returned in this parameter.
        \return        The method return true if the latlon values were successfully returned.
*/

bool LatLonImpl::getGridLatLonCoordinatesByOriginalCoordinates(double x,double y,double& lat,double& lon) const
{
  try
  {
    lat = y;
    lon = x;

    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the grid latlon coordinates in the given grid point (= integer coordinates).

        \param grid_i  The grid i-coordinate.
        \param grid_j  The grid j-coordinate.
        \param lat     The latitude value is returned in this parameter.
        \param lon     The longitude value is returned in this parameter.
        \return   The method return true if the latlon values were successfully returned.
*/

bool LatLonImpl::getGridLatLonCoordinatesByGridPoint(uint grid_i,uint grid_j,double& lat,double& lon) const
{
  try
  {
    if (grid_i > mNi)
      return false;

    if (grid_j > mNj)
      return false;

    lat = mStartY + grid_j * mDy;
    lon = getLongitude(mStartX + grid_i * mDx);

    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}






/*! \brief This method return the latlon coordinates of the give grid point.

        \param grid_i  The grid i-position.
        \param grid_j  The grid j-position.
        \param lat     The returned latitude value.
        \param lon     The returned longitude value.
*/

bool LatLonImpl::getGridLatLonCoordinatesByGridPosition(double grid_i,double grid_j,double& lat,double& lon) const
{
  try
  {
    if (grid_i > C_DOUBLE(mNi))
      return false;

    if (grid_j > C_DOUBLE(mNj))
      return false;

    lat = mStartY + grid_j * mDy;
    lon = getLongitude(mStartX + grid_i * mDx);

    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}






/*! \brief The method returns the grid original (projection) coordinates in the given grid point (= integer coordinates).

        \param grid_i  The grid i-coordinate.
        \param grid_j  The grid j-coordinate.
        \param x       The x-coordinate in the original projection is returned in this parameter.
        \param y       The y-coordinate in the original projection is returned in this parameter.
        \return        The method return true if the original coordinates were successfully returned.
*/

bool LatLonImpl::getGridOriginalCoordinatesByGridPoint(uint grid_i,uint grid_j,double& x,double& y) const
{
  try
  {
    return getGridLatLonCoordinatesByGridPoint(grid_i,grid_j,y,x);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the grid original (projection) coordinates in the given grid position (= double coordinates).

        \param grid_i  The grid i-coordinate.
        \param grid_j  The grid j-coordinate.
        \param x       The x-coordinate in the original projection is returned in this parameter.
        \param y       The y-coordinate in the original projection is returned in this parameter.
        \return        The method return true if the original coordinates were successfully returned.
*/

bool LatLonImpl::getGridOriginalCoordinatesByGridPosition(double grid_i,double grid_j,double& x,double& y) const
{
  try
  {
    return getGridLatLonCoordinatesByGridPosition(grid_i,grid_j,y,x);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief This method calculates the estimated grid position by using the latlon coordinates.
    The estimated grid position is returned in the 'grid_i' and 'grid_j' parameters.

        \param lat     The latitude.
        \param lon     The longitude.
        \param grid_i  The returned grid i-position.
        \param grid_j  The returned grid j-position.
        \return        Returns 'false' if the given coordinates are outside of the grid.
*/

bool LatLonImpl::getGridPointByLatLonCoordinates(double lat,double lon,double& grid_i,double& grid_j) const
{
  try
  {
    return getGridPointByOriginalCoordinates(lon,lat,grid_i,grid_j);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief This method calculates the estimated grid position by using the original coordinates.
    The estimated grid position is returned in the 'grid_i' and 'grid_j' parameters.

      \param x       The original x-coordinate.
      \param y       The original y-coordinate.
      \param grid_i  The returned grid i-position.
      \param grid_j  The returned grid j-position.
      \return        Returns 'false' if the given coordinates are outside of the grid.
*/

bool LatLonImpl::getGridPointByOriginalCoordinates(double x,double y,double& grid_i,double& grid_j) const
{
  try
  {
    double aLat = y;
    double aLon = x;

    // The grid continues from its first point to the east, or to the west when the
    // points are scanned in the -i direction.
    if (mDx < 0)
    {
      if (aLon > mStartX)
        aLon -= 360;
    }
    else if (aLon < mStartX)
      aLon += 360;

    double latDiff = aLat - mStartY;
    double lonDiff = aLon - mStartX;

    double i = lonDiff / mDx;
    double j = latDiff / mDy;

    grid_i = i;
    grid_j = j;

    // A zero grid step gives infinite or NaN positions
    if (!std::isfinite(i) || !std::isfinite(j))
      return false;

    if (i < 0 && std::fabs(i) < 0.00001)
      i = 0;

    if (i >= C_DOUBLE(mNi) && (i-mNi) < 0.00001)
      i = C_DOUBLE(mNi)-0.000001;

    if (j < 0 && std::fabs(j) < 0.00001)
      j = 0;

    if (j >= C_DOUBLE(mNj) && (j-mNj) < 0.00001)
      j = C_DOUBLE(mNj)-0.000001;

    if (i < 0 || j < 0 || i >= C_DOUBLE(mNi) ||  j >= C_DOUBLE(mNj))
      return false;

    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}






/*! \brief The method returns 'true' if the grid horizontal values are in the reverse order.

        \return   The method returns 'true' if the grid horizontal values are in the reverse
                  order. Otherwise it returns 'false'
*/

bool LatLonImpl::reverseXDirection() const
{
  try
  {
    unsigned char scanMode = mScanningMode.getScanningMode();

    return (scanMode & 0x80) != 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns 'true' if the grid vertical values are in the reverse order.

        \return   The method returns 'true' if the grid vertical values are in the reverse
                  order. Otherwise it returns 'false'
*/

bool LatLonImpl::reverseYDirection() const
{
  try
  {
    unsigned char scanMode = mScanningMode.getScanningMode();

    return (scanMode & 0x40) == 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Appends the projection-specific property settings to the given vector. */

void LatLonImpl::getProperties(T::PropertySettingVec& properties)
{
  try
  {
    GridDefinition::getProperties(properties);

    properties.emplace_back((uint)Property::GridSection::LatLon::Ni,getNi());
    properties.emplace_back((uint)Property::GridSection::LatLon::Nj,getNj());
    properties.emplace_back((uint)Property::GridSection::LatLon::IDirectionIncrement,getIDirectionIncrement());
    properties.emplace_back((uint)Property::GridSection::LatLon::JDirectionIncrement,getJDirectionIncrement());
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}



/*! \brief The method is used for fetching a (Int64 ) value for the property according to the property id.

        \param propertyId  The (numeric) identifier of the requested property.
        \param value       The value of the requested property is returned in this parameter.
        \return            The method returns true if the value of the requested property was found.
*/

bool LatLonImpl::getProperty(uint propertyId,Int64& value)
{
  try
  {
    switch (propertyId)
    {
      case Property::GridSection::LatLon::Ni:
        value = getNi();
        return true;

      case Property::GridSection::LatLon::Nj:
        value = getNj();
        return true;

      case Property::GridSection::LatLon::IDirectionIncrement:
        value = getIDirectionIncrement();
        return true;

      case Property::GridSection::LatLon::JDirectionIncrement:
        value = getJDirectionIncrement();
        return true;
      default:
        break;
    }

    return GridDefinition::getProperty(propertyId,value);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method is used for setting a (Int64) value for the property according to the property id.

        \param propertyId  The (numeric) identifier of the requested property.
        \param value       The value of the property to be set.
        \return            The method returns true if the value of the requested property was set.
*/

bool LatLonImpl::setProperty(uint propertyId,Int64 value)
{
  try
  {
    switch (propertyId)
    {
      case Property::GridSection::LatLon::Ni:
        setNi(value);
        return true;

      case Property::GridSection::LatLon::Nj:
        setNj(value);
        return true;

      case Property::GridSection::LatLon::IDirectionIncrement:
        setIDirectionIncrement(value);
        return true;

      case Property::GridSection::LatLon::JDirectionIncrement:
        setJDirectionIncrement(value);
        return true;
      default:
        break;
    }

    return GridDefinition::setProperty(propertyId,value);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method initializes the spatial reference (mSpatialReference) of the grid. */

void LatLonImpl::initSpatialReference()
{
  try
  {
    mSpatialReference = getSpatialReference();
    if (!mSpatialReference)
    {
      mSpatialReference = std::make_shared<T::SpatialRef>();
      addSpatialReference(mSpatialReference);

      // ### Set geographic coordinate system.

      const char *pszGeogName = "UNKNOWN";
      const char *pszDatumName = "UNKNOWN";
      const char *pszSpheroidName = "UNKNOWN";
      double dfSemiMajor =  6367470;
      double dfInvFlattening = 0.0;

      ResolutionFlagsSettings *rflags = mGridArea.getResolutionFlags();
      if (rflags != nullptr)
      {
        dfSemiMajor = getMajorAxis(rflags->getResolutionAndComponentFlags());
        double dfFlattening = getFlattening(rflags->getResolutionAndComponentFlags());
        if (dfFlattening != 0)
          dfInvFlattening = 1/dfFlattening;
      }

      mSpatialReference->SetGeogCS(pszGeogName,pszDatumName,pszSpheroidName,dfSemiMajor,dfInvFlattening);
      mSpatialReference->SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);

      // ### Validate the spatial reference.

      auto errorCode = mSpatialReference->Validate();
      if (errorCode != OGRERR_NONE)
      {
        Fmi::Exception exception(BCP,"The spatial reference is not valid!");
        exception.addParameter("ErrorCode",std::to_string(errorCode));
        exception.addParameter("GDAL error",CPLGetLastErrorMsg());
        throw exception;
      }
    }


    // ### Test if the grid is global

    uint ni = mNi;
    if (ni == 0)
      ni = getGridColumnCount();

    double iDirectionIncrement = C_DOUBLE(mIDirectionIncrement) / 1000;
    if (iDirectionIncrement == 0)
    {
      double longitudeOfFirstGridPoint = C_DOUBLE(mGridArea.getLongitudeOfFirstGridPoint()) / 1000;
      double longitudeOfLastGridPoint = C_DOUBLE(mGridArea.getLongitudeOfLastGridPoint()) / 1000;
      iDirectionIncrement = (longitudeOfLastGridPoint-longitudeOfFirstGridPoint)/ni;
    }


    double len = (ni+1)* iDirectionIncrement;

    if (len >= 360)
      mGlobal = true;

    init();
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method prints the content of the current object into the given stream.

        \param stream      The output stream.
        \param level        The print level (used when printing multi-level structures).
        \param optionFlags  The printing options expressed in flag-bits.
*/

void LatLonImpl::print(std::ostream& stream,uint level,uint optionFlags) const
{
  try
  {
    LatLon::print(stream,level,optionFlags);

    stream << space(level+1) << "LatLonImpl\n";

    if (optionFlags & GRID::PrintFlag::coordinates)
    {
      stream << space(level+1) << "- Coordinates (of the grid corners):\n";

      T::Coordinate_svec coordinateList = getGridOriginalCoordinates();

      // ### Printing coordinates close to the grid corners.

      int nx = C_INT(mNi);
      int ny = C_INT(mNj);

      std::string str;
      uint c = 0;
      for (int y=0; y < ny; y++)
      {
        for (int x=0; x < nx; x++)
        {
          if ((y < 3  ||  y >= ny-3)  &&  (x < 3  ||  x >= nx-3))
          {
            T::Coordinate coord = coordinateList->at(c);
            str = fmt::format("* [{:03d},{:03d}] {:f},{:f}",x,y,coord.x(),coord.y());
            stream << space(level+2) << str << "\n";
          }
          c++;
        }
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}



}  // namespace GRIB1
}  // namespace SmartMet
