#pragma once

#include <map>
#include <cstddef>
#include <iosfwd>
#include <memory>
#include <string>
#include <vector>
#include "../common/Coordinate.h"
#include "../common/Dimensions.h"
#include "../grid/Typedefs.h"
#include "../common/Typedefs.h"

namespace Fmi
{
namespace Cache
{
struct CacheStats;
}
}
namespace SmartMet
{
namespace GRIB2
{
class EarthShapeSettings;
class LatLonSettings;
class ResolutionSettings;
class RotationSettings;
}
}
namespace SmartMet
{
namespace T
{
class AttributeList;
struct Point;
}
}


namespace SmartMet
{
class DataWriter;
class MemoryReader;

namespace GRIB2
{

// ====================================================================================
/*! \brief Abstract base class for GRIB 2 grid definitions.
 *
 *  Derived classes (LatLonImpl, RotatedLatLonImpl, PolarStereographicImpl, etc.) in
 *  the implementation/ directory encode the projection-specific parameters from the
 *  Grid Definition Section and override the coordinate-conversion virtuals.
 *
 *  Common services provided here include: lazy coordinate caching, OGR spatial
 *  reference management, grid-hash computation, and property get/set dispatch. */
// ====================================================================================

class GridDefinition
{
  public:

                                GridDefinition();
                                GridDefinition(const GridDefinition& other);
    virtual                     ~GridDefinition();
    GridDefinition& operator=(const GridDefinition&) = default;

    virtual T::Hash             countHash() const; // Do not call this, call getGridHash() instead.
    virtual GridDefinition*     createGridDefinition() const;
    virtual void                getAttributeList(const std::string& prefix,T::AttributeList& attributeList) const;
    virtual T::GeometryId       getGridGeometryId() const;
    virtual std::string         getGridGeometryString() const;
    virtual void                getGridCellAverageSize(double& width,double& height) const;
    virtual T::Dimensions       getGridDimensions() const;
    T::Hash                     getGridHash() const;
    virtual bool                getGridLatLonArea(T::Coordinate& topLeft,T::Coordinate& topRight,T::Coordinate& bottomLeft,T::Coordinate& bottomRight);
    virtual T::Coordinate_svec  getGridLatLonCoordinates() const;
    virtual bool                getGridLatLonCoordinatesByGridPoint(uint grid_i,uint grid_j,double& lat,double& lon) const;
    virtual void                getGridLatLonCoordinatesByGridPointList(std::vector<T::Point>& gridPoints,T::Coordinate_vec& coordinates,std::vector<bool>& found) const;
    virtual bool                getGridLatLonCoordinatesByGridPosition(double grid_i,double grid_j,double& lat,double& lon) const;
    virtual bool                getGridLatLonCoordinatesByOriginalCoordinates(double x,double y,double& lat,double& lon) const;
    virtual bool                getGridMetricArea(T::Coordinate& topLeft,T::Coordinate& topRight,T::Coordinate& bottomLeft,T::Coordinate& bottomRight);
    virtual bool                getGridMetricCellSize(double& width,double& height) const;
    virtual bool                getGridMetricSize(double& width,double& height) const;
    virtual T::Coordinate_svec  getGridOriginalCoordinates() const;
    virtual T::Coordinate_svec  getGridOriginalCoordinatesNoCache() const;
    virtual bool                getGridOriginalCoordinatesByGridPoint(uint grid_i,uint grid_j,double& x,double& y) const;
    virtual void                getGridOriginalCoordinatesByGridPointList(std::vector<T::Point>& gridPoints,std::vector<double>& x,std::vector<double>& y,std::vector<bool>& found) const;
    virtual bool                getGridOriginalCoordinatesByGridPosition(double grid_i,double grid_j,double& x,double& y) const;
    virtual bool                getGridOriginalCoordinatesByLatLonCoordinates(double lat,double lon,double& x,double& y) const;
    virtual bool                getGridOriginalCoordinatesByLatLonCoordinatesNoCache(double lat,double lon,double& x,double& y) const;
    virtual void                getGridPointListByLatLonCoordinates(T::Coordinate_vec& latlon,T::Coordinate_vec& points) const;
    virtual bool                getGridPointByLatLonCoordinates(double lat,double lon,double& grid_i,double& grid_j) const;
    virtual bool                getGridPointByLatLonCoordinatesNoCache(double lat,double lon,double& grid_i,double& grid_j) const;
    virtual bool                getGridPointByOriginalCoordinates(double x,double y,double& grid_i,double& grid_j) const;
    T::GridProjection           getGridProjection() const;
    virtual std::size_t         getGridColumnCount() const;
    virtual std::size_t         getGridRowCount() const;
    virtual uint                getTemplateNumber() const;
    T::SpatialRef_sptr          getSpatialReference();
    void                        removeSpatialReference();
    virtual std::string         getWKT();
    virtual std::string         getProj4();
    virtual void                initSpatialReference();
    bool                        isGridGlobal() const;
    bool                        isRelativeUV() const;
    virtual bool                reverseXDirection() const;
    virtual bool                reverseYDirection() const;

