#pragma once

#include <cstddef>
#include <iosfwd>
#include <string>
#include "../definition/LatLon.h"
#include "../../common/Coordinate.h"
#include "../../common/Typedefs.h"
#include "../../grid/Typedefs.h"
#include <atomic>

namespace SmartMet
{
namespace GRIB1
{

class LatLonImpl : public LatLon
{
  public:

                        LatLonImpl();
                        LatLonImpl(const LatLonImpl& other);
    ~LatLonImpl() override;
    LatLonImpl& operator=(const LatLonImpl&) = default;

    GridDefinition*     createGridDefinition() const override;

    bool                getGridMetricCellSize(double& width,double& height) const override;
    bool                getLatLonAxes(std::vector<double>& lon, std::vector<double>& lat) const;
    T::Coordinate_svec  getGridOriginalCoordinatesNoCache() const override;
    T::Dimensions       getGridDimensions() const override;
    std::size_t         getGridColumnCount() const override;
    std::size_t         getGridRowCount() const override;
    std::string         getGridGeometryString() const override;
    T::Coordinate_svec  getGridLatLonCoordinates() const override;
    bool                getGridLatLonCoordinatesByGridPoint(uint grid_i,uint grid_j,double& lat,double& lon) const override;
    bool                getGridLatLonCoordinatesByGridPosition(double grid_i,double grid_j,double& lat,double& lon) const override;
    bool                getGridLatLonCoordinatesByOriginalCoordinates(double x,double y,double& lat,double& lon) const override;
    bool                getGridOriginalCoordinatesByGridPoint(uint grid_i,uint grid_j,double& x,double& y) const override;
    bool                getGridOriginalCoordinatesByGridPosition(double grid_i,double grid_j,double& x,double& y) const override;
    bool                getGridOriginalCoordinatesByLatLonCoordinates(double lat,double lon,double& x,double& y) const override;
    bool                getGridPointByLatLonCoordinates(double lat,double lon,double& grid_i,double& grid_j) const override;
    bool                getGridPointByOriginalCoordinates(double x,double y,double& grid_i,double& grid_j) const override;
    bool                reverseXDirection() const override;
    bool                reverseYDirection() const override;

    bool                getProperty(uint propertyId,Int64& value) override;
    void                getProperties(T::PropertySettingVec& properties) override;
    bool                setProperty(uint propertyId,Int64 value) override;

    void                initSpatialReference() override;
    void                print(std::ostream& stream,uint level,uint optionFlags) const override;
    void                read(MemoryReader& memoryReader) override;

  private:

    void                init() const;

    mutable double      mDx{0};
    mutable double      mDy{0};
    mutable double      mStartX{0};
    mutable double      mStartY{0};
    mutable std::atomic<bool> mInitialized{false};
};

}  // namespace GRIB1
}  // namespace SmartMet
