#pragma once

#include <cstdint>
#include <ctime>
#include <iosfwd>
#include <string>
#include "BitmapSection.h"
#include "DataSection.h"
#include "GridSection.h"
#include "ProductSection.h"
#include "LocalSection.h"
#include "IndicatorSection.h"
#include "IdentificationSection.h"
#include "RepresentationSection.h"
#include "../common/Coordinate.h"
#include "../grid/Message.h"
#include "../common/Typedefs.h"
#include "../grid/Typedefs.h"
#include <atomic>

namespace SmartMet
{
namespace GRID
{
class GridFile;
}
}


namespace SmartMet
{
class MemoryReader;

namespace GRIB2
{

//class GridFile;




// ====================================================================================
/*! \brief GRIB edition 2 message — the main entry point for accessing GRIB 2 data.
 *
 *  Wraps the eight GRIB 2 sections (Indicator, Identification, Local, Grid, Product,
 *  Representation, Bitmap, Data) and implements the full GRID::Message virtual
 *  interface: coordinate conversions, grid metadata, parameter/level identification,
 *  and value decoding.
 *
 *  Sections are parsed lazily on first access via read(MemoryReader&) and cached in
 *  shared_ptr members.  Grid value decode results are cached via GRID::ValueCache
 *  keyed on mCacheKey / mOrigCacheKey. */
// ====================================================================================

class Message : public GRID::Message
{
  public:

                        Message();
                        Message(GRID::GridFile *gridFile,T::MessageIndex messageIndex,const GRID::MessageInfo& messageInfo);
                        Message(const Message& other);
    ~Message() override;
    Message& operator=(const Message&) = default;

    // ### Common methods for all message types

    void                getAttributeList(const std::string& prefix,T::AttributeList& attributeList) const override;
    bool                getAttributeValue(const char *attributeName, std::string& attributeValue) const override;
    bool                hasAttributeValue(const char *attributeName, const char *attributeValue) const override;
    T::FileId           getFileId() const override;
    T::FileType         getMessageType() const override;
    T::ProducerId       getProducerId() const override;
    T::GenerationId     getGenerationId() const override;
    char*               getMemoryPtr() const override;
    T::FilePosition     getFilePosition() const override;
    T::TimeString       getForecastTime() const override;
    time_t              getForecastTimeT() const override;
    T::ForecastType     getForecastType() const override;
    T::ForecastNumber   getForecastNumber() const override;

    uint                getGribVersion() const override;
    uint                getGribCentre() const override;
    uint                getGribSubCentre() const override;
    uint                getGribGeneratingProcessIdentifier() const override;
    uint                getGribTableVersion() const override;
    void                getSectionPositions(std::set<T::FilePosition>& positions) override;

