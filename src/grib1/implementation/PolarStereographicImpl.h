#pragma once

#include <cstddef>
#include <iosfwd>
#include <string>
#include "../definition/PolarStereographic.h"
#include "../../common/Coordinate.h"
#include "../../common/Typedefs.h"
#include "../../grid/Typedefs.h"
#include <atomic>

namespace SmartMet
{
namespace GRIB1
{

class PolarStereographicImpl : public PolarStereographic
{
  public:

                        PolarStereographicImpl();
                        PolarStereographicImpl(const PolarStereographicImpl& other);
    ~PolarStereographicImpl() override;
    PolarStereographicImpl& operator=(const PolarStereographicImpl&) = default;

    GridDefinition*     createGridDefinition() const override;

    bool                getGridMetricCellSize(double& width,double& height) const override;
    T::Coordinate_svec  getGridOriginalCoordinatesNoCache() const override;
    T::Dimensions       getGridDimensions() const override;
    std::size_t         getGridColumnCount() const override;
    std::size_t         getGridRowCount() const override;
    std::string         getGridGeometryString() const override;
    bool                getGridPointByOriginalCoordinates(double x,double y,double& grid_i,double& grid_j) const override;
    bool                getGridOriginalCoordinatesByGridPosition(double grid_i,double grid_j,double& x,double& y) const override;
    bool                reverseXDirection() const override;
    bool                reverseYDirection() const override;

    bool                getProperty(uint propertyId,Int64& value) override;
    void                getProperties(T::PropertySettingVec& properties) override;
    bool                setProperty(uint propertyId,Int64 value) override;

    void                initSpatialReference() override;
    void                print(std::ostream& stream,uint level,uint optionFlags) const override;
    void                read(MemoryReader& memoryReader) override;

  protected:

    void                init() const;

    mutable double      mDxx = 0.0;
    mutable double      mDyy = 0.0;
    mutable double      mStartX = 0.0;
    mutable double      mStartY = 0.0;
    mutable std::atomic<bool> mInitialized = false;

};

}  // namespace GRIB1
}  // namespace SmartMet