    virtual EarthShapeSettings* getEarthShape() const;
    virtual LatLonSettings *    getLatLon() const;
    virtual RotationSettings*   getRotation() const;
    virtual ResolutionSettings* getResolution() const;

    virtual void                setGridGeometryId(T::GeometryId geometryId);

    virtual bool                getProperty(uint propertyId,Int64& value);
    virtual void                getProperties(T::PropertySettingVec& properties);
    virtual bool                setProperty(uint propertyId,Int64 value);

    virtual void                read(MemoryReader& memoryReader);
    virtual void                write(DataWriter& dataWriter);
    virtual void                print(std::ostream& stream,uint level,uint optionFlags) const;

    // These methods are used for overriding the earth shape parameters in the grid file

    virtual double              getEarthSemiMajor();
    virtual double              getEarthSemiMinor();
    virtual void                setEarthSemiMajor(double value);
    virtual void                setEarthSemiMinor(double value);

  protected:

    virtual void                addSpatialReference(T::SpatialRef_sptr sp);

    virtual void                getProperties_EarthShape(T::PropertySettingVec& properties);
    virtual void                getProperties_Grid(T::PropertySettingVec& properties);
    virtual void                getProperties_Rotation(T::PropertySettingVec& properties);
    virtual void                getProperties_LatLon(T::PropertySettingVec& properties);

    virtual bool                getProperty_EarthShape(uint propertyId,Int64& value);
    virtual bool                getProperty_Grid(uint propertyId,Int64& value);
    virtual bool                getProperty_Rotation(uint propertyId,Int64& value);
    virtual bool                getProperty_LatLon(uint propertyId,Int64& value);

    virtual bool                setProperty_EarthShape(uint propertyId,Int64 value);
    virtual bool                setProperty_Grid(uint propertyId,Int64 value);
    virtual bool                setProperty_Rotation(uint propertyId,Int64 value);
    virtual bool                setProperty_LatLon(uint propertyId,Int64 value);

    virtual double              getMajorAxis(EarthShapeSettings& earthSettings);
    virtual double              getMinorAxis(EarthShapeSettings& earthSettings);
    virtual double              getFlattening(EarthShapeSettings& earthSettings);

    virtual void                insertTransformIntoCache(std::size_t hash,double lat,double lon,double x,double y) const;
    virtual bool                getTransformFromCache(std::size_t hash,double lat,double lon,double& x,double& y) const;


    /*! \brief The spatial reference. */
    T::SpatialRef_sptr          mSpatialReference;

    double                      mEarth_semiMajor;  //!< Override for the ellipsoid semi-major axis (metres).
    double                      mEarth_semiMinor;  //!< Override for the ellipsoid semi-minor axis (metres).

    /*! \brief The hash of the grid. */
    mutable T::Hash             mHash;

    /*! \brief The geometry identifier. */
    T::GeometryId               mGeometryId;

    /*! \brief The grid projection. */
    T::GridProjection           mGridProjection;

    /*! \brief The indication flag for the global grid. */
    bool                        mGlobal;
};


using GridDef_ptr = GridDefinition*;                            //!< Non-owning pointer to a GridDefinition.
using GridDef_pvec = std::vector<GridDefinition*>;              //!< Vector of non-owning GridDefinition pointers.
using GridDef_map = std::map<std::string,GridDefinition*>;      //!< Map from string key to non-owning GridDefinition pointer.
using GridDefinition_pmap = std::map<uint,GridDefinition*>;     //!< Map from uint key to non-owning GridDefinition pointer.
using GridDefinition_sptr = std::shared_ptr<GridDefinition>;    //!< Shared ownership pointer to a GridDefinition.
using GridDef_sptr = std::shared_ptr<GridDefinition>;           //!< Alias for GridDefinition_sptr.
using GridDef_spmap = std::map<std::string,GridDef_sptr>;       //!< Map from string key to shared GridDefinition pointer.
using GridDefinition_spvec = std::vector<GridDefinition_sptr>;  //!< Vector of shared GridDefinition pointers.

extern Fmi::Cache::CacheStats latlonCoordinateCache_stats;
extern Fmi::Cache::CacheStats originalCoordinateCache_stats;
extern Fmi::Cache::CacheStats transformCache1_stats;
extern Fmi::Cache::CacheStats transformCache2_stats;
extern Fmi::Cache::CacheStats transformCache3_stats;

extern T::SpatialRef_sptr latlonSpatialReference;


}  // namespace GRIB2
}  // namespace SmartMet