    void                getGridCellAverageSize(double& width,double& height) const override;
    T::Dimensions       getGridDimensions() const override;
    T::GeometryId       getGridGeometryId() const override;
    std::string         getGridGeometryString() const override;
    T::Hash             getGridHash() const override;
    bool                getGridLatLonArea(T::Coordinate& topLeft,T::Coordinate& topRight,T::Coordinate& bottomLeft,T::Coordinate& bottomRight) override;
    T::Coordinate_svec  getGridLatLonCoordinates() const override;
    bool                getGridLatLonCoordinatesByGridPoint(uint grid_i,uint grid_j,double& lat,double& lon) const override;
    void                getGridLatLonCoordinatesByGridPointList(std::vector<T::Point>& gridPoints,T::Coordinate_vec& coordinates,std::vector<bool>& found) const override;
    bool                getGridLatLonCoordinatesByGridPosition(double grid_i,double grid_j,double& lat,double& lon) const override;
    bool                getGridLatLonCoordinatesByOriginalCoordinates(double x,double y,double& lat,double& lon) const override;
    bool                getGridMetricArea(T::Coordinate& topLeft,T::Coordinate& topRight,T::Coordinate& bottomLeft,T::Coordinate& bottomRight) override;
    bool                getGridMetricCellSize(double& width,double& height) const override;
    bool                getGridMetricSize(double& width,double& height) const override;
    T::Coordinate_svec  getGridOriginalCoordinates() const override;
    bool                getGridOriginalCoordinatesByGridPoint(uint grid_i,uint grid_j,double& x,double& y) const override;
    bool                getGridOriginalCoordinatesByGridPosition(double grid_i,double grid_j,double& x,double& y) const override;
    bool                getGridOriginalCoordinatesByLatLonCoordinates(double lat,double lon,double& x,double& y) const override;
    std::size_t         getGridOriginalValueCount() const override;
    int                 getGridOriginalValueIndex(uint grid_i,uint grid_j) const override;
    void                getGridOriginalValueVector(T::ParamValue_vec& values) const override;
    void                getGridPointListByLatLonCoordinates(T::Coordinate_vec& latlon,T::Coordinate_vec& points) const override;
    bool                getGridPointByLatLonCoordinates(double lat,double lon,double& grid_i,double& grid_j) const override;
    bool                getGridPointByLatLonCoordinatesNoCache(double lat,double lon,double& grid_i,double& grid_j) const override;
    bool                getGridPointByOriginalCoordinates(double x,double y,double& grid_i,double& grid_j) const override;
    T::GridProjection   getGridProjection() const override;
    void                getGridProjectionAttributes(const std::string& prefix,T::AttributeList& attributeList) const override;
    T::ParamLevel       getGridParameterLevel() const override;
    T::ParamLevelId     getGridParameterLevelId() const override;
    void                getGridMinAndMaxValues(T::ParamValue& minValue,T::ParamValue& maxValue) const override;
    std::size_t         getGridColumnCount() const override;
    std::size_t         getGridRowCount() const override;
    T::ParamValue       getGridValueByGridPoint(uint grid_i,uint grid_j) const override;
    void                getGridValueVector(T::ParamValue_vec& values) const override;
    void                getGridValuesByPointList(std::vector<T::Point>& gridPoints,T::ParamValue_vec& values) const override;
    void                getGridValueVectorByLatLonCoordinateList(std::vector<T::Coordinate>& coordinates,short areaInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values) const override;
    T::TimeString       getReferenceTime() const override;
    T::SpatialRef_sptr  getSpatialReference() const override;
    std::string         getWKT() const override;
    std::string         getProj4() const override;
    void                initSpatialReference() override;
    bool                isGridGlobal() const override;
    bool                isRelativeUV() const override;
    bool                reverseXDirection() const override;
    bool                reverseYDirection() const override;

    bool                getProperty(uint propertyId,Int64& value) override;
    bool                getProperty(const char *propertyName,Int64& value) override;

    void                getProperties(T::PropertySettingVec& properties) override;

    bool                setProperty(uint propertyId,Int64 value) override;
    bool                setProperty(uint propertyId,double value) override;
    bool                setProperty(const char *propertyName,Int64 value) override;
    bool                setProperty(const char *propertyName,double value) override;

    void                setGridGeometryId(T::GeometryId geometryId) override;
    void                setGridValues(T::ParamValue_vec& values) override;


    // ### Message/file type specific methods

    BitmapSect_sptr     getBitmapSection() const;
    IdentifSect_sptr    getIdentificationSection() const;
    GridSect_sptr       getGridSection() const;
    RepresentSect_sptr  getRepresentationSection() const;
    IndicatorSect_sptr  getIndicatorSection() const;
    LocalSect_sptr      getLocalSection() const;
    ProductSect_sptr    getProductSection() const;
    DataSect_sptr       getDataSection() const;
    BitmapSect_sptr     getPreviousBitmapSection() const;
    std::uint8_t        getTablesVersion() const;

    bool                hasRequiredSections() const;
    void                copyMissingSections(const Message& other);
    void                initParameterInfo();

    void                initIndicatorSection();
    void                initIdentificationSection();
    void                initLocalSection();
    void                initGridSection();
    void                initProductSection();
    void                initRepresentationSection();
    void                initBitmapSection();
    void                initDataSection();

    void                lockData() override;
    void                unlockData() override;

