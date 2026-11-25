#pragma once

#include <map>
#include <cstddef>
#include <cstdint>
#include <iosfwd>
#include <memory>
#include <string>
#include <vector>
#include "../grid/Typedefs.h"
#include "../common/Coordinate.h"
#include "../common/Dimensions.h"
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
namespace GRIB1
{
class GridAreaSettings;
class ResolutionFlagsSettings;
class RotationSettings;
class ScanningModeSettings;
}
}
namespace SmartMet
{
namespace T
{
class AttributeList;
}
}


namespace SmartMet
{
class DataWriter;
class MemoryReader;

namespace GRIB1
{

// ====================================================================================
/*! \brief Abstract base class for GRIB 1 grid definitions.
 *
 *  Derived classes (LatLonImpl, RotatedLatLonImpl, PolarStereographicImpl, etc.) in
 *  the implementation/ directory encode the projection-specific parameters from the
 *  Grid Description Section and override the coordinate-conversion virtuals.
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
    virtual T::Dimensions       getGridDimensions() const;
    virtual T::GeometryId       getGridGeometryId() const;
    virtual std::string         getGridGeometryString() const;
    T::Hash                     getGridHash() const;
    virtual bool                getGridLatLonArea(T::Coordinate& topLeft,T::Coordinate& topRight,T::Coordinate& bottomLeft,T::Coordinate& bottomRight);
    virtual T::Coordinate_svec  getGridLatLonCoordinates() const;
    virtual bool                getGridLatLonCoordinatesByGridPoint(uint grid_i,uint grid_j,double& lat,double& lon) const;
    virtual bool                getGridLatLonCoordinatesByGridPosition(double grid_i,double grid_j,double& lat,double& lon) const;
    virtual bool                getGridLatLonCoordinatesByOriginalCoordinates(double x,double y,double& lat,double& lon) const;
    virtual bool                getGridMetricArea(T::Coordinate& topLeft,T::Coordinate& topRight,T::Coordinate& bottomLeft,T::Coordinate& bottomRight);
    virtual void                getGridCellAverageSize(double& width,double& height) const;
    virtual bool                getGridMetricCellSize(double& width,double& height) const;
    virtual bool                getGridMetricSize(double& width,double& height) const;
    virtual T::Coordinate_svec  getGridOriginalCoordinates() const;
    virtual T::Coordinate_svec  getGridOriginalCoordinatesNoCache() const;
    virtual bool                getGridOriginalCoordinatesByGridPoint(uint grid_i,uint grid_j,double& x,double& y) const;
    virtual bool                getGridOriginalCoordinatesByGridPosition(double grid_i,double grid_j,double& x,double& y) const;
    virtual bool                getGridOriginalCoordinatesByLatLonCoordinates(double lat,double lon,double& x,double& y) const;
    virtual bool                getGridOriginalCoordinatesByLatLonCoordinatesNoCache(double lat,double lon,double& x,double& y) const;
    virtual std::uint32_t       getGridOriginalValueCount() const;
    virtual int                 getGridOriginalValueIndex(uint grid_i,uint grid_j) const;
    virtual bool                getGridPointByLatLonCoordinates(double lat,double lon,double& grid_i,double& grid_j) const;
    virtual bool                getGridPointByLatLonCoordinatesNoCache(double lat,double lon,double& grid_i,double& grid_j) const;
    virtual void                getGridPointListByLatLonCoordinates(T::Coordinate_vec& latlon,T::Coordinate_vec& points) const;
    virtual bool                getGridPointByOriginalCoordinates(double x,double y,double& grid_i,double& grid_j) const;
    virtual T::GridProjection   getGridProjection() const;
    virtual std::size_t         getGridColumnCount() const;
    virtual std::size_t         getGridRowCount() const;
    virtual uint                getTemplateNumber() const;

    virtual bool                reverseXDirection() const;
    virtual bool                reverseYDirection() const;
    virtual void                initSpatialReference();
    void                        removeSpatialReference();
    virtual void                setGridGeometryId(T::GeometryId geometryId);

    virtual bool                getProperty(uint propertyId,Int64& value);
    virtual bool                getProperty(uint propertyId,double& value);
    virtual void                getProperties(T::PropertySettingVec& properties);

    virtual bool                setProperty(uint propertyId,Int64 value);
    virtual bool                setProperty(uint propertyId,double value);

    T::SpatialRef_sptr          getSpatialReference();
    virtual std::string         getWKT();
    virtual std::string         getProj4();
    bool                        isGridGlobal() const;
    bool                        isRelativeUV() const;

    virtual void                read(MemoryReader& memoryReader);
    virtual void                write(DataWriter& dataWriter);
    virtual void                print(std::ostream& stream,uint level,uint optionFlags) const;

    // These methods are used for overriding the earth shape parameters in the grid file

    virtual double              getEarthSemiMajor();
    virtual double              getEarthSemiMinor();
    virtual void                setEarthSemiMajor(double value);
    virtual void                setEarthSemiMinor(double value);

    virtual GridAreaSettings*        getGridArea() const;
    virtual ScanningModeSettings*    getScanningMode() const;
    virtual ResolutionFlagsSettings* getResolutionFlags() const;
    virtual RotationSettings*        getRotation() const;


   protected:

    virtual void                addSpatialReference(T::SpatialRef_sptr sp);

    virtual double              getMajorAxis(uchar resolutionAndComponentFlags);
    virtual double              getMinorAxis(uchar resolutionAndComponentFlags);
    virtual double              getFlattening(uchar resolutionAndComponentFlags);

    virtual void                insertTransformIntoCache(std::size_t hash,double lat,double lon,double x,double y) const;
    virtual bool                getTransformFromCache(std::size_t hash,double lat,double lon,double& x,double& y) const;

    virtual void                getProperties_gridArea(T::PropertySettingVec& properties);
    virtual void                getProperties_scanningMode(T::PropertySettingVec& properties);
    virtual void                getProperties_resolutionFlags(T::PropertySettingVec& properties);
    virtual void                getProperties_rotation(T::PropertySettingVec& properties);

    virtual bool                getProperty_gridArea(uint propertyId,Int64& value);
    virtual bool                getProperty_scanningMode(uint propertyId,Int64& value);
    virtual bool                getProperty_resolutionFlags(uint propertyId,Int64& value);
    virtual bool                getProperty_rotation(uint propertyId,Int64& value);
    virtual bool                getProperty_rotation(uint propertyId,double& value);

    virtual bool                setProperty_gridArea(uint propertyId,Int64 value);
    virtual bool                setProperty_scanningMode(uint propertyId,Int64 value);
    virtual bool                setProperty_resolutionFlags(uint propertyId,Int64 value);
    virtual bool                setProperty_rotation(uint propertyId,Int64 value);
    virtual bool                setProperty_rotation(uint propertyId,double value);

    /*! \brief The spatial reference. */
     T::SpatialRef_sptr         mSpatialReference;

