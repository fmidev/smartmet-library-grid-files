#include "LambertAzimuthalEqualAreaImpl.h"
#include <macgyver/Exception.h>
#include <ogr_spatialref.h>
#include <cpl_error.h>
#include <iostream>
#include <memory>
#include <cmath>
#include <cstdio>
#include <vector>
#include "../../common/GeneralFunctions.h"
#include "../../common/CoordinateConversions.h"
#include "../../grid/PrintOptions.h"
#include "../../common/Dimensions.h"
#include "../GridDefinition.h"
#include "../definition/LambertAzimuthalEqualArea.h"
#include "../definition/ScanningModeSettings.h"
#include "../../grid/Typedefs.h"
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
namespace GRIB2
{


/*! \brief The constructor of the class. */

LambertAzimuthalEqualAreaImpl::LambertAzimuthalEqualAreaImpl()
{
  try
  {
    mGridProjection = T::GridProjectionValue::LambertAzimuthalEqualArea;
    mInitialized = false;
    mDxx = 0;
    mDyy = 0;
    mStartX = 0;
    mStartY = 0;
    mInitialized = false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The copy constructor of the class. */

LambertAzimuthalEqualAreaImpl::LambertAzimuthalEqualAreaImpl(const LambertAzimuthalEqualAreaImpl& other)
:LambertAzimuthalEqualArea(other)
{
  mDxx = other.mDxx;
  mDyy = other.mDyy;
  mStartX = other.mStartX;
  mStartY = other.mStartY;
  mInitialized = other.mInitialized.load();
}





/*! \brief The destructor of the class. */

LambertAzimuthalEqualAreaImpl::~LambertAzimuthalEqualAreaImpl()
{
  try
  {
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Destructor failed",nullptr);
    exception.printError();
  }
}





/*! \brief The method returns a duplicate of the current object. */

GridDefinition* LambertAzimuthalEqualAreaImpl::createGridDefinition() const
{
  try
  {
    return (GridDefinition*)new LambertAzimuthalEqualAreaImpl(*this);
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

void LambertAzimuthalEqualAreaImpl::read(MemoryReader& memoryReader)
{
  try
  {
    LambertAzimuthalEqualArea::read(memoryReader);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Initializes derived projection parameters (start coordinates and direction increments). */

void LambertAzimuthalEqualAreaImpl::init() const
{
  try
  {
    // The objects are shared by the request threads: only one of them initializes
    std::lock_guard<std::recursive_mutex> lock(lazyInitMutex);
    if (mInitialized)
      return;

    if (!mNumberOfPointsAlongXAxis || !mNumberOfPointsAlongYAxis)
      return;

    if (mInitialized)
      return;

    double latitudeOfFirstGridPoint = C_DOUBLE(*mLatitudeOfFirstGridPoint) / 1000000;
    double longitudeOfFirstGridPoint = getLongitude(C_DOUBLE(*mLongitudeOfFirstGridPoint) / 1000000);

    double dxx = C_DOUBLE(*mXDirectionGridLengthInMillimetres) / 1000;
    double dyy = C_DOUBLE(*mYDirectionGridLengthInMillimetres) / 1000;

    mDxx = dxx;
    mDyy = dyy;

    unsigned char scanningMode = mScanningMode.getScanningMode();
    if ((scanningMode & 0x80) != 0)
      mDxx = -dxx;

    if ((scanningMode & 0x40) == 0)
      mDyy = -dyy;

    double startX = longitudeOfFirstGridPoint;
    double startY = latitudeOfFirstGridPoint;

    convert(latlonSpatialReference,mSpatialReference,1,&startX,&startY);

    mStartX = startX;
    mStartY = startY;

    mInitialized = true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}



/*! \brief The method returns all grid coordinates as a coordinate vector.
    Notice that if the grid layout is "irregular" (i.e. its row lengths vary) then
    grid width is the same as the length of the longest grid row. I.e. the coordinates
    are returned as the grid would be a regular grid.

         \return   The grid coordinates.
*/

T::Coordinate_svec LambertAzimuthalEqualAreaImpl::getGridOriginalCoordinatesNoCache() const
{
  try
  {
    T::Coordinate_svec coordinateList(new T::Coordinate_vec());

    if (!mNumberOfPointsAlongXAxis || !mNumberOfPointsAlongYAxis)
      return coordinateList;

    uint nx = (*mNumberOfPointsAlongXAxis);
    uint ny = (*mNumberOfPointsAlongYAxis);

    coordinateList->reserve(nx*ny);

    double y = mStartY;
    for (uint j=0; j < ny; j++)
    {
      double x = mStartX;

      for (uint i=0; i < nx; i++)
      {
        coordinateList->emplace_back(x,y);
        x += mDxx;
      }
      y += mDyy;
    }

    return coordinateList;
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

std::string LambertAzimuthalEqualAreaImpl::getGridGeometryString() const
{
  try
  {
    std::string buf;

    double y = C_DOUBLE(*mLatitudeOfFirstGridPoint) / 1000000;
    double x = getLongitude(C_DOUBLE(*mLongitudeOfFirstGridPoint) / 1000000);
    uint nx = (*mNumberOfPointsAlongXAxis);
    uint ny = (*mNumberOfPointsAlongYAxis);
    double dx = C_DOUBLE(*mXDirectionGridLengthInMillimetres) / 1000;
    double dy = C_DOUBLE(*mYDirectionGridLengthInMillimetres) / 1000;
    double sp = C_DOUBLE(*mStandardParallelInMicrodegrees) / 1000000;
    double cl = getLongitude(C_DOUBLE(*mCentralLongitudeInMicrodegrees) / 1000000);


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


    buf = fmt::format("{:d};id;name;{:d};{:d};{:.6f};{:.6f};{:.6f};{:.6f};{};{:.6f};{:.6f};description",
      static_cast<int>(T::GridProjectionValue::LambertAzimuthalEqualArea),nx,ny,x,y,fabs(dx),fabs(dy),sm,sp,cl);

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

T::Dimensions LambertAzimuthalEqualAreaImpl::getGridDimensions() const
{
  try
  {
    if (!mNumberOfPointsAlongXAxis || !mNumberOfPointsAlongYAxis)
      return {};

    return T::Dimensions(*mNumberOfPointsAlongXAxis,*mNumberOfPointsAlongYAxis);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the number of columns in the original grid. */

std::size_t LambertAzimuthalEqualAreaImpl::getGridColumnCount() const
{
  try
  {
    return *mNumberOfPointsAlongXAxis;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Returns the number of rows in the original grid. */

std::size_t LambertAzimuthalEqualAreaImpl::getGridRowCount() const
{
  try
  {
    return *mNumberOfPointsAlongYAxis;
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

bool LambertAzimuthalEqualAreaImpl::getGridPointByLatLonCoordinates(double lat,double lon,double& grid_i,double& grid_j) const
{
  try
  {
    // TODO: We should probably do our own implementation instead of using the parent implementation,
    // which might be slow or does not even work if the spatial reference is not correctly initialized.

    return GridDefinition::getGridPointByLatLonCoordinates(lat,lon,grid_i,grid_j);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the metric grid cell width and height. */

bool LambertAzimuthalEqualAreaImpl::getGridMetricCellSize(double& width,double& height) const
{
  try
  {
    // Kilometres like the other projections
    width = C_DOUBLE(*mXDirectionGridLengthInMillimetres) / 1000000;
    height = C_DOUBLE(*mYDirectionGridLengthInMillimetres) / 1000000;
    return true;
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

bool LambertAzimuthalEqualAreaImpl::getGridOriginalCoordinatesByGridPosition(double grid_i,double grid_j,double& x,double& y) const
{
  try
  {
    if (!mNumberOfPointsAlongXAxis || !mNumberOfPointsAlongYAxis)
      return false;

    if (grid_i < 0  ||  grid_j < 0  ||  grid_i >= (*mNumberOfPointsAlongXAxis)  ||  grid_j >= (*mNumberOfPointsAlongYAxis))
      return false;

    y = mStartY + grid_j * mDyy;
    x = mStartX + grid_i * mDxx;

    return true;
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

bool LambertAzimuthalEqualAreaImpl::getGridPointByOriginalCoordinates(double x,double y,double& grid_i,double& grid_j) const
{
  try
  {
    if (!mNumberOfPointsAlongXAxis || !mNumberOfPointsAlongYAxis)
      return false;

    double xDiff = (round(x*100) - round(mStartX*100)) / 100;
    double yDiff = (round(y*100) - round(mStartY*100)) / 100;

    double i = xDiff / mDxx;
    double j = yDiff / mDyy;

    // Projection round-off puts points on the first row or column slightly outside the grid
    if (i < 0 && i > -1e-4)
      i = 0;
    if (j < 0 && j > -1e-4)
      j = 0;

    grid_i = i;
    grid_j = j;

    return !(i < 0 ||  j < 0  ||  i >= C_DOUBLE(*mNumberOfPointsAlongXAxis) ||  j > C_DOUBLE(*mNumberOfPointsAlongYAxis));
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

bool LambertAzimuthalEqualAreaImpl::reverseXDirection() const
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

bool LambertAzimuthalEqualAreaImpl::reverseYDirection() const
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




/*! \brief The method initializes the spatial reference (mSpatialReference) of the grid. */

void LambertAzimuthalEqualAreaImpl::initSpatialReference()
{
  try
  {
    mSpatialReference = getSpatialReference();
    if (!mSpatialReference)
    {
      mSpatialReference = std::make_shared<T::SpatialRef>();
      addSpatialReference(mSpatialReference);

      // ### Check that we have all necessary values needed by this method.

      auto dfCenterLat = mStandardParallelInMicrodegrees;
      if (!dfCenterLat)
        throw Fmi::Exception(BCP,"The 'standardParallelInMicrodegrees' value is missing!");

      auto dfCenterLong = mCentralLongitudeInMicrodegrees;
      if (!dfCenterLong)
        throw Fmi::Exception(BCP,"The 'centralLongitudeInMicrodegrees' value is missing!");


      // ### Set geographic coordinate system.

      const char *pszGeogName = "UNKNOWN";
      const char *pszDatumName = "UNKNOWN";
      const char *pszSpheroidName = "UNKNOWN";
      double dfSemiMajor = getMajorAxis(mEarthShape);
      double dfFlattening = getFlattening(mEarthShape);
      double dfInvFlattening = 0;
      if (dfFlattening != 0)
        dfInvFlattening = 1/dfFlattening;

      mSpatialReference->SetGeogCS(pszGeogName,pszDatumName,pszSpheroidName,dfSemiMajor,dfInvFlattening);


      // ### Set the projection and the linear units for the projection.

      double centerLat = C_DOUBLE(*dfCenterLat) / 1000000;
      double centerLong = C_DOUBLE(*dfCenterLong) / 1000000;
      double dfFalseEasting = 0.0;
      double dfFalseNorthing = 0.0;

      mSpatialReference->SetLAEA(centerLat,centerLong,dfFalseEasting,dfFalseNorthing);
      mSpatialReference->SetTargetLinearUnits("PROJCS", SRS_UL_METER, 1.0);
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

void LambertAzimuthalEqualAreaImpl::print(std::ostream& stream,uint level,uint optionFlags) const
{
  try
  {
    LambertAzimuthalEqualArea::print(stream,level,optionFlags);

    stream << space(level+1) << "LambertAzimuthalEqualAreaImpl\n";

    if (optionFlags & GRID::PrintFlag::coordinates)
    {
      stream << space(level+1) << "- Coordinates (of the grid corners):\n";

      T::Coordinate_svec coordinateList = getGridOriginalCoordinates();

      // ### Printing coordinates close to the grid corners.

      if (!mNumberOfPointsAlongXAxis || !mNumberOfPointsAlongYAxis)
        return;

      int nx = C_INT(*mNumberOfPointsAlongXAxis);
      int ny = C_INT(*mNumberOfPointsAlongYAxis);

      if (coordinateList && coordinateList->size() == (std::size_t)nx*ny)
      {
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
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}



}
}