    void                setBitmapSection(BitmapSect_sptr bitmapSection);
    void                setBitmapSection(BitmapSection *bitmapSection);
    void                setIdentificationSection(IdentifSect_sptr identificationSection);
    void                setIdentificationSection(IdentificationSection *identificationSection);
    void                setGridSection(GridSect_sptr gridSection);
    void                setGridSection(GridSection *gridSection);
    void                setRepresentationSection(RepresentSect_sptr representationSection);
    void                setRepresentationSection(RepresentationSection *representationSection);
    void                setIndicatorSection(IndicatorSect_sptr indicatorSection);
    void                setIndicatorSection(IndicatorSection *indicatorSection);
    void                setLocalSection(LocalSect_sptr localSection);
    void                setLocalSection(LocalSection *localSection);
    void                setProductSection(ProductSect_sptr productSection);
    void                setProductSection(ProductSection *productSection);
    void                setDataSection(DataSect_sptr dataSection);
    void                setDataSection(DataSection *dataSection);
    void                setPreviousBitmapSection(BitmapSect_sptr previousBitmapSection);
    bool                refersToPreviousBitmap() const;

    // Fast access to substructures

    T::Data_ptr         getBitmapDataPtr() const;
    std::size_t         getBitmapDataSizeInBytes() const;
    T::Data_ptr         getDataPtr() const;
    std::size_t         getDataSize() const;

    bool                isRead() override;
    void                read() override;
    void                read(MemoryReader& memoryReader) override;
    void                write(DataWriter& dataWriter) override;
    void                print(std::ostream& stream,uint level,uint optionFlags) const override;
    void                premap() const override;

    /*! \brief The key of the cached values that getGridValueVector() returns, or 0 if they
     *  have not been cached. Use ValueCache::getValuesStamp() to check that the values are
     *  still cached and to identify them. */
    uint                getValueCacheKey() const { return mCacheKey.load(); }


  private:

    bool                readInheritedSections(MemoryReader& memoryReader);

    /*! \brief  The message start position in the file. */
    T::FilePosition     mFilePosition;

    T::FilePosition     mOriginalFilePosition;  //!< File position before any in-place modifications.

    /*! \brief  A shared pointer to the IndicatorSection object. */
    IndicatorSect_sptr  mIndicatorSection;

    /*! \brief  A shared pointer to the IdentificationSection object. */
    IdentifSect_sptr    mIdentificationSection;

    /*! \brief  A shared pointer to the LocalSection object. */
    LocalSect_sptr      mLocalSection;

    /*! \brief  A shared pointer to the GridSection object. */
    GridSect_sptr       mGridSection;

    /*! \brief  An unique pointer to the ProductSection object. */
    ProductSect_sptr    mProductSection;

    /*! \brief  An unique pointer to the RepresentationSection object. */
    RepresentSect_sptr  mRepresentationSection;

    /*! \brief  A shared pointer to the BitmapSection object. */
    BitmapSect_sptr     mBitmapSection;

    /*! \brief  An unique pointer to the DataSection object. */
    DataSect_sptr       mDataSection;

    /*! \brief  Reference to an earlier bitmap */
    BitmapSect_sptr     mPreviousBitmapSection;

    /*! \brief  A cache key that was used for caching the grid data (that might be modified). */
    mutable std::atomic<uint> mCacheKey;

    /*! \brief  A cache key that was used for caching the original grid data. */
    mutable std::atomic<uint> mOrigCacheKey;

    time_t              mForecastTimeT;     //!< Cached forecast time as a Unix timestamp.

    /*! \brief Indicates if the message is already read. */
    bool                mIsRead;

    /*! \brief  The time of the latest failed value decoding (0 = none). Decoding
                is not retried for a while after a failure. */
    mutable std::atomic<time_t> mValueDecodingFailedTime;

    mutable bool        mDataLocked;        //!< True while a concurrent thread holds the data for read.



  public:

    /*! \brief GRIB 2 section numbers used to identify each section in a message. */
    class SectionNumber
    {
      public:
        enum
	  {
	   indicator_section       = 0,  //!< Section 0 — Indicator Section.
	   identification_section  = 1,  //!< Section 1 — Identification Section.
	   local_section           = 2,  //!< Section 2 — Local Use Section.
	   grid_section            = 3,  //!< Section 3 — Grid Definition Section.
	   product_section         = 4,  //!< Section 4 — Product Definition Section.
	   representation_section  = 5,  //!< Section 5 — Data Representation Section.
	   bitmap_section          = 6,  //!< Section 6 — Bit-Map Section.
	   data_section            = 7,  //!< Section 7 — Data Section.
	   end_section             = 8   //!< Section 8 — End Section.
	  };
    };
};





}  // namespace GRIB2
}  // namespace SmartMet