     double                     mEarth_semiMajor;  //!< Override for the ellipsoid semi-major axis (metres).
     double                     mEarth_semiMinor;  //!< Override for the ellipsoid semi-minor axis (metres).

     /*! \brief The hash of the grid. */
     mutable T::Hash            mHash;

     /*! \brief The geometry identifier. */
     T::GeometryId              mGeometryId;

     /*! \brief The grid projection. */
     T::GridProjection          mGridProjection;

     /*! \brief The indication flag for the global grid. */
     bool                       mGlobal;
};

using GridDef_ptr = GridDefinition*;                          //!< Non-owning pointer to a GridDefinition.
using GridDef_sptr = std::shared_ptr<GridDefinition>;         //!< Shared ownership pointer to a GridDefinition.
using GridDefinition_sptr = std::shared_ptr<GridDefinition>;  //!< Alias for GridDef_sptr.
using GridDef_pvec = std::vector<GridDef_ptr>;                //!< Vector of non-owning GridDefinition pointers.
using GridDefinition_pmap = std::map<uint,GridDef_ptr>;       //!< Map from uint key to non-owning GridDefinition pointer.
using GridDef_map = std::map<std::string,GridDef_ptr>;        //!< Map from string key to non-owning GridDefinition pointer.
using GridDef_spmap = std::map<std::string,GridDef_sptr>;     //!< Map from string key to shared GridDefinition pointer.

extern Fmi::Cache::CacheStats latlonCoordinateCache_stats;
extern Fmi::Cache::CacheStats originalCoordinateCache_stats;
extern Fmi::Cache::CacheStats transformCache1_stats;
extern Fmi::Cache::CacheStats transformCache2_stats;
extern Fmi::Cache::CacheStats transformCache3_stats;

extern T::SpatialRef_sptr latlonSpatialReference;

}  // namespace GRID
}  // namespace SmartMet
