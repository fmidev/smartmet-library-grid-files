#include "Message.h"
#include <macgyver/Exception.h>
#include <sys/mman.h>
#include <macgyver/FastMath.h>
#include <macgyver/StringConversion.h>
#include <ogr_spatialref.h>
#include <algorithm>
#include <ctime>
#include <iostream>
#include <memory>
#include <set>
#include <utility>
#include <cmath>
#include <cstdio>
#include <vector>
#include "BitmapSection.h"
#include "DataSection.h"
#include "GridSection.h"
#include "IdentificationSection.h"
#include "IndicatorSection.h"
#include "LocalSection.h"
#include "ProductSection.h"
#include "RepresentationSection.h"
#include "../grid/PrintOptions.h"
#include "../grid/ValueCache.h"
#include "../grid/Typedefs.h"
#include "../grid/GridFile.h"
#include "../common/BitArrayWriter.h"
#include "../common/Dimensions.h"
#include "../common/GeneralFunctions.h"
#include "../common/InterpolationFunctions.h"
#include "../common/MemoryMapper.h"
#include "../identification/GridDef.h"
#include "../common/ShowFunction.h"
#include "../common/AttributeList.h"
#include "../common/AutoThreadLock.h"
#include "../common/Coordinate.h"
#include "../common/DataWriter.h"
#include "../common/MemoryReader.h"
#include "../common/Point.h"
#include "../common/StringFactory.h"
#include "Properties.h"
#include "../grid/Message.h"
#include "../identification/FmiParameterDef.h"
#include "../identification/Grib2ParameterDef.h"
#include "../identification/GribParameterDef.h"
#include <fmt/format.h>
#include <array>
#include <mutex>
#include <string>


#define FUNCTION_TRACE FUNCTION_TRACE_OFF


namespace
{
// The temporary vector cache already holds mThreadLock on one entry path.
// Use a separate, bounded set of locks for cold JPEG2000 reads. A prime
// stripe count avoids clustering aligned message addresses on a few locks.
std::mutex& jpegDecodeMutex(const void* message)
{
  static std::array<std::mutex,1021> locks;
  return locks[reinterpret_cast<std::uintptr_t>(message) % locks.size()];
}

// Decoding is not retried for this many seconds after it has failed. The
// failure may be transient, for example if the file was still being written,
// so the message must not stay empty for the rest of its lifetime.
constexpr time_t kDecodingRetryDelay = 60;

bool decodingFailedRecently(time_t theFailureTime)
{
  return theFailureTime != 0 && time(nullptr) < theFailureTime + kDecodingRetryDelay;
}
}  // namespace

namespace SmartMet
{
namespace GRIB2
{


/*! \brief The constructor of the class. */

Message::Message()
{
  FUNCTION_TRACE
  try
  {
    mFilePosition = 0;
    mGeometryId = 0;
    mFmiParameterLevelId = 0;
    mCacheKey = 0;
    mOrigCacheKey = 0;
    mOriginalFilePosition = 0;
    mValueDecodingFailedTime = 0;
    mIsRead = false;
    mMessageSize = 0;
    mDataLocked = false;
    mFileType = T::FileTypeValue::Grib2;
    mForecastTimeT = 0;
    mFileMemoryPtr = nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The constructor that initializes the message from grid file metadata. */

Message::Message(GRID::GridFile *gridFile,T::MessageIndex messageIndex,const GRID::MessageInfo& messageInfo)
{
  FUNCTION_TRACE
  try
  {
    mGridFilePtr = gridFile;
    mMessageIndex = messageIndex;
    mFilePosition = messageInfo.mFilePosition;
    mFileMemoryPtr = messageInfo.mFileMemoryPtr;
    mMessageSize = messageInfo.mMessageSize;
    mFmiParameterId = messageInfo.mFmiParameterId;
    mFmiParameterName = messageInfo.mFmiParameterName;
    mFmiParameterLevelId = messageInfo.mFmiParameterLevelId;
    mParameterLevel = messageInfo.mParameterLevel;
    mGeometryId = messageInfo.mGeometryId;
    mCacheKey = 0;
    mOrigCacheKey = 0;
    mOriginalFilePosition = 0;
    mValueDecodingFailedTime = 0;
    mIsRead = false;
    mDataLocked = false;
    mFileType = T::FileTypeValue::Grib2;
    mForecastTimeT = messageInfo.mForecastTime;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The copy constructor of the class. */

Message::Message(const Message& other)
:GRID::Message(other)
{
  FUNCTION_TRACE
  try
  {
    mGridFilePtr = nullptr;
    mFilePosition = other.mFilePosition;
    mMessageSize = other.mMessageSize;
    mFileMemoryPtr = nullptr;
    mIsRead = true;
    mForecastTimeT = other.mForecastTimeT;

    if (other.mIndicatorSection)
    {
      mIndicatorSection = std::make_shared<IndicatorSection>(*(other.mIndicatorSection.get()));
      mIndicatorSection->setMessagePtr(this);
    }

    if (other.mIdentificationSection)
    {
      mIdentificationSection = std::make_shared<IdentificationSection>(*(other.mIdentificationSection.get()));
      mIdentificationSection->setMessagePtr(this);
    }

    if (other.mLocalSection)
    {
      mLocalSection = std::make_shared<LocalSection>(*(other.mLocalSection.get()));
      mLocalSection->setMessagePtr(this);
    }

    if (other.mGridSection)
    {
      mGridSection = std::make_shared<GridSection>(*(other.mGridSection.get()));
      mGridSection->setMessagePtr(this);
    }

    if (other.mProductSection)
    {
      mProductSection = std::make_shared<ProductSection>(*(other.mProductSection.get()));
      mProductSection->setMessagePtr(this);
    }

    if (other.mRepresentationSection)
    {
      mRepresentationSection = std::make_shared<RepresentationSection>(*(other.mRepresentationSection.get()));
      mRepresentationSection->setMessagePtr(this);
    }

    if (other.mBitmapSection)
    {
      mBitmapSection = std::make_shared<BitmapSection>(*(other.mBitmapSection.get()));
      mBitmapSection->setMessagePtr(this);
    }

    if (other.mDataSection)
    {
      mDataSection = std::make_shared<DataSection>(*(other.mDataSection.get()));
      mDataSection->setMessagePtr(this);
    }

    if (other.mPreviousBitmapSection)
    {
      mPreviousBitmapSection = std::make_shared<BitmapSection>(*(other.mPreviousBitmapSection.get()));
      mPreviousBitmapSection->setMessagePtr(this);
    }

    mCacheKey = 0;
    mOrigCacheKey = 0;
    mOriginalFilePosition = other.mOriginalFilePosition;
    mValueDecodingFailedTime = other.mValueDecodingFailedTime.load();
    mDataLocked = false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The destructor of the class. */

Message::~Message()
{
  FUNCTION_TRACE
  try
  {
    if (mCacheKey)
      GRID::valueCache.deleteValues(mCacheKey);

    if (mOrigCacheKey)
      GRID::valueCache.deleteValues(mOrigCacheKey);

    if (mDataLocked)
    {
      auto *addr = getDataPtr();
      auto len = getDataSize();

      if (addr != nullptr &&  len > 0)
      {
        munlock(addr,len);
        mDataLocked = false;
      }
    }
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Destructor failed",nullptr);
    exception.printError();
  }
}





/*! \brief The method premaps the message data and bitmap into memory. */

void Message::premap() const
{
  FUNCTION_TRACE
  try
  {
    if (mGridFilePtr->hasMemoryMapperError())
    {
      Fmi::Exception exception(BCP,"Memory mapper has set fail flag for the current file!",nullptr);
      exception.addParameter("Filename",mGridFilePtr->getFileName());
      throw exception;
    }

    // Only the first caller premaps the data, the others may continue at once
    if (mPremapped.exchange(true))
      return;

    if (mDataSection)
    {
      auto *addr = mDataSection->getDataPtr();
      auto sz = mDataSection->getDataSize();

      if (addr && sz > 0)
      {
        memoryMapper.premap((char*)addr,(char*)addr+sz-1);
      }
    }

    if (mBitmapSection)
    {
      auto *bitmap = mBitmapSection->getBitmapDataPtr();
      auto sz = mBitmapSection->getBitmapDataSizeInBytes();

      if (bitmap && sz > 0)
        memoryMapper.premap((char*)bitmap,(char*)bitmap+sz-1);
    }

    if (mGridFilePtr->hasMemoryMapperError())
    {
      Fmi::Exception exception(BCP,"Memory mapper has set fail flag for the current file!",nullptr);
      exception.addParameter("Filename",mGridFilePtr->getFileName());
      throw exception;
    }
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

bool Message::setProperty(uint propertyId,Int64 value)
{
  FUNCTION_TRACE
  try
  {
    if (propertyId >= Property::IndicatorSection::FirstProperty  &&  propertyId <= Property::IndicatorSection::LastProperty)
    {
      initIndicatorSection();
      return mIndicatorSection->setProperty(propertyId,value);
    }

    if (propertyId >= Property::IdentificationSection::FirstProperty  &&  propertyId <= Property::IdentificationSection::LastProperty)
    {
      initIdentificationSection();
      return mIdentificationSection->setProperty(propertyId,value);
    }

    if (propertyId >= Property::LocalSection::FirstProperty  &&  propertyId <= Property::LocalSection::LastProperty)
    {
      initLocalSection();
      return mLocalSection->setProperty(propertyId,value);
    }

    if (propertyId >= Property::GridSection::FirstProperty  &&  propertyId <= Property::GridSection::LastProperty)
    {
      initGridSection();
      return mGridSection->setProperty(propertyId,value);
    }

    if (propertyId >= Property::ProductSection::FirstProperty  &&  propertyId <= Property::ProductSection::LastProperty)
    {
      initProductSection();
      return mProductSection->setProperty(propertyId,value);
    }

    if (propertyId >= Property::RepresentationSection::FirstProperty  &&  propertyId <= Property::RepresentationSection::LastProperty)
    {
      initRepresentationSection();
      return mRepresentationSection->setProperty(propertyId,value);
    }

    if (propertyId >= Property::BitmapSection::FirstProperty  &&  propertyId <= Property::BitmapSection::LastProperty)
    {
      initBitmapSection();
      return mBitmapSection->setProperty(propertyId,value);
    }

    if (propertyId >= Property::DataSection::FirstProperty  &&  propertyId <= Property::DataSection::LastProperty)
    {
      initDataSection();
      return mDataSection->setProperty(propertyId,value);
    }

    return false;
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("propertyId",Fmi::to_string(propertyId));
    exception.addParameter("value",std::to_string(value));
    throw exception;
  }
}





/*! \brief The method is used for setting a (double) value for the property according to the property id.

        \param propertyId  The (numeric) identifier of the requested property.
        \param value       The value of the property to be set.
        \return            The method returns true if the value of the requested property was set.
*/

bool Message::setProperty(uint propertyId,double value)
{
  FUNCTION_TRACE
  try
  {
    return setProperty(propertyId,C_INT64(value));
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("propertyId",Fmi::to_string(propertyId));
    exception.addParameter("value",Fmi::to_string(value));
    throw exception;
  }
}





/*! \brief The method is used for setting a (Int64) value for the property according to the property name.

        \param propertyName  The unique name of the requested property.
        \param value         The value of the property to be set.
        \return              The method returns true if the value of the requested property was set.
*/

bool Message::setProperty(const char *propertyName,Int64 value)
{
  FUNCTION_TRACE
  try
  {
    uint id = gribProperty.getPropertyId(propertyName);
    if (id == 0)
    {
      Fmi::Exception exception(BCP,"Unknown property name!");
      exception.addParameter("propertyName",propertyName);
    }

    return setProperty(id,value);
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("propertyName",propertyName);
    exception.addParameter("value",std::to_string(value));
    throw exception;
  }
}





/*! \brief The method is used for setting a (double) value for the property according to the property name.

        \param propertyName  The unique name of the requested property.
        \param value         The value of the property to be set.
        \return              The method returns true if the value of the requested property was set.
*/

bool Message::setProperty(const char *propertyName,double value)
{
  FUNCTION_TRACE
  try
  {
    uint id = gribProperty.getPropertyId(propertyName);
    if (id == 0)
    {
      Fmi::Exception exception(BCP,"Unknown property name!");
      exception.addParameter("propertyName",propertyName);
    }

    return setProperty(id,value);
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("propertyName",propertyName);
    exception.addParameter("value",Fmi::to_string(value));
    throw exception;
  }
}





namespace
{
/*! \brief Fetches the property from the section if the property belongs to the section and the
    section exists. Returns false if the section cannot provide the property. */

template <class SectionPtr>
bool propertyOfSection(const SectionPtr& section,uint propertyId,uint firstProperty,uint lastProperty,Int64& value,bool& result)
{
  if (propertyId < firstProperty  ||  propertyId > lastProperty  ||  !section)
    return false;

  result = section->getProperty(propertyId,value);
  return true;
}
}  // namespace





/*! \brief The method is used for fetching a (Int64 ) value for the property according to the property id.

        \param propertyId  The (numeric) identifier of the requested property.
        \param value       The value of the requested property is returned in this parameter.
        \return            The method returns true if the value of the requested property was found.
*/

bool Message::getProperty(uint propertyId,Int64& value)
{
  FUNCTION_TRACE
  try
  {
    bool result = false;
    if (propertyOfSection(mIndicatorSection,propertyId,Property::IndicatorSection::FirstProperty,Property::IndicatorSection::LastProperty,value,result) ||
        propertyOfSection(mIdentificationSection,propertyId,Property::IdentificationSection::FirstProperty,Property::IdentificationSection::LastProperty,value,result) ||
        propertyOfSection(mLocalSection,propertyId,Property::LocalSection::FirstProperty,Property::LocalSection::LastProperty,value,result) ||
        propertyOfSection(mGridSection,propertyId,Property::GridSection::FirstProperty,Property::GridSection::LastProperty,value,result) ||
        propertyOfSection(mProductSection,propertyId,Property::ProductSection::FirstProperty,Property::ProductSection::LastProperty,value,result) ||
        propertyOfSection(mRepresentationSection,propertyId,Property::RepresentationSection::FirstProperty,Property::RepresentationSection::LastProperty,value,result) ||
        propertyOfSection(mBitmapSection,propertyId,Property::BitmapSection::FirstProperty,Property::BitmapSection::LastProperty,value,result) ||
        propertyOfSection(mDataSection,propertyId,Property::DataSection::FirstProperty,Property::DataSection::LastProperty,value,result))
      return result;

    return false;
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("propertyId",std::to_string(propertyId));
    exception.addParameter("value",std::to_string(value));
    throw exception;
  }
}





/*! \brief The method is used for fetching a (Int64) value for the property according to the property name.

        \param propertyName  The unique name of the requested property.
        \param value         The value of the requested property is returned in this parameter.
        \return              The method returns true if the value of the requested property was found.
*/

bool Message::getProperty(const char *propertyName,Int64& value)
{
  FUNCTION_TRACE
  try
  {
    uint id = gribProperty.getPropertyId(propertyName);
    if (id == 0)
    {
      Fmi::Exception exception(BCP,"Unknown property name!");
      exception.addParameter("propertyName",propertyName);
    }

    return getProperty(id,value);
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("propertyName",propertyName);
    exception.addParameter("value",std::to_string(value));
    throw exception;
  }
}





/*! \brief The method collects the properties of all sections into the given vector. */

void Message::getProperties(T::PropertySettingVec& properties)
{
  FUNCTION_TRACE
  try
  {
    if (mIndicatorSection)
      mIndicatorSection->getProperties(properties);

    if (mIdentificationSection)
      mIdentificationSection->getProperties(properties);

    if (mLocalSection)
      mLocalSection->getProperties(properties);

    if (mGridSection)
      mGridSection->getProperties(properties);

    if (mProductSection)
      mProductSection->getProperties(properties);

    if (mRepresentationSection)
      mRepresentationSection->getProperties(properties);

    if (mBitmapSection)
      mBitmapSection->getProperties(properties);

    if (mDataSection)
      mDataSection->getProperties(properties);
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    throw exception;
  }
}





/*! \brief The method can be used for collecting all attributeList details related
    to the current message.
*/

void Message::getAttributeList(const std::string& prefix,T::AttributeList& attributeList) const
{
  FUNCTION_TRACE
  try
  {
    std::string name = fmt::format("{}message[{:d}].gribParameterId",prefix.c_str(),mMessageIndex);
    attributeList.addAttribute(name,toString(getGribParameterId()));

    name = fmt::format("{}message[{:d}].gribParameterName",prefix.c_str(),mMessageIndex);
    attributeList.addAttribute(name,getGribParameterName());

    name = fmt::format("{}message[{:d}].fmiParameterId",prefix.c_str(),mMessageIndex);
    attributeList.addAttribute(name,toString(getFmiParameterId()));

    name = fmt::format("{}message[{:d}].fmiParameterLevelId",prefix.c_str(),mMessageIndex);
    attributeList.addAttribute(name,toString(getFmiParameterLevelId()));

    name = fmt::format("{}message[{:d}].fmiParameterName",prefix.c_str(),mMessageIndex);
    attributeList.addAttribute(name,getFmiParameterName());

    name = fmt::format("{}message[{:d}].fmiParameterUnits",prefix.c_str(),mMessageIndex);
    attributeList.addAttribute(name,getFmiParameterUnits());

    name = fmt::format("{}message[{:d}].newbaseParameterId",prefix.c_str(),mMessageIndex);
    attributeList.addAttribute(name,std::to_string(mNewbaseParameterId));

    name = fmt::format("{}message[{:d}].newbaseParameterName",prefix.c_str(),mMessageIndex);
    attributeList.addAttribute(name,getNewbaseParameterName());

    name = fmt::format("{}message[{:d}].parameterLevel",prefix.c_str(),mMessageIndex);
    attributeList.addAttribute(name,toString(getGridParameterLevel()));

    name = fmt::format("{}message[{:d}].parameterLevelId",prefix.c_str(),mMessageIndex);
    attributeList.addAttribute(name,toString(getGridParameterLevelId()));

    name = fmt::format("{}message[{:d}].foracastTime",prefix.c_str(),mMessageIndex);
    attributeList.addAttribute(name,getForecastTime());

    name = fmt::format("{}message[{:d}].referenceTime",prefix.c_str(),mMessageIndex);
    attributeList.addAttribute(name,getReferenceTime());

    name = fmt::format("{}message[{:d}].gridGeometryId",prefix.c_str(),mMessageIndex);
    attributeList.addAttribute(name,toString(getGridGeometryId()));

    name = fmt::format("{}message[{:d}].gridType",prefix.c_str(),mMessageIndex);
    attributeList.addAttribute(name,toString(getGridProjection()));

    name = fmt::format("{}message[{:d}].gridRows",prefix.c_str(),mMessageIndex);
    attributeList.addAttribute(name,toString(getGridRowCount()));

    name = fmt::format("{}message[{:d}].gridColumns",prefix.c_str(),mMessageIndex);
    attributeList.addAttribute(name,toString(getGridColumnCount()));

    name = fmt::format("{}message[{:d}].WKT",prefix.c_str(),mMessageIndex);
    attributeList.addAttribute(name,getWKT());

    name = fmt::format("{}message[{:d}].",prefix.c_str(),mMessageIndex);


    if (mIndicatorSection)
      mIndicatorSection->getAttributeList(name,attributeList);

    if (mIdentificationSection)
      mIdentificationSection->getAttributeList(name,attributeList);

    if (mLocalSection)
      mLocalSection->getAttributeList(name,attributeList);

    if (mGridSection)
      mGridSection->getAttributeList(name,attributeList);

    if (mProductSection)
      mProductSection->getAttributeList(name,attributeList);

    if (mRepresentationSection)
      mRepresentationSection->getAttributeList(name,attributeList);

    if (mBitmapSection)
      mBitmapSection->getAttributeList(name,attributeList);

    if (mDataSection)
      mDataSection->getAttributeList(name,attributeList);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the value of the named attribute. */

bool Message::getAttributeValue(const char *attributeName, std::string& attributeValue) const
{
  FUNCTION_TRACE
  try
  {
    if (mIndicatorSection)
    {
      if (mIndicatorSection->getAttributeValue(attributeName,attributeValue))
        return true;
    }

    if (mIdentificationSection)
    {
      if (mIdentificationSection->getAttributeValue(attributeName,attributeValue))
        return true;
    }

    if (mProductSection)
    {
      if (mProductSection->getAttributeValue(attributeName,attributeValue))
        return true;
    }

    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}



/*! \brief The method returns true if the named attribute has the given value. */

bool Message::hasAttributeValue(const char *attributeName, const char *attributeValue) const
{
  FUNCTION_TRACE
  try
  {
    if (mIndicatorSection)
    {
      if (mIndicatorSection->hasAttributeValue(attributeName,attributeValue))
        return true;
    }

    if (mIdentificationSection)
    {
      if (mIdentificationSection->hasAttributeValue(attributeName,attributeValue))
        return true;
    }

    if (mProductSection)
    {
      if (mProductSection->hasAttributeValue(attributeName,attributeValue))
        return true;
    }

    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}



/*! \brief The method returns the file type of the message (GRIB2). */

T::FileType Message::getMessageType() const
{
  return T::FileTypeValue::Grib2;
}





/*! \brief The method collects the file positions of all sections of the message. */

void Message::getSectionPositions(std::set<T::FilePosition>& positions)
{
  FUNCTION_TRACE
  try
  {
    if (mIndicatorSection)
      positions.insert(mIndicatorSection->getFilePosition());

    if (mIdentificationSection)
      positions.insert(mIdentificationSection->getFilePosition());

    if (mLocalSection)
      positions.insert(mLocalSection->getFilePosition());

    if (mGridSection)
      positions.insert(mGridSection->getFilePosition());

    if (mProductSection)
      positions.insert(mProductSection->getFilePosition());

    if (mRepresentationSection)
      positions.insert(mRepresentationSection->getFilePosition());

    if (mBitmapSection)
      positions.insert(mBitmapSection->getFilePosition());

    if (mDataSection)
      positions.insert(mDataSection->getFilePosition());
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief The method creates the IndicatorSection object if it does not exist. */

void Message::initIndicatorSection()
{
  FUNCTION_TRACE
  try
  {
    if (mIndicatorSection == nullptr)
    {
      auto *section = new IndicatorSection();
      section->setMessagePtr(this);
      mIndicatorSection.reset(section);
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method creates the IdentificationSection object if it does not exist. */

void Message::initIdentificationSection()
{
  FUNCTION_TRACE
  try
  {
    if (mIdentificationSection == nullptr)
    {
      auto *section = new IdentificationSection();
      section->setMessagePtr(this);
      mIdentificationSection.reset(section);
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method creates the LocalSection object if it does not exist. */

void Message::initLocalSection()
{
  FUNCTION_TRACE
  try
  {
    if (mLocalSection == nullptr)
    {
      auto *section = new LocalSection();
      section->setMessagePtr(this);
      mLocalSection.reset(section);
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method creates the GridSection object if it does not exist. */

void Message::initGridSection()
{
  FUNCTION_TRACE
  try
  {
    if (mGridSection == nullptr)
    {
      auto *section = new GridSection();
      section->setMessagePtr(this);
      mGridSection.reset(section);
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method creates the ProductSection object if it does not exist. */

void Message::initProductSection()
{
  FUNCTION_TRACE
  try
  {
    if (mProductSection == nullptr)
    {
      auto *section = new ProductSection();
      section->setMessagePtr(this);
      mProductSection.reset(section);
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method creates the RepresentationSection object if it does not exist. */

void Message::initRepresentationSection()
{
  FUNCTION_TRACE
  try
  {
    if (mRepresentationSection == nullptr)
    {
      auto *section = new RepresentationSection();
      section->setMessagePtr(this);
      mRepresentationSection.reset(section);
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method creates the BitmapSection object if it does not exist. */

void Message::initBitmapSection()
{
  FUNCTION_TRACE
  try
  {
    if (mBitmapSection == nullptr)
    {
      auto *section = new BitmapSection();
      section->setMessagePtr(this);
      mBitmapSection.reset(section);
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method creates the DataSection object if it does not exist. */

void Message::initDataSection()
{
  FUNCTION_TRACE
  try
  {
    if (mDataSection == nullptr)
    {
      auto *section = new DataSection();
      section->setMessagePtr(this);
      mDataSection.reset(section);
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method locks the message data pages in memory. */

void Message::lockData()
{
  FUNCTION_TRACE
  try
  {
    if (mDataLocked)
      return;

    auto *addr = getDataPtr();
    auto len = getDataSize();

    if (addr != nullptr &&  len > 0)
    {
      mlock(addr,len);
      mDataLocked = true;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief The method unlocks the message data pages from memory. */

void Message::unlockData()
{
  FUNCTION_TRACE
  try
  {
    if (!mDataLocked)
      return;

    auto *addr = getDataPtr();
    auto len = getDataSize();

    if (addr != nullptr &&  len > 0)
    {
      munlock(addr,len);
      mDataLocked = false;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief The method set the grid geometry identifier.

   This identifier can be used for identifying different geometries. Usually geometry identifiers are defined
   in a configuration file and when a grid file read the geometry is automatically identified. However, there might
   be cases that the geometry cannot be automatically identified (because it is not defined in the configuration file).
   It is also possible that we might want to use our own geometry identifiers and this method allows us to set it
   in place.

        \param geometryId  The grid geometry identifier.
*/

void Message::setGridGeometryId(T::GeometryId geometryId)
{
  FUNCTION_TRACE
  try
  {
    if (mGridSection == nullptr)
      throw Fmi::Exception(BCP,"The 'mGridSection' attribute points to nullptr!");

    mGridSection->setGridGeometryId(geometryId);

    mGeometryId = geometryId;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method is used for setting grid values. The basic assumption is that
    all necessary attributes/parameters (like dimensions, packing method, etc)
    are already initialized before calling this function.

        \param values  The vector of grid values.
*/

void Message::setGridValues(T::ParamValue_vec& values)
{
  FUNCTION_TRACE
  try
  {
    initRepresentationSection();

    uint size = values.size();

    uint cnt = size;
    for (uint t=0; t<size; t++)
    {
      if (values[t] == ParamValueMissing)
      {
        initBitmapSection();

        uint bmSize = size /  8 + 1;
        auto *bm = new uchar[bmSize];

        BitArrayWriter bmWriter(bm,size);
        for (uint a=0; a<size; a++)
        {
          if (values[a] == ParamValueMissing)
          {
            bmWriter.writeBit(false);
            cnt--;
          }
          else
          {
            bmWriter.writeBit(true);
          }
        }

        mBitmapSection->setBitmapData(bm,bmSize);
        mBitmapSection->setBitMapIndicator(0);
        t = size;
      }
    }

    initDataSection();

    mRepresentationSection->encodeValues(this,values);
    mRepresentationSection->setNumberOfValues(cnt);
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns the memory pointer to the message data. */

char* Message::getMemoryPtr() const
{
  try
  {
    if (mGridFilePtr == nullptr)
    {
      Fmi::Exception exception(BCP,"No pointer to the grid file!");
      throw exception;
    }

    if (mFileMemoryPtr)
      return mFileMemoryPtr + mFilePosition;
    return mGridFilePtr->getMemoryPtr() + mFilePosition;
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns true if the message has been read. */

bool Message::isRead()
{
  try
  {
    return mIsRead;
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method reads the message from its grid file using a memory reader. */

void Message::read()
{
  FUNCTION_TRACE
  try
  {
    if (mIsRead)
      return;

    if (mGridFilePtr == nullptr)
    {
      Fmi::Exception exception(BCP,"No pointer to the grid file!");
      throw exception;
    }

    long s = mGridFilePtr->getSize();
    auto *d = (uchar*)mGridFilePtr->getMemoryPtr();
    uchar *e = d + s;

    if (mFileMemoryPtr)
    {
      d = (uchar*)mFileMemoryPtr;
      e = d + mFilePosition + mMessageSize;
    }

    try
    {
      MemoryReader memoryReader(d,e);
      memoryReader.setReadPosition(mFilePosition);
      read(memoryReader);
    }
    catch (...)
    {
      Fmi::Exception exception(BCP,"Message read failed!",nullptr);
      throw exception;
    }
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Message read failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    exception.addParameter("Message start position",uint64_toHex(mFilePosition));
    exception.addParameter("Message size",Fmi::to_string(mMessageSize));
    throw exception;
  }
}





namespace
{
/*! \brief Reads a 32-bit big endian unsigned integer. */

std::uint64_t be32(const unsigned char* p)
{
  return (std::uint64_t(p[0]) << 24) | (std::uint64_t(p[1]) << 16) | (std::uint64_t(p[2]) << 8) | p[3];
}



/*! \brief Finds the enclosing GRIB2 message: the nearest indicator section before the
    read position whose total length covers it. Returns nullptr if not found. */

unsigned char* findEnclosingMessage(unsigned char* startPtr,unsigned char* readPtr)
{
  unsigned char* msgPtr = nullptr;
  for (unsigned char* p = readPtr - 16; p >= startPtr; --p)
  {
    if (p[0] == 'G' && p[1] == 'R' && p[2] == 'I' && p[3] == 'B' && p[7] == 2)
    {
      std::uint64_t totalLength = 0;
      for (int i = 8; i < 16; i++)
        totalLength = (totalLength << 8) | p[i];
      // Compare lengths, not pointers: a crafted length would overflow the pointer
      if (totalLength > static_cast<std::uint64_t>(readPtr - p))
        msgPtr = p;
      break;
    }
    if (p == startPtr)
      break;
  }

  return msgPtr;
}



/*! \brief The sections inherited by a repeated field. */

struct InheritedSectionPointers
{
  unsigned char* identificationPtr = nullptr;
  unsigned char* localPtr = nullptr;
  unsigned char* gridPtr = nullptr;
  unsigned char* bitmapPtr = nullptr;
};



/*! \brief Walks the section headers of the message up to the read position. Returns false if
    the read position is not at a section boundary of the message. */

bool findSectionPointers(unsigned char* msgPtr,unsigned char* readPtr,unsigned char* endPtr,InheritedSectionPointers& ptrs)
{
  unsigned char* p = msgPtr + 16;
  while (p < readPtr)
  {
    if (p + 6 > endPtr)
      return false;
    const auto len = be32(p);
    const auto num = p[4];
    if (len < 5)
      return false;
    if (num == Message::SectionNumber::identification_section)
      ptrs.identificationPtr = p;
    else if (num == Message::SectionNumber::local_section)
      ptrs.localPtr = p;
    else if (num == Message::SectionNumber::grid_section)
      ptrs.gridPtr = p;
    else if (num == Message::SectionNumber::bitmap_section && p[5] == 0)
      ptrs.bitmapPtr = p;  // bitmap indicator 0 = a bitmap follows
    if (len > static_cast<std::uint64_t>(endPtr - p))
      return false;
    p += len;
  }

  // The read position must be at a section boundary of the message
  if (p != readPtr || ptrs.gridPtr == nullptr || ptrs.identificationPtr == nullptr)
    return false;

  return true;
}



/*! \brief Creates the section, attaches it to the message and reads it from the given position. */

template <class SectionType,class SectionPtr>
void readSectionAt(Message *message,MemoryReader& memoryReader,unsigned char* ptr,SectionPtr& sectionPtr)
{
  memoryReader.setReadPtr(ptr);
  auto* section = new SectionType();
  section->setMessagePtr(message);
  sectionPtr.reset(section);
  section->read(memoryReader);
}



/*! \brief Creates the section, attaches it to the message and reads it at the current position. */

template <class SectionType,class SectionPtr>
void readSectionHere(Message *message,MemoryReader& memoryReader,SectionPtr& sectionPtr)
{
  auto *section = new SectionType();
  section->setMessagePtr(message);
  sectionPtr.reset(section);
  section->read(memoryReader);
}



/*! \brief Reads the section at the current position and moves the read position to the end of
    the section as defined by the section length. */

template <class SectionType,class SectionPtr>
void readSectionWithLength(Message *message,MemoryReader& memoryReader,SectionPtr& sectionPtr)
{
  auto *section = new SectionType();
  section->setMessagePtr(message);
  sectionPtr.reset(section);
  auto p1 = memoryReader.getReadPosition();
  section->read(memoryReader);
  auto p2 = memoryReader.getReadPosition();
  auto len = section->getSectionLength();

  if (len > 0  &&  (p1+len) != p2)
    memoryReader.setReadPosition(p1+len);
}



/*! \brief Searches the start of the message and reads its indicator section. Returns false if
    the message start is not found. */

template <class SectionPtr>
bool readMessageStart(Message *message,MemoryReader& memoryReader,SectionPtr& indicatorSection)
{
  int spos = memoryReader.search_string("GRIB");
  if (spos < 0)
    return false;

  memoryReader.setReadPosition(memoryReader.getReadPosition()+spos);
  readSectionHere<IndicatorSection>(message,memoryReader,indicatorSection);
  return true;
}



/*! \brief Checks that the message defines the sections 4-7. */

template <class ProductPtr,class RepresentationPtr,class BitmapPtr,class DataPtr>
void checkRequiredSections(const ProductPtr& productSection,const RepresentationPtr& representationSection,const BitmapPtr& bitmapSection,const DataPtr& dataSection)
{
  if (!productSection)
    throw Fmi::Exception(BCP,"The product section is missing!");

  if (!representationSection)
    throw Fmi::Exception(BCP,"The representation section is missing!");

  if (!bitmapSection)
    throw Fmi::Exception(BCP,"The bitmap section is missing!");

  if (!dataSection)
    throw Fmi::Exception(BCP,"The data section is missing!");
}



/*! \brief Creates the section of the given section number and reads it. */

template <class IdentificationPtr,class LocalPtr,class GridPtr,class ProductPtr,class RepresentationPtr,class BitmapPtr,class DataPtr>
void readNumberedSection(Message *message,MemoryReader& memoryReader,std::uint8_t idx,IdentificationPtr& identificationSection,LocalPtr& localSection,GridPtr& gridSection,ProductPtr& productSection,RepresentationPtr& representationSection,BitmapPtr& bitmapSection,DataPtr& dataSection)
{
  UInt64 rPos = memoryReader.getGlobalReadPosition();

  try
  {
    // Create the corresponding section from the pointer & advance the pointer to next section

    switch (idx)
    {
      case Message::SectionNumber::identification_section:
        readSectionWithLength<IdentificationSection>(message,memoryReader,identificationSection);
        break;

      case Message::SectionNumber::local_section:
        readSectionWithLength<LocalSection>(message,memoryReader,localSection);
        break;

      case Message::SectionNumber::grid_section:
        readSectionWithLength<GridSection>(message,memoryReader,gridSection);
        break;

      case Message::SectionNumber::product_section:
        readSectionWithLength<ProductSection>(message,memoryReader,productSection);
        break;

      case Message::SectionNumber::representation_section:
        readSectionHere<RepresentationSection>(message,memoryReader,representationSection);
        break;

      case Message::SectionNumber::bitmap_section:
        readSectionWithLength<BitmapSection>(message,memoryReader,bitmapSection);
        break;

      case Message::SectionNumber::data_section:
        readSectionWithLength<DataSection>(message,memoryReader,dataSection);
        break;

      default:
      {
        Fmi::Exception exception(BCP,"Invalid GRIB section number '" + Fmi::to_string(static_cast<int>(idx)) + "'!");
        exception.addParameter("Read position",uint64_toHex(memoryReader.getGlobalReadPosition()+4));
        throw exception;
       }
    }
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Section creation failed!",nullptr);
    exception.addParameter("Section number",Fmi::to_string(static_cast<int>(idx)));
    exception.addParameter("Section start position",uint64_toHex(rPos));
    throw exception;
  }
}



/*! \brief Reads the values of the grid points directly from the section by their value indexes. */

template <class SectionType>
void getGridValuesByIndex(const Message& message,const SectionType& section,GRID::GridFile *gridFile,std::vector<T::Point>& gridPoints,uint rowCount,uint columnCount,T::ParamValue_vec& values)
{
  T::ParamValue value = 0;
  uint sz = gridPoints.size();
  for (uint t=0; t<sz; t++)
  {
    if (gridPoints[t].y() >= (int)rowCount || (gridPoints[t].x() >= (int)columnCount &&  !message.isGridGlobal()))
    {
      values.push_back(ParamValueMissing);
      continue;
    }

    uint idx = gridPoints[t].y() * columnCount + (gridPoints[t].x() % columnCount);

    if (section.getValueByIndex(idx,value))
    {
      values.push_back(value);

      if (gridFile->hasMemoryMapperError())
      {
        Fmi::Exception exception(BCP,"Memory mapper has set fail flag for the current file!",nullptr);
        exception.addParameter("Filename",gridFile->getFileName());
        throw exception;
      }
    }
    else
    {
      values.push_back(message.getGridValueByGridPoint(gridPoints[t].x(),gridPoints[t].y()));
    }
  }
}



/*! \brief Tries to find the values of the grid points from the decompression cache. */

bool getCachedGridValues(uint cacheKey,std::vector<T::Point>& gridPoints,uint columnCount,T::ParamValue_vec& values)
{
  std::vector<uint> indexList;
  indexList.reserve(gridPoints.size());

  uint sz = gridPoints.size();
  for (uint t=0; t<sz; t++)
  {
    uint idx = gridPoints[t].y() * columnCount + (gridPoints[t].x() % columnCount);
    indexList.push_back(idx);
  }

  return GRID::valueCache.getValuesByIndexList(cacheKey,indexList,values);
}



/*! \brief Picks the values of the grid points from the grid value vector. */

void getGridValuesFromVector(const Message& message,const T::ParamValue_vec& gridValues,std::vector<T::Point>& gridPoints,uint rowCount,uint columnCount,T::ParamValue_vec& values)
{
  uint vsz = gridValues.size();
  uint sz = gridPoints.size();

  for (uint t=0; t<sz; t++)
  {
    if (gridPoints[t].y() >= (int)rowCount || (gridPoints[t].x() >= (int)columnCount &&  !message.isGridGlobal()))
    {
      values.push_back(ParamValueMissing);
      continue;
    }

    uint idx = gridPoints[t].y() * columnCount + (gridPoints[t].x() % columnCount);
    if (idx < vsz)
      values.push_back(gridValues[idx]);
    else
      values.push_back(ParamValueMissing);
  }
}
}  // namespace





/*! \brief Read the sections a repeated field inherits from the earlier fields of its message.

    The read position must be at the first section of a field which repeats
    sections 2-7, 3-7 or 4-7 of a GRIB2 message. The method finds the start of
    the enclosing message, walks the section headers of the earlier fields and
    reads the latest indicator, identification, local and grid sections, and the
    latest bitmap section which defines a bitmap (a repeated field may refer to
    it with bitmap indicator 254). The read position is restored.

        \param memoryReader  This object controls the access to the memory mapped file.
        \return              True if the position is inside a GRIB2 message at a section
                             boundary, false otherwise (nothing is read).
*/

bool Message::readInheritedSections(MemoryReader& memoryReader)
{
  FUNCTION_TRACE
  try
  {
    unsigned char* startPtr = memoryReader.getStartPtr();
    unsigned char* readPtr = memoryReader.getReadPtr();
    unsigned char* endPtr = memoryReader.getEndPtr();

    if (readPtr + 5 > endPtr || readPtr < startPtr + 16)
      return false;

    // Only sections 2-4 can start a repeated field
    const auto first = readPtr[4];
    if (first < SectionNumber::local_section || first > SectionNumber::product_section)
      return false;

    // Find the enclosing GRIB2 message: the nearest indicator section before the
    // read position whose total length covers it.
    unsigned char* msgPtr = findEnclosingMessage(startPtr,readPtr);

    if (msgPtr == nullptr)
      return false;

    // Walk the section headers up to the read position
    InheritedSectionPointers ptrs;
    if (!findSectionPointers(msgPtr,readPtr,endPtr,ptrs))
      return false;

    const auto readPos = memoryReader.getReadPosition();

    readSectionAt<IndicatorSection>(this,memoryReader,msgPtr,mIndicatorSection);

    readSectionAt<IdentificationSection>(this,memoryReader,ptrs.identificationPtr,mIdentificationSection);

    // A repeated field starting with section 2 or 3 has its own local and grid sections
    if (ptrs.localPtr != nullptr && first > SectionNumber::local_section)
      readSectionAt<LocalSection>(this,memoryReader,ptrs.localPtr,mLocalSection);

    if (first > SectionNumber::grid_section)
      readSectionAt<GridSection>(this,memoryReader,ptrs.gridPtr,mGridSection);

    if (ptrs.bitmapPtr != nullptr)
    {
      memoryReader.setReadPtr(ptrs.bitmapPtr);
      auto* section = new BitmapSection();
      section->setMessagePtr(this);
      BitmapSect_sptr bitmap(section);
      section->read(memoryReader);

      // The bitmap section of the field itself has not been read yet. Message::read()
      // drops this bitmap if the field does not refer to it.
      mPreviousBitmapSection = bitmap;
    }

    memoryReader.setReadPosition(readPos);
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method reads and initializes all data related to the current message object.

        \param memoryReader  This object controls the access to the memory mapped file.
*/

void Message::read(MemoryReader& memoryReader)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    if (mIsRead)
      return;

    mFilePosition = memoryReader.getGlobalReadPosition();

    // Index of the section processed last (=none)
    std::uint8_t last_idx = 0U;
    bool begin = false;

    // A GRIB2 message may contain several fields, each repeating sections 2-7,
    // 3-7 or 4-7 of the message. A field which does not start with the
    // indicator section is such a repetition: it inherits the missing sections
    // from the fields before it, and its own sections are read from here on.
    if (!memoryReader.peek_string("GRIB") && readInheritedSections(memoryReader))
      begin = true;

    while (true)
    {
      auto prevPos = memoryReader.getReadPosition();
      if ((memoryReader.getReadPtr()+4) > memoryReader.getEndPtr())
      {
        // std::cout << CODE_LOCATION << ": Memory area end reached!\n";
        break;
      }

      if (!begin)
      {
        begin = readMessageStart(this,memoryReader,mIndicatorSection);
      }
      else if (memoryReader.peek_string("7777"))
      {
        break;
      }
      else
      {
        std::uint8_t idx = memoryReader.getByte(memoryReader.getReadPosition() + 4);

        // A message ends if an earlier section is encountered
        if (idx < last_idx)
          break;

        if (idx == last_idx)
          throw Fmi::Exception(BCP,"Cannot repeat the same section twice (message '" + Fmi::to_string(mMessageIndex) + "')!");

        // Update for the next iteration
        last_idx = idx;

        readNumberedSection(this,memoryReader,idx,mIdentificationSection,mLocalSection,mGridSection,mProductSection,mRepresentationSection,mBitmapSection,mDataSection);
      }

      if (prevPos == memoryReader.getReadPosition())
      {
        // No data read in this cycle. Ending the loop
        break;
      }

    }

    // All messages must define sections 4-7

    checkRequiredSections(mProductSection,mRepresentationSection,mBitmapSection,mDataSection);

    // The bitmap of an earlier field is needed only if the bitmap indicator is 254
    if (!refersToPreviousBitmap())
      mPreviousBitmapSection.reset();

    if (mMessageSize == 0)
      mMessageSize = (memoryReader.getGlobalReadPosition() - mFilePosition);

    if (mIdentificationSection != nullptr &&  mProductSection != nullptr  &&  mForecastTimeT == 0)
    {
      std::string fTime = mProductSection->getForecastTime(mIdentificationSection->getReferenceTime());
      mForecastTimeT = utcTimeToTimeT(fTime);
    }

    mIsRead = true;
    mRowCount = getGridRowCount();
    mColumnCount = getGridColumnCount();
    setGridGeometryId(mGeometryId);
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Message read failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    exception.addParameter("Message size",Fmi::to_string(mMessageSize));
    exception.addParameter("MessageReader read position",uint64_toHex(memoryReader.getReadPosition()));
    throw exception;
  }
}





/*! \brief The method writes all data related to the current object into the data stream.

        \param dataWriter  The data stream object.
*/

void Message::write(DataWriter& dataWriter)
{
  FUNCTION_TRACE
  try
  {
    if (mIndicatorSection)
      mIndicatorSection->write(dataWriter);

    if (mIdentificationSection)
      mIdentificationSection->write(dataWriter);

    if (mLocalSection)
      mLocalSection->write(dataWriter);

    if (mGridSection)
      mGridSection->write(dataWriter);

    if (mProductSection)
      mProductSection->write(dataWriter);

    if (mRepresentationSection)
      mRepresentationSection->write(dataWriter);

    if (mBitmapSection)
      mBitmapSection->write(dataWriter);

    if (mDataSection)
      mDataSection->write(dataWriter);

    dataWriter.write_nTimes('7',4);

    if (mIndicatorSection)
    {
      // ### Updating indicator section

      UInt64 fpos1 = mIndicatorSection->getFilePosition();
      UInt64 fpos2 = dataWriter.getWritePosition();
      mIndicatorSection->setTotalLength(fpos2-fpos1);
      dataWriter.setWritePosition(fpos1);
      mIndicatorSection->write(dataWriter);
      dataWriter.setWritePosition(fpos2);
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the GRIB 2 centre identifier.

        \return   The GRIB 2 centre identifier.
*/

uint Message::getGribCentre() const
{
  FUNCTION_TRACE
  try
  {
    if (mIdentificationSection)
    {
      auto centre = mIdentificationSection->getCentre();
      if (centre)
        return *centre;
    }

    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the GRIB version number.

        \return   The GRIB version number.
*/

uint Message::getGribVersion() const
{
  FUNCTION_TRACE
  try
  {
    return 2;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the GRIB 2 sub-centre identifier.

        \return   The GRIB 2 sub-centre identifier.
*/

uint Message::getGribSubCentre() const
{
  FUNCTION_TRACE
  try
  {
    if (mIdentificationSection)
    {
      auto centre = mIdentificationSection->getSubCentre();
      if (centre)
        return *centre;
    }

    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the GRIB 2 generating process identifier.

        \return   The GRIB 2 generating process identifier.
*/

uint Message::getGribGeneratingProcessIdentifier() const
{
  FUNCTION_TRACE
  try
  {
    if (mProductSection)
      return *mProductSection->getGeneratingProcessIdentifier();

    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the GRIB 2 table identifier.

        \return   The GRIB 2 table identifier.
*/

uint Message::getGribTableVersion() const
{
  FUNCTION_TRACE
  try
  {
    if (mIdentificationSection)
      return *mIdentificationSection->getTablesVersion();

    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method return the version number of the used GRIB tables. */

std::uint8_t Message::getTablesVersion() const
{
  FUNCTION_TRACE
  try
  {
    std::uint8_t tablesVersion = 0;
    if (mIdentificationSection)
      tablesVersion = *mIdentificationSection->getTablesVersion();

    return tablesVersion;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method completes the message structure by using the previous message. */

void Message::copyMissingSections(const Message &other)
{
  FUNCTION_TRACE
  try
  {
    if (!mIndicatorSection)
      mIndicatorSection = other.mIndicatorSection;

    if (!mIdentificationSection)
      mIdentificationSection = other.mIdentificationSection;

    if (!mLocalSection)
      mLocalSection = other.mLocalSection;

    if (!mGridSection)
      mGridSection = other.mGridSection;

    if (other.mPreviousBitmapSection)
    {
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method tries to find an unique parameterId for the grid content. */

void Message::initParameterInfo()
{
  FUNCTION_TRACE
  try
  {
    if (mFmiParameterId != 0)
    {
      // We have fmi-id, which means that we can use parameter mappings;

      Identification::Grib2ParameterDef def;
      if (Identification::gridDef.getGrib2ParameterDefByFmiId(mFmiParameterId,def))
        mGribParameterId = def.mGribParameterId;
    }

    if (mGribParameterId == 0)
      mGribParameterId = Identification::gridDef.getGribParameterId(*this);

    if (mGribParameterId != 0)
    {
      Identification::GribParameterDef def;
      if (Identification::gridDef.getGribParameterDefById(mGribParameterId,def))
      {
        mGribParameterName = stringFactory.create(def.mParameterName);
        mGribParameterUnits  = stringFactory.create(def.mParameterUnits);
      }

      if (mFmiParameterId == 0)
      {
        Identification::FmiParameterDef def;
        if (Identification::gridDef.getFmiParameterDefByGribId(mGribParameterId,def))
        {
          mFmiParameterId = def.mFmiParameterId;
        }
      }
    }

    if (mFmiParameterId != 0)
    {
      Identification::FmiParameterDef def;
      if (Identification::gridDef.getFmiParameterDefById(mFmiParameterId,def))
      {
        mFmiParameterName = stringFactory.create(def.mParameterName);
        mFmiParameterUnits = stringFactory.create(def.mParameterUnits);
        mDefaultInterpolationMethod = def.mAreaInterpolationMethod;
      }
      mFmiParameterLevelId = Identification::gridDef.getFmiLevelId(*this);

      mNewbaseParameterId = Identification::gridDef.getNewbaseParameterId(*this);
      mNewbaseParameterName = stringFactory.create(Identification::gridDef.getNewbaseParameterName(*this));

      mNetCdfParameterName = stringFactory.create(Identification::gridDef.getNetCdfParameterName(*this));
    }

    if (getGridGeometryId() == 0)
    {
      int geometryId = Identification::gridDef.getGrib2GeometryId(*this);
      if (geometryId != 0)
      {
        setGridGeometryId(geometryId);
      }
      else
      {
        std::cout << "\n** GRIB2 Geometry not configured : " << mGridFilePtr->getFileName() << "\n";
        std::cout << "** Add the following line into the geometry definition file (=> fill id,name and description fields) :\n\n";
        std::cout << getGridGeometryLine() << "\n\n";
          //Fmi::Exception exception(BCP,"Geometry not found");
          //throw exception;
      }
    }
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method sets the shared pointer of the BitmapSection object.

        \param bitmapSection  The shared pointer of the section object.
*/

void Message::setBitmapSection(BitmapSect_sptr bitmapSection)
{
  FUNCTION_TRACE
  try
  {
    mBitmapSection = std::move(bitmapSection);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method sets the pointer of the BitmapSection object.

        \param bitmapSection  The pointer of the section object.
*/

void Message::setBitmapSection(BitmapSection *bitmapSection)
{
  FUNCTION_TRACE
  try
  {
    if (bitmapSection == nullptr)
      throw Fmi::Exception(BCP,"The 'bitmapSection' parameter points to nullptr!");

    bitmapSection->setMessagePtr(this);
    mBitmapSection.reset(bitmapSection);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method sets the shared pointer of the IdentificationSection object.

        \param identificationSection   The shared pointer of the section object.
*/

void Message::setIdentificationSection(IdentifSect_sptr identificationSection)
{
  FUNCTION_TRACE
  try
  {
    mIdentificationSection = std::move(identificationSection);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method sets the pointer of the IdentificationSection object.

        \param identificationSection   The pointer of the section object.
*/

void Message::setIdentificationSection(IdentificationSection *identificationSection)
{
  FUNCTION_TRACE
  try
  {
    if (identificationSection == nullptr)
      throw Fmi::Exception(BCP,"The 'identificationSection' parameter points to nullptr!");

    identificationSection->setMessagePtr(this);
    mIdentificationSection.reset(identificationSection);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method sets the shared pointer of the GridSection object.

        \param gridSection   The shared pointer of the section object.
*/

void Message::setGridSection(GridSect_sptr gridSection)
{
  FUNCTION_TRACE
  try
  {
    mGridSection = std::move(gridSection);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method sets the pointer of the GridSection object.

        \param gridSection   The pointer of the section object.
*/

void Message::setGridSection(GridSection *gridSection)
{
  FUNCTION_TRACE
  try
  {
    if (gridSection == nullptr)
      throw Fmi::Exception(BCP,"The 'bitmapSection' parameter points to nullptr!");

    gridSection->setMessagePtr(this);
    mGridSection.reset(gridSection);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method sets the shared pointer of the RepresentationSection object.

        \param representationSection   The shared pointer of the section object.
*/

void Message::setRepresentationSection(RepresentSect_sptr representationSection)
{
  FUNCTION_TRACE
  try
  {
    mRepresentationSection = std::move(representationSection);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method sets the pointer of the RepresentationSection object.

        \param representationSection   The pointer of the section object.
*/

void Message::setRepresentationSection(RepresentationSection *representationSection)
{
  FUNCTION_TRACE
  try
  {
    if (representationSection == nullptr)
      throw Fmi::Exception(BCP,"The 'representationSection' parameter points to nullptr!");

    representationSection->setMessagePtr(this);
    mRepresentationSection.reset(representationSection);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method sets the shared pointer of the IndicatorSection object.

        \param indicatorSection   The shared pointer of the section object.
*/

void Message::setIndicatorSection(IndicatorSect_sptr indicatorSection)
{
  FUNCTION_TRACE
  try
  {
    mIndicatorSection = std::move(indicatorSection);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method sets the pointer of the IndicatorSection object.

        \param indicatorSection   The pointer of the section object.
*/

void Message::setIndicatorSection(IndicatorSection *indicatorSection)
{
  FUNCTION_TRACE
  try
  {
    if (indicatorSection == nullptr)
      throw Fmi::Exception(BCP,"The 'indicatorSection' parameter points to nullptr!");

    indicatorSection->setMessagePtr(this);
    mIndicatorSection.reset(indicatorSection);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method sets the shared pointer of the LocalSection object.

        \param localSection   The shared pointer of the section object.
*/

void Message::setLocalSection(LocalSect_sptr localSection)
{
  FUNCTION_TRACE
  try
  {
    mLocalSection = std::move(localSection);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method sets the pointer of the LocalSection object.

        \param localSection   The pointer of the section object.
*/

void Message::setLocalSection(LocalSection *localSection)
{
  FUNCTION_TRACE
  try
  {
    if (localSection == nullptr)
      throw Fmi::Exception(BCP,"The 'localSection' parameter points to nullptr!");

    localSection->setMessagePtr(this);
    mLocalSection.reset(localSection);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method sets the shared pointer of the ProductSection object.

        \param productSection   The shared pointer of the section object.
*/

void Message::setProductSection(ProductSect_sptr productSection)
{
  FUNCTION_TRACE
  try
  {
    mProductSection = std::move(productSection);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method sets the pointer of the ProductSection object.

        \param productSection   The pointer of the section object.
*/

void Message::setProductSection(ProductSection *productSection)
{
  FUNCTION_TRACE
  try
  {
    if (productSection == nullptr)
      throw Fmi::Exception(BCP,"The 'productSection' parameter points to nullptr!");

    productSection->setMessagePtr(this);
    mProductSection.reset(productSection);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method sets the shared pointer of the DataSection object.

        \param dataSection   The shared pointer of the section object.
*/

void Message::setDataSection(DataSect_sptr dataSection)
{
  FUNCTION_TRACE
  try
  {
    mDataSection = std::move(dataSection);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method sets the pointer of the DataSection object.

        \param dataSection   The pointer of the section object.
*/

void Message::setDataSection(DataSection *dataSection)
{
  FUNCTION_TRACE
  try
  {
    if (dataSection == nullptr)
      throw Fmi::Exception(BCP,"The 'dataSection' parameter points to nullptr!");

    dataSection->setMessagePtr(this);
    mDataSection.reset(dataSection);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Set the previous bitmap section to be used instead if necessary.

        \param previousBitmapSection   The shared pointer of the section object.
 */

void Message::setPreviousBitmapSection(BitmapSect_sptr previousBitmapSection)
{
  FUNCTION_TRACE
  try
  {
    if (refersToPreviousBitmap()  &&  previousBitmapSection)
      mPreviousBitmapSection = std::move(previousBitmapSection);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns 'true' if the bitmap section refers to the bitmap of an
    earlier field of the same GRIB message (bitmap indicator 254). */

bool Message::refersToPreviousBitmap() const
{
  try
  {
    const int refers_to_earlier_bitmap = 254;

    if (!mBitmapSection)
      return false;

    auto indicator = mBitmapSection->getBitMapIndicator();
    return (!missing(indicator)  &&  *indicator == refers_to_earlier_bitmap);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





 /*! \brief The method returns 'true' if all sections are defined. */

bool Message::hasRequiredSections() const
{
  FUNCTION_TRACE
  try
  {
    // Note: LocalSection can be missing

    return (!!mIndicatorSection && !!mIdentificationSection && !!mGridSection && !!mProductSection && !!mRepresentationSection &&
            !!mBitmapSection && !!mDataSection);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the grid hash value.

        \return   The grid hash value.
*/

T::Hash Message::getGridHash() const
{
  FUNCTION_TRACE
  try
  {
    if (mGridSection != nullptr)
      return mGridSection->getGridHash();

    return 0;
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns the grid geometry identifier.

        \return   The grid geometry identifier.
*/

T::GeometryId Message::getGridGeometryId() const
{
  FUNCTION_TRACE
  try
  {
    if (mGridSection != nullptr)
    {
      T::GeometryId gid = mGridSection->getGridGeometryId();
      if (gid != 0)
        return gid;
    }

    return mGeometryId;
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns the average width and height of a grid cell in metric units. */

void Message::getGridCellAverageSize(double& width,double& height) const
{
  FUNCTION_TRACE
  try
  {
    width = 0;
    height = 0;
    if (mGridSection != nullptr)
      mGridSection->getGridCellAverageSize(width,height);
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns the grid cell size in metric units. */

bool Message::getGridMetricCellSize(double& width,double& height) const
{
  FUNCTION_TRACE
  try
  {
    if (mGridSection != nullptr)
      return mGridSection->getGridMetricCellSize(width,height);

    return false;
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns the total grid size in metric units. */

bool Message::getGridMetricSize(double& width,double& height) const
{
  FUNCTION_TRACE
  try
  {
    if (mGridSection != nullptr)
      return mGridSection->getGridMetricSize(width,height);

    return false;
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns the grid corner coordinates in metric projection. */

bool Message::getGridMetricArea(T::Coordinate& topLeft,T::Coordinate& topRight,T::Coordinate& bottomLeft,T::Coordinate& bottomRight)
{
  FUNCTION_TRACE
  try
  {
    if (mGridSection != nullptr)
      return mGridSection->getGridMetricArea(topLeft,topRight,bottomLeft,bottomRight);

    return false;
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns the grid corner coordinates in latlon. */

bool Message::getGridLatLonArea(T::Coordinate& topLeft,T::Coordinate& topRight,T::Coordinate& bottomLeft,T::Coordinate& bottomRight)
{
  FUNCTION_TRACE
  try
  {
    if (mGridSection != nullptr)
      return mGridSection->getGridLatLonArea(topLeft,topRight,bottomLeft,bottomRight);

    return false;
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}




/*! \brief The method returns the grid geometry string. This string can be used for comparing
    geometries in different grid files. For example, is is possible that a GRIB 1 message has
    the same geometry string as a GRIB 2 message, which means that they have same geometries.
    This comparison is more reliable than the hash comparison.

        \return   The grid geometry string.
*/

std::string Message::getGridGeometryString() const
{
  FUNCTION_TRACE
  try
  {
    if (mGridSection != nullptr)
      return mGridSection->getGridGeometryString();

    std::string str;
    return str;
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns the grid dimensions (i.e. the width and the height).
    Notice that the grid might be irregular. For example, the number of rows might
    be specified while the number of columns is missing. This usually means that each
    row might have different number of columns. In this case we can find out the grid
    dimensions by using the "getGridRowCount()" and "getGridColumnCount()"
    methods.

        \return   The grid dimensions.
*/

T::Dimensions Message::getGridDimensions() const
{
  FUNCTION_TRACE
  try
  {
    if (mGridSection == nullptr)
      throw Fmi::Exception(BCP,"The 'mGridSection' attribute points to nullptr!");

    return mGridSection->getGridDimensions();
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns the grid latlon coordinates in the given grid point (= integer coordinates).

        \param grid_i  The grid i-coordinate.
        \param grid_j  The grid j-coordinate.
        \param lat     The latitude value is returned in this parameter.
        \param lon     The longitude value is returned in this parameter.
        \return        The method return true if the latlon values were successfully returned.
*/

bool Message::getGridLatLonCoordinatesByGridPoint(uint grid_i,uint grid_j,double& lat,double& lon) const
{
  FUNCTION_TRACE
  try
  {
    if (mGridSection == nullptr)
      throw Fmi::Exception(BCP,"The 'mGridSection' attribute points to nullptr!");

    return mGridSection->getGridLatLonCoordinatesByGridPoint(grid_i,grid_j,lat,lon);
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns the grid latlon coordinates of the given grid points (= integer coordinates).

        \param gridPoints   The grid points (i,j).
        \param coordinates  The latlon coordinates (x = longitude, y = latitude) are returned in this parameter.
        \param found        The method sets 'true' for each point whose coordinates were returned.
*/

void Message::getGridLatLonCoordinatesByGridPointList(std::vector<T::Point>& gridPoints,T::Coordinate_vec& coordinates,std::vector<bool>& found) const
{
  FUNCTION_TRACE
  try
  {
    if (mGridSection == nullptr)
      throw Fmi::Exception(BCP,"The 'mGridSection' attribute points to nullptr!");

    mGridSection->getGridLatLonCoordinatesByGridPointList(gridPoints,coordinates,found);
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns the grid latlon coordinates in the given grid position (= double coordinates).

        \param grid_i  The grid i-coordinate.
        \param grid_j  The grid j-coordinate.
        \param lat     The latitude value is returned in this parameter.
        \param lon     The longitude value is returned in this parameter.
        \return        The method return true if the latlon values were successfully returned.
*/

bool Message::getGridLatLonCoordinatesByGridPosition(double grid_i,double grid_j,double& lat,double& lon) const
{
  FUNCTION_TRACE
  try
  {
    if (mGridSection == nullptr)
      throw Fmi::Exception(BCP,"The 'mGridSection' attribute points to nullptr!");

    return mGridSection->getGridLatLonCoordinatesByGridPosition(grid_i,grid_j,lat,lon);
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns the grid latlon coordinates according the grid original (projection) coordinates.

        \param x       The x-coordinate in the original projection.
        \param y       The y-coordinate in the original projection.
        \param lat     The latitude value is returned in this parameter.
        \param lon     The longitude value is returned in this parameter.
        \return        The method return true if the latlon values were successfully returned.
*/

bool Message::getGridLatLonCoordinatesByOriginalCoordinates(double x,double y,double& lat,double& lon) const
{
  FUNCTION_TRACE
  try
  {
    if (mGridSection == nullptr)
      throw Fmi::Exception(BCP,"The 'mGridSection' attribute points to nullptr!");

    return mGridSection->getGridLatLonCoordinatesByOriginalCoordinates(x,y,lat,lon);
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns the grid original (projection) coordinates in the given grid point (= integer coordinates).

        \param grid_i  The grid i-coordinate.
        \param grid_j  The grid j-coordinate.
        \param x       The x-coordinate in the original projection is returned in this parameter.
        \param y       The y-coordinate in the original projection is returned in this parameter.
        \return        The method return true if the original coordinates were successfully returned.
*/

bool Message::getGridOriginalCoordinatesByGridPoint(uint grid_i,uint grid_j,double& x,double& y) const
{
  FUNCTION_TRACE
  try
  {
    if (mGridSection == nullptr)
      throw Fmi::Exception(BCP,"The 'mGridSection' attribute points to nullptr!");

    return mGridSection->getGridOriginalCoordinatesByGridPoint(grid_i,grid_j,x,y);
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns the grid original (projection) coordinates in the given grid position (= double coordinates).

        \param grid_i  The grid i-coordinate.
        \param grid_j  The grid j-coordinate.
        \param x       The x-coordinate in the original projection is returned in this parameter.
        \param y       The y-coordinate in the original projection is returned in this parameter.
        \return        The method return true if the original coordinates were successfully returned.
*/

bool Message::getGridOriginalCoordinatesByGridPosition(double grid_i,double grid_j,double& x,double& y) const
{
  FUNCTION_TRACE
  try
  {
    if (mGridSection == nullptr)
      throw Fmi::Exception(BCP,"The 'mGridSection' attribute points to nullptr!");

    return mGridSection->getGridOriginalCoordinatesByGridPosition(grid_i,grid_j,x,y);
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns all grid coordinates as a coordinate vector.
    Notice that if the grid layout is "irregular" (i.e. its row lengths vary) then
    grid width is the same as the length of the longest grid row. I.e. the coordinates
    are returned as the grid would be a regular grid.

        \return   The grid coordinates.
*/

T::Coordinate_svec Message::getGridOriginalCoordinates() const
{
  FUNCTION_TRACE
  try
  {
    if (mGridSection == nullptr)
      throw Fmi::Exception(BCP,"The 'mGridSection' attribute points to nullptr!");

    return mGridSection->getGridOriginalCoordinates();
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns all grid coordinates as a latlon coordinate vector. If the grid
    original coordinates were not latlon coordinates then the original coordinates are converted
    to the latlon coordinates.

        \return   The grid latlon coordinates.
*/

T::Coordinate_svec Message::getGridLatLonCoordinates() const
{
  FUNCTION_TRACE
  try
  {
    if (mGridSection == nullptr)
      throw Fmi::Exception(BCP,"The 'mGridSection' attribute points to nullptr!");

    return mGridSection->getGridLatLonCoordinates();
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns the grid original (projection) coordinates by the given latlon position.

        \param lat  The latitude value.
        \param lon  The longitude value.
        \param x    The x-coordinate in the original projection is returned in this parameter.
        \param y    The y-coordinate in the original projection is returned in this parameter.
        \return     The method return true if the original coordinates were successfully returned.
*/

bool Message::getGridOriginalCoordinatesByLatLonCoordinates(double lat,double lon,double& x,double& y) const
{
  FUNCTION_TRACE
  try
  {
    if (mGridSection == nullptr)
      throw Fmi::Exception(BCP,"The 'mGridSection' attribute points to nullptr!");

    return mGridSection->getGridOriginalCoordinatesByLatLonCoordinates(lat,lon,x,y);
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns a list of grid projection attributes.

        \param prefix         The prefix that is added in the front of each attribute name.
        \param attributeList  The projection attributes are returned in this parameter.
*/

void Message::getGridProjectionAttributes(const std::string& prefix,T::AttributeList& attributeList) const
{
  FUNCTION_TRACE
  try
  {
    if (mGridSection == nullptr)
      throw Fmi::Exception(BCP,"The 'mGridSection' attribute points to nullptr!");

    mGridSection->getAttributeList(prefix,attributeList);
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns the file identifier of the current grid file. Usully this identifier is set
    when the grid file is registered for example into the Content Server.

      \return  The grid file identifier.
*/

T::FileId Message::getFileId() const
{
  FUNCTION_TRACE
  try
  {
    if (mGridFilePtr != nullptr)
      return mGridFilePtr->getFileId();

    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the producer identifier of the current grid file. Usully this identifier is set
    when the grid file is registered for example into the Content Server.

      \return  The grid producer identifier.
*/

T::ProducerId Message::getProducerId() const
{
  FUNCTION_TRACE
  try
  {
    if (mGridFilePtr != nullptr)
      return mGridFilePtr->getProducerId();

    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the generation identifier of the current grid file. Usully this identifier is set
    when the grid file is registered for example into the Content Server.

      \return  The grid generation identifier.
*/

T::GenerationId Message::getGenerationId() const
{
  FUNCTION_TRACE
  try
  {
    if (mGridFilePtr != nullptr)
      return mGridFilePtr->getGenerationId();

    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}






/*! \brief The method can be used in order to find out the message's start
    position in the grib file.

        \return  The message's start position in the grib file.
*/

T::FilePosition Message::getFilePosition() const
{
  FUNCTION_TRACE
  try
  {
    return mFilePosition;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns a shared pointer to the BitmapSection object. */

BitmapSect_sptr Message::getBitmapSection() const
{
  // FUNCTION_TRACE
  try
  {
    return mBitmapSection;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns a shared pointer to the previous BitmapSection object. */

BitmapSect_sptr Message::getPreviousBitmapSection() const
{
  // FUNCTION_TRACE
  try
  {
    return mPreviousBitmapSection;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns a shared pointer to the GridSection object. */

GridSect_sptr Message::getGridSection() const
{
  // FUNCTION_TRACE
  try
  {
    return mGridSection;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns a pointer to the RepresentationSection object. */

RepresentSect_sptr Message::getRepresentationSection() const
{
  // FUNCTION_TRACE
  try
  {
    return mRepresentationSection;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief The method returns a shared pointer to the IdentificationSection object. */

IdentifSect_sptr Message::getIdentificationSection() const
{
  // FUNCTION_TRACE
  try
  {
    return mIdentificationSection;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns a shared pointer to the IndicatorSection object. */

IndicatorSect_sptr Message::getIndicatorSection() const
{
  // FUNCTION_TRACE
  try
  {
    return mIndicatorSection;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns a shared pointer to the LocalSection object. */

LocalSect_sptr Message::getLocalSection() const
{
  // FUNCTION_TRACE
  try
  {
    return mLocalSection;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns a pointer to the ProductSection object. */

ProductSect_sptr Message::getProductSection() const
{
  // FUNCTION_TRACE
  try
  {
    return mProductSection;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns a pointer to the DataSection object. */

DataSect_sptr Message::getDataSection() const
{
  // FUNCTION_TRACE
  try
  {
    return mDataSection;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the minimum and maximum value used in the current grid.
    This functionality might help to visualize the grid data.

        \param minValue   The returned minimum parameter value in the grid.
        \param maxValue   The returned maximum parameter value in the grid.
*/

void Message::getGridMinAndMaxValues(T::ParamValue& minValue,T::ParamValue& maxValue) const
{
  FUNCTION_TRACE
  try
  {
    if (mCacheKey != 0  &&  GRID::valueCache.getMinAndMaxValues(mCacheKey,minValue,maxValue))
      return;

    T::ParamValue_vec values;
    getGridValueVector(values);

    minValue = 1000000000;
    maxValue = -1000000000;

    for (float & value : values)
    {
      if (value != ParamValueMissing)
      {
        minValue = std::min(value, minValue);

        maxValue = std::max(value, maxValue);
      }
    }
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns all grid data values (also missing values) as
    the grid would be regular.

    In the case of an irregular grid, the grid rows are filled so that
    the grid looks like a regular grid.

        \param values   The returned grid values.
*/

void Message::getGridValueVector(T::ParamValue_vec& values) const
{
  FUNCTION_TRACE
  try
  {
    if (mRepresentationSection == nullptr)
      throw Fmi::Exception(BCP,"The 'mRepresentationSection' attribute points to nullptr!");

    values.clear();

    if (decodingFailedRecently(mValueDecodingFailedTime))
    {
      // Decoding the values failed a moment ago. Do not retry yet.
      return;
    }

    if (mCacheKey > 0)
    {
      if (GRID::valueCache.getValues(mCacheKey,values))
        return;
    }

    std::unique_lock<std::mutex> guard;
    if (mRepresentationSection->getDataRepresentationTemplateNumber() ==
        RepresentationSection::Template::JpegGridDataRepresentation)
    {
      guard = std::unique_lock<std::mutex>(jpegDecodeMutex(this));
      // The previous decoder may have published values or recorded a failure.
      if (decodingFailedRecently(mValueDecodingFailedTime))
        return;
      const auto key = mCacheKey.load();
      if (key != 0 && GRID::valueCache.getValues(key,values))
        return;
    }

    try
    {
      premap();
      mRepresentationSection->decodeValues(values);

      if (mGridFilePtr->hasMemoryMapperError())
      {
        Fmi::Exception exception(BCP,"Memory mapper has set fail flag for the current file!",nullptr);
        exception.addParameter("Filename",mGridFilePtr->getFileName());
        throw exception;
      }

      if (mRepresentationSection->getDataRepresentationTemplateNumber() != RepresentationSection::Template::GridDataRepresentation || getBitmapDataSizeInBytes() > 0)
        mCacheKey = GRID::valueCache.addValues(values);
    }
    catch (...)
    {
      Fmi::Exception exception(BCP,"Operation failed!",nullptr);
      exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
      exception.addParameter("Message size",Fmi::to_string(getMessageSize()));
      exception.addParameter("Filename",mGridFilePtr->getFileName());
      exception.addParameter("File position",Fmi::to_string(getFilePosition()));
      exception.addParameter("File size",Fmi::to_string((long)mGridFilePtr->getSize()));
      mValueDecodingFailedTime = time(nullptr);

      if (mGridFilePtr->hasMemoryMapperError())
        throw exception;
      exception.printError();
    }
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns the original grid data values.

   If the grid is regular then the 'getGridValueVector()' method returns the same
    result as this method. However, if the grid is irregular then the grid rows
    might contain different number of columns. In this case the data should be
    processed row-by-row and the 'getGridColumnCount()' method should be
    used in order to find out the number of the columns used in each row. Also
    the 'getGridOriginalValueIndex()' method can be used in order to locate values
    in the returned vector.

        \param values   The returned grid values (original).
*/

void Message::getGridOriginalValueVector(T::ParamValue_vec& values) const
{
  FUNCTION_TRACE
  try
  {
    if (mRepresentationSection == nullptr)
      throw Fmi::Exception(BCP,"The 'mRepresentationSection' attribute points to nullptr!");

    // Both paths decode the same JPEG2000 vector with decodeValues().
    // Use one cache key and one in-flight decode for original and native reads.
    if (mRepresentationSection->getDataRepresentationTemplateNumber() ==
        RepresentationSection::Template::JpegGridDataRepresentation)
      return getGridValueVector(values);

    values.clear();

    if (decodingFailedRecently(mValueDecodingFailedTime))
    {
      // Decoding the values failed a moment ago. Do not retry yet.
      return;
    }

    if (mOrigCacheKey > 0)
    {
      if (GRID::valueCache.getValues(mOrigCacheKey,values))
        return;
    }

    try
    {
      premap();
      mRepresentationSection->decodeValues(values);

      if (mGridFilePtr->hasMemoryMapperError())
      {
        Fmi::Exception exception(BCP,"Memory mapper has set fail flag for the current file!",nullptr);
        exception.addParameter("Filename",mGridFilePtr->getFileName());
        throw exception;
      }

      mCacheKey = GRID::valueCache.addValues(values);
      mOrigCacheKey = mCacheKey.load();
    }
    catch (...)
    {
      Fmi::Exception exception(BCP,"Operation failed!",nullptr);
      exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
      mValueDecodingFailedTime = time(nullptr);

      if (mGridFilePtr->hasMemoryMapperError())
        throw exception;
      exception.printError();
    }
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns the WKT (Well-Known-Text) of the current grid.

        \return   The WKT of the current grid.
*/

std::string Message::getWKT() const
{
  FUNCTION_TRACE
  try
  {
    if (mGridSection != nullptr)
      return mGridSection->getWKT();

    std::string wkt;
    auto sr = getSpatialReference();
    if (sr)
    {
      char *out = nullptr;
      sr->exportToWkt(&out);
      wkt = out;
      CPLFree(out);
    }
    return wkt;
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns the PROJ.4 string of the current grid. */

std::string Message::getProj4() const
{
  FUNCTION_TRACE
  try
  {
    if (mGridSection != nullptr)
      return mGridSection->getProj4();

    std::string proj4;
    auto sr = getSpatialReference();
    if (sr)
    {
      char *out = nullptr;
      sr->exportToProj4(&out);
      proj4 = out;
      CPLFree(out);
    }
    return proj4;
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns the parameter level.

    Sometime the parameter level is "included" in the parameter definition. I.e. there
    might be different parameterId for "temperature-2m" and "temperature-10m". On the other
    hand, there might be only one parameterId for "temperature" but several levels (2m, 10m, etc.).
    So, the same data can be defined in multiple ways.

        \return   The parameter level.
*/

T::ParamLevel Message::getGridParameterLevel() const
{
  FUNCTION_TRACE
  try
  {
    if (mProductSection)
      return mProductSection->getGribParameterLevel();

    return mParameterLevel;
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns the parameter level id (define in Table 4.5).

        \return   The parameter level id (expressed as a number).
*/

T::ParamLevelId Message::getGridParameterLevelId() const
{
  FUNCTION_TRACE
  try
  {
    if (mProductSection)
      return mProductSection->getGribParameterLevelId();

    return 0;
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns the forecast type of the current grid.

        \return   The forecast type.
*/

T::ForecastType Message::getForecastType() const
{
  FUNCTION_TRACE
  try
  {
    /*
    if (mProductSection == nullptr)
      throw Fmi::Exception(BCP,"The 'mProductSection' attribute points to nullptr!");

    short ft = mProductSection->getForecastType();
    if (ft > 0)
      return ft;
    */

    if (mIdentificationSection == nullptr)
      throw Fmi::Exception(BCP,"The 'mIdentificationSection' attribute points to nullptr!");

    T::UInt8_opt pd = mIdentificationSection->getTypeOfProcessedData();
    switch (*pd)
    {
      //case 0: // Analysis products
      //case 1: // Forecast products
      //case 2: // Analysis and forecast products

      case 3: // Control forecast products
        return 4;

      case 4: // Perturbed forecast products
        return 3;

      //case 5: // Control and perturbed forecast products
      //case 6: // Processed satellite observations
      //case 7: // Processed radar observations
      //case 8: // Event probability
      default:
        break;
    }

    return 0;
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns the forecast number of the current grid.

        \return   The forecast number.
*/

T::ForecastNumber Message::getForecastNumber() const
{
  FUNCTION_TRACE
  try
  {
    if (mProductSection == nullptr)
      throw Fmi::Exception(BCP,"The 'mProductSection' attribute points to nullptr!");

    return mProductSection->getForecastNumber();
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns the reference time of the current grid. The forecast
    times are calculated from this.

        \return   The reference time of the current grid.
*/

T::TimeString Message::getReferenceTime() const
{
  FUNCTION_TRACE
  try
  {
    if (mIdentificationSection == nullptr)
      throw Fmi::Exception(BCP,"The 'mIdentificationSection' attribute points to nullptr!");

    return mIdentificationSection->getReferenceTime();
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns the forecast time of the current grid.

        \return   The forecast time.
*/

T::TimeString Message::getForecastTime() const
{
  FUNCTION_TRACE
  try
  {
    return utcTimeFromTimeT(mForecastTimeT);
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns the forecast time of the current grid.

        \return   The forecast time.
*/

time_t Message::getForecastTimeT() const
{
  FUNCTION_TRACE
  try
  {
    return mForecastTimeT;
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}




/*! \brief The method returns the grid value in the given (exact) point.

        \param grid_i   The grid i-position.
        \param grid_j   The grid j-position.
        \return         The parameter value of the given grid point.
*/

T::ParamValue Message::getGridValueByGridPoint(uint grid_i,uint grid_j) const
{
  FUNCTION_TRACE
  try
  {
    if (decodingFailedRecently(mValueDecodingFailedTime))
    {
      // We have failed to decode parameter values
      return ParamValueMissing;
    }

    if (grid_j >= mRowCount)
      return ParamValueMissing;

    if (grid_i >= mColumnCount &&  !isGridGlobal())
      return ParamValueMissing;

    uint idx = grid_j * mColumnCount + (grid_i % mColumnCount);

    // Trying to find the value from the original grid.

    T::ParamValue value = 0;
    if (getBitmapDataSizeInBytes() == 0)
    {
      if (mRepresentationSection->getDataRepresentationTemplateNumber() == RepresentationSection::Template::GridDataRepresentation)
      {
        if (!mPremapped  &&  memoryMapper.isPremapEnabled())
          premap();

        if (mRepresentationSection->getValueByIndex(idx,value))
        {
          if (mGridFilePtr->hasMemoryMapperError())
          {
            Fmi::Exception exception(BCP,"Memory mapper has set fail flag for the current file!",nullptr);
            exception.addParameter("Filename",mGridFilePtr->getFileName());
            throw exception;
          }

          return value;
        }
      }
    }

    if (mCacheKey > 0)
    {
      // Trying to find the value from the decompression cache

      if (GRID::valueCache.getValue(mCacheKey,idx,value))
      {
        return value;
      }
    }


    // Fetching the whole grid and picking the value

    T::ParamValue_vec values;
    getGridValueVector(values);
    if (idx >= values.size())
      return ParamValueMissing;

    return values[idx];
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





void Message::getGridValuesByPointList(std::vector<T::Point>& gridPoints,T::ParamValue_vec& values) const
{
  FUNCTION_TRACE
  try
  {
    uint sz = gridPoints.size();
    if (!sz)
      return;

    if (decodingFailedRecently(mValueDecodingFailedTime))
    {
      // We have failed to decode parameter values
      return;
    }

    values.reserve(gridPoints.size());

    // Trying to find values from the original grid.

    if (getBitmapDataSizeInBytes() == 0  &&  mRepresentationSection->getDataRepresentationTemplateNumber() == RepresentationSection::Template::GridDataRepresentation)
    {
      if (!mPremapped  &&  memoryMapper.isPremapEnabled())
        premap();

      getGridValuesByIndex(*this,*mRepresentationSection,mGridFilePtr,gridPoints,mRowCount,mColumnCount,values);
      return;
    }

    // Trying to find values from the decompression cache

    if (mCacheKey > 0  &&  getCachedGridValues(mCacheKey,gridPoints,mColumnCount,values))
      return;

    // Fetching the whole grid and using its values

    T::ParamValue_vec gridValues;
    getGridValueVector(gridValues);

    getGridValuesFromVector(*this,gridValues,gridPoints,mRowCount,mColumnCount,values);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




namespace
{
/*! \brief Flat grid indexes of integer grid points, mirroring getGridValueByGridPoint(). */

struct GridIndexer
{
  uint w;
  uint h;
  bool global;

  // INVALID marks an out-of-range point, which resolves to ParamValueMissing.
  static constexpr uint INVALID = 0xFFFFFFFFU;

  uint flatIndex(uint gi,uint gj) const
  {
    if (gj >= h)
      return INVALID;
    if (gi >= w  &&  !global)
      return INVALID;
    return gj * w + (gi % w);
  }
};



/*! \brief Nearest / External / default: mirror getGridValueByGridPoint_nearest() corner
    selection, then return the flat index of the chosen corner. */

uint nearestFlatIndex(const GridIndexer& indexer,double x,double y,uint x1,uint y1,uint x2,uint y2)
{
  double dist_x1 = x - C_DOUBLE(x1);
  double dist_x2 = C_DOUBLE(x2) - x;
  double dist_y1 = y - C_DOUBLE(y1);
  double dist_y2 = C_DOUBLE(y2) - y;

  uint gi = x2;
  uint gj = y2;
  if (dist_x1 == 0  &&  dist_y1 == 0)
  {
    gi = C_UINT(round(x));
    gj = C_UINT(round(y));
  }
  else
  {
    double q11 = dist_x1*dist_x1 + dist_y1*dist_y1;
    double q21 = dist_x2*dist_x2 + dist_y1*dist_y1;
    double q12 = dist_x1*dist_x1 + dist_y2*dist_y2;
    double q22 = dist_x2*dist_x2 + dist_y2*dist_y2;

    if (q11 < q21  &&  q11 <= q12  &&  q11 <= q22)      { gi = x1; gj = y1; }
    else if (q21 < q11  &&  q21 <= q12  &&  q21 <= q22) { gi = x2; gj = y1; }
    else if (q12 < q11  &&  q12 <= q21  &&  q12 <= q22) { gi = x1; gj = y2; }
  }
  return indexer.flatIndex(gi,gj);
}



/*! \brief Adds the flat indexes of the stencil points needed for the point. */

void addStencilIndexes(const GridIndexer& indexer,const T::Coordinate& point,short areaInterpolationMethod,bool fourCorners,std::vector<uint>& indexList)
{
  double x = point.x();
  double y = point.y();
  uint x1 = C_UINT(Fmi::floor(x));
  uint y1 = C_UINT(Fmi::floor(y));
  uint x2 = x1 + 1;
  uint y2 = y1 + 1;

  if (fourCorners)
  {
    indexList.push_back(indexer.flatIndex(x1,y1));
    indexList.push_back(indexer.flatIndex(x2,y1));
    indexList.push_back(indexer.flatIndex(x1,y2));
    indexList.push_back(indexer.flatIndex(x2,y2));
  }
  else if (areaInterpolationMethod == T::AreaInterpolationMethod::None)
  {
    indexList.push_back(indexer.flatIndex(x1,y1));
  }
  else
  {
    indexList.push_back(nearestFlatIndex(indexer,x,y,x1,y1,x2,y2));
  }
}



/*! \brief Resolves every stencil value in a single pass, mirroring the source precedence of
    getGridValueByGridPoint() (decompression cache, then whole-grid fallback). */

void fetchStencilValues(const Message& message,uint cacheKey,std::vector<uint>& indexList,T::ParamValue_vec& fetched)
{
  uint n = indexList.size();
  bool resolved = false;
  if (cacheKey > 0)
  {
    if (GRID::valueCache.getValuesByIndexList(cacheKey,indexList,fetched))
      resolved = true;
    else
      fetched.clear();
  }

  if (!resolved)
  {
    // Not in the cache yet: decode the whole grid once (this also populates the cache
    // for subsequent calls) and index into it locally.
    T::ParamValue_vec grid;
    message.getGridValueVector(grid);
    uint gsz = grid.size();
    for (uint k=0; k<n; k++)
    {
      uint i = indexList[k];
      fetched.push_back(i < gsz ? grid[i] : ParamValueMissing);
    }
  }
}



/*! \brief Linear / Min / Max: combines the four bilinear corners per output point. */

void combineStencilCorners(const T::Coordinate_vec& points,const T::ParamValue_vec& fetched,short areaInterpolationMethod,T::ParamValue_vec& values)
{
  uint pn = points.size();
  for (uint t=0; t<pn; t++)
  {
    T::ParamValue val_q11 = fetched[t*4 + 0];  // (x1,y1)
    T::ParamValue val_q21 = fetched[t*4 + 1];  // (x2,y1)
    T::ParamValue val_q12 = fetched[t*4 + 2];  // (x1,y2)
    T::ParamValue val_q22 = fetched[t*4 + 3];  // (x2,y2)

    if (areaInterpolationMethod == T::AreaInterpolationMethod::Linear)
    {
      double x = points[t].x();
      double y = points[t].y();
      uint x1 = C_UINT(Fmi::floor(x));
      uint y1 = C_UINT(Fmi::floor(y));
      uint x2 = x1 + 1;
      uint y2 = y1 + 1;
      values.emplace_back(linearInterpolation(x,y,x1,y1,x2,y2,val_q11,val_q21,val_q22,val_q12));
    }
    else
    {
      std::set<T::ParamValue> vals;
      vals.insert(val_q11);
      vals.insert(val_q21);
      vals.insert(val_q12);
      vals.insert(val_q22);
      if (areaInterpolationMethod == T::AreaInterpolationMethod::Min)
        values.emplace_back(*vals.begin());
      else
        values.emplace_back(*vals.rbegin());
    }
  }
}
}  // namespace





/*! \brief Returns interpolated grid values for a list of latlon coordinates.

    This overrides the generic per-point implementation in GRID::Message. The generic
    version fetches every grid point with a separate GRID::ValueCache::getValue() call,
    each taking the cache's read lock; for a rendered tile that is tens of thousands of
    lock acquisitions plus the same number of writes to the shared LRU/stats counters.

    Here the whole stencil (one grid point per output for the point methods, the four
    bilinear corners for the rest) is resolved in a single batched cache access and the
    interpolation is done locally. The uint index arithmetic mirrors
    getGridValueByGridPoint() exactly, so the results are identical to the generic path.

    Only the decompression-cache case is specialised: value modifications, undecodable
    messages and uncompressed simple-packed grids (which the generic path already serves
    without locking) are delegated back to GRID::Message. */

void Message::getGridValueVectorByLatLonCoordinateList(std::vector<T::Coordinate>& coordinates,short areaInterpolationMethod,uint modificationOperation,double_vec& modificationParameters,T::ParamValue_vec& values) const
{
  FUNCTION_TRACE
  try
  {
    // Value modifications and undecodable messages stay on the generic per-point path.
    if (!modificationParameters.empty()  ||  decodingFailedRecently(mValueDecodingFailedTime))
    {
      GRID::Message::getGridValueVectorByLatLonCoordinateList(coordinates,areaInterpolationMethod,modificationOperation,modificationParameters,values);
      return;
    }

    // Uncompressed simple-packed grids are read straight from mapped memory with no
    // lock in the generic path, so there is nothing to batch there.
    if (getBitmapDataSizeInBytes() == 0
        &&  mRepresentationSection->getDataRepresentationTemplateNumber() == RepresentationSection::Template::GridDataRepresentation)
    {
      GRID::Message::getGridValueVectorByLatLonCoordinateList(coordinates,areaInterpolationMethod,modificationOperation,modificationParameters,values);
      return;
    }

    T::Coordinate_vec points;
    getGridPointListByLatLonCoordinates(coordinates,points);

    uint pn = points.size();
    values.reserve(pn);
    if (pn == 0)
      return;

    const GridIndexer indexer{mColumnCount,mRowCount,isGridGlobal()};

    const bool fourCorners = (areaInterpolationMethod == T::AreaInterpolationMethod::Linear  ||
                              areaInterpolationMethod == T::AreaInterpolationMethod::Min  ||
                              areaInterpolationMethod == T::AreaInterpolationMethod::Max);

    // Collect the flat indices of every stencil point needed.
    std::vector<uint> indexList;
    indexList.reserve(fourCorners ? pn * 4 : pn);

    for (auto& point : points)
      addStencilIndexes(indexer,point,areaInterpolationMethod,fourCorners,indexList);

    // Resolve every stencil value in a single pass, mirroring the source precedence of
    // getGridValueByGridPoint() (decompression cache, then whole-grid fallback).
    T::ParamValue_vec fetched;
    uint n = indexList.size();
    fetched.reserve(n);

    fetchStencilValues(*this,mCacheKey,indexList,fetched);

    if (fetched.size() != n)
    {
      // Defensive: if the batched fetch did not return the expected count, fall back to
      // the generic per-point path rather than risk a mismatched result.
      values.clear();
      GRID::Message::getGridValueVectorByLatLonCoordinateList(coordinates,areaInterpolationMethod,modificationOperation,modificationParameters,values);
      return;
    }

    if (!fourCorners)
    {
      // None / Nearest / External: one fetched value per output point.
      for (uint t=0; t<pn; t++)
        values.emplace_back(fetched[t]);
      return;
    }

    // Linear / Min / Max: combine the four bilinear corners per output point.
    combineStencilCorners(points,fetched,areaInterpolationMethod,values);
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}




/*! \brief The method converts a list of latlon coordinates into grid point coordinates. */

void Message::getGridPointListByLatLonCoordinates(T::Coordinate_vec& latlon,T::Coordinate_vec& points) const
{
  {
    FUNCTION_TRACE
    try
    {
      if (mGridSection == nullptr)
        throw Fmi::Exception(BCP,"The 'mGridSection' attribute points to nullptr!");

      return mGridSection->getGridPointListByLatLonCoordinates(latlon,points);
    }
    catch (...)
    {
      Fmi::Exception exception(BCP,"Operation failed!",nullptr);
      exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
      throw exception;
    }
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

bool Message::getGridPointByLatLonCoordinates(double lat,double lon,double& grid_i,double& grid_j) const
{
  FUNCTION_TRACE
  try
  {
    if (mGridSection == nullptr)
      throw Fmi::Exception(BCP,"The 'mGridSection' attribute points to nullptr!");

    return mGridSection->getGridPointByLatLonCoordinates(lat,lon,grid_i,grid_j);
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method calculates the grid position from latlon coordinates without using the cache. */

bool Message::getGridPointByLatLonCoordinatesNoCache(double lat,double lon,double& grid_i,double& grid_j) const
{
  FUNCTION_TRACE
  try
  {
    if (mGridSection == nullptr)
      throw Fmi::Exception(BCP,"The 'mGridSection' attribute points to nullptr!");

    return mGridSection->getGridPointByLatLonCoordinatesNoCache(lat,lon,grid_i,grid_j);
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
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


bool Message::getGridPointByOriginalCoordinates(double x,double y,double& grid_i,double& grid_j) const
{
  FUNCTION_TRACE
  try
  {
    if (mGridSection == nullptr)
      throw Fmi::Exception(BCP,"The 'mGridSection' attribute points to nullptr!");

    return mGridSection->getGridPointByOriginalCoordinates(x,y,grid_i,grid_j);
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief This method can be used for finding out the grid projection type (Mercator, LatLon, PolarStereographic, etc.).

        \return   The type of the grid projection (expressed as an enum value).
*/

T::GridProjection Message::getGridProjection() const
{
  FUNCTION_TRACE
  try
  {
    if (mGridSection == nullptr)
      throw Fmi::Exception(BCP,"The 'mGridSection' attribute points to nullptr!");

    return mGridSection->getGridProjection();
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns the number of rows used in the grid.

        \return   The number of the grid rows.
*/

std::size_t Message::getGridRowCount() const
{
  FUNCTION_TRACE
  try
  {
    if (mGridSection == nullptr)
      throw Fmi::Exception(BCP,"The 'mGridSection' attribute points to nullptr!");

    return mGridSection->getGridRowCount();
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns the number of columns used in the grid.

        \return       The number of columns in the given grid row.
*/

std::size_t Message::getGridColumnCount() const
{
  FUNCTION_TRACE
  try
  {
    if (mGridSection == nullptr)
      throw Fmi::Exception(BCP,"The 'mGridSection' attribute points to nullptr!");

    return mGridSection->getGridColumnCount();
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns the number of original values defined in the original grid.

        \return   The number of the values in the original grid.
*/

std::size_t Message::getGridOriginalValueCount() const
{
  FUNCTION_TRACE
  try
  {
    if (mGridSection == nullptr)
      throw Fmi::Exception(BCP,"The 'mGridSection' attribute points to nullptr!");

    return mGridSection->getGridOriginalValueCount();
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns the index of given grid position in the original grid data.
    In the case of irregular grid the grid rows might contain different number of
    columns. If the given grid position is outside of the grid data then the method
    returns -1. This is the case when the grid column (grid_i) is bigger than
    the length of the given grid row (grid_j), or if the given grid row (grid_j)
    is bigger than the actual number of grid rows.

        \param grid_i    The grid i-position.
        \param grid_j    The grid j-position.
        \return          The index of the original data position. If the position
                         is outside of the grid data then the method return -1.
*/

int Message::getGridOriginalValueIndex(uint grid_i,uint grid_j) const
{
  FUNCTION_TRACE
  try
  {
    if (mGridSection == nullptr)
      throw Fmi::Exception(BCP,"The 'mGridSection' attribute points to nullptr!");

    return mGridSection->getGridOriginalValueIndex(grid_i,grid_j);
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method initializes the spatial reference (mSpatialReference) of the grid. */

void Message::initSpatialReference()
{
  FUNCTION_TRACE
  try
  {
    if (mGridSection != nullptr)
      mGridSection->initSpatialReference();
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns the pointer to the spatial reference of the current grid.

        \return   The pointer to the spatial reference.
*/

T::SpatialRef_sptr Message::getSpatialReference() const
{
  FUNCTION_TRACE
  try
  {
    if (mGridSection != nullptr)
      return mGridSection->getSpatialReference();

    return nullptr;
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns 'true' if the grid is global (i.e. goes around the globe).
    If the grid is global then we should be able to interpolate over the grid borders.

        \return   The method returns 'true' if the grid data is global. Otherwise
                  it returns 'false'
*/

bool Message::isGridGlobal() const
{
  FUNCTION_TRACE
  try
  {
    if (mGridSection == nullptr)
      throw Fmi::Exception(BCP,"The 'mGridSection' attribute points to nullptr!");

    return mGridSection->isGridGlobal();
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns true if the U/V vector components are relative to the grid. */

bool Message::isRelativeUV() const
{
  FUNCTION_TRACE
  try
  {
    if (mGridSection == nullptr)
      throw Fmi::Exception(BCP,"The 'mGridSection' attribute points to nullptr!");

    return mGridSection->isRelativeUV();
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns 'true' if the grid horizontal values are in the reverse order.

        \return   The method returns 'true' if the grid horizontal values are in the reverse
                  order. Otherwise it returns 'false'
*/

bool Message::reverseXDirection() const
{
  FUNCTION_TRACE
  try
  {
    if (mGridSection == nullptr)
      throw Fmi::Exception(BCP,"The 'mGridSection' attribute points to nullptr!");

    return mGridSection->reverseXDirection();
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns 'true' if the grid vertical values are in the reverse order.

        \return   The method returns 'true' if the grid vertical values are in the reverse
                  order. Otherwise it returns 'false'
*/

bool Message::reverseYDirection() const
{
  FUNCTION_TRACE
  try
  {
    if (mGridSection == nullptr)
      throw Fmi::Exception(BCP,"The 'mGridSection' attribute points to nullptr!");

    return mGridSection->reverseYDirection();
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}




/*! \brief The method returns a data pointer to the bitmap. */

T::Data_ptr Message::getBitmapDataPtr() const
{
  FUNCTION_TRACE
  try
  {
    if (mPreviousBitmapSection  &&  refersToPreviousBitmap())
      return mPreviousBitmapSection->getBitmapDataPtr();

    if (mBitmapSection)
      return mBitmapSection->getBitmapDataPtr();

    return nullptr;
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns the size of the bitmap data expressed in bytes. */

std::size_t Message::getBitmapDataSizeInBytes() const
{
  FUNCTION_TRACE
  try
  {
    if (mPreviousBitmapSection  &&  refersToPreviousBitmap())
      return mPreviousBitmapSection->getBitmapDataSizeInBytes();

    if (mBitmapSection)
      return mBitmapSection->getBitmapDataSizeInBytes();

    return 0;
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns a data pointer to the grid data. */

T::Data_ptr Message::getDataPtr() const
{
  FUNCTION_TRACE
  try
  {
    if (mDataSection)
      return mDataSection->getDataPtr();

    return nullptr;
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns the size of the grid data expressed in bytes. */

std::size_t Message::getDataSize() const
{
  FUNCTION_TRACE
  try
  {
    if (mDataSection)
      return mDataSection->getDataSize();

    return 0;
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





namespace
{
/*! \brief Prints the GRIB parameter definition. */

void printGribParameterDef(std::ostream& stream,uint level,T::GribParamId gribParameterId)
{
  Identification::GribParameterDef def;
  if (Identification::gridDef.getGribParameterDefById(gribParameterId,def))
  {
    stream << space(level) << "- gribParameterName        = " << def.mParameterName << "\n";
    stream << space(level) << "- gribParameterUnits       = " << def.mParameterUnits << "\n";
    stream << space(level) << "- gribParameterDescription = " << def.mParameterDescription << "\n";
  }
}



/*! \brief Prints the bitmap of a 2-dimensional grid. */

void printBitmap(std::ostream& stream,T::Data_ptr bitmap,const T::Dimensions& d)
{
  if (d.getDimensions() != 2)
    return;

  uint ny = d.ny();
  uint nx = d.nx();

  const int bitmask[] = {128, 64, 32, 16, 8, 4, 2, 1};
  uint c = 0;

  for (uint y=0; y < ny; y++)
  {
    for (uint x=0; x < nx; x++)
    {

      if ((bitmap[c / 8] & bitmask[c % 8]) == 0)
        stream << "0";
      else
        stream << "1";
      c++;
    }
    stream << "\n";
  }
}



/*! \brief Prints the values of the grid corners. */

void printCornerValues(std::ostream& stream,uint level,const T::ParamValue_vec& values,const T::Dimensions& d)
{
  stream << space(level+1) << "- data (from the grid corners):\n";

  std::string st;
  uint c = 0;
  uint ny = d.ny();
  uint nx = d.nx();
  std::size_t sz = values.size();

  for (uint y=0; y < ny; y++)
  {
    for (uint x=0; x < nx; x++)
    {
      if (c < sz  &&  (y < 3  ||  y >= ny-3)  &&  (x < 3  ||  x >= nx-3))
      {
        auto val = values[c];
        if (val != ParamValueMissing)
          st = fmt::format("[{:d},{:d}] {:f}",y+1,x+1,val);
        else
          st = fmt::format("[{:d},{:d}] NA",y+1,x+1);

        stream << space(level+3) << st << "\n";
      }
      c++;
    }
  }
}
}  // namespace





/*! \brief The method prints the content of the current object into the given stream.

        \param stream      The output stream.
        \param level        The print level (used when printing multi-level structures).
        \param optionFlags  The printing options expressed in flag-bits.
*/

void Message::print(std::ostream& stream,uint level,uint optionFlags) const
{
  FUNCTION_TRACE
  try
  {
    stream << "\n" << space(level) << "########## MESSAGE [" << mMessageIndex << "] ##########\n\n";
    stream << space(level) << "- filePosition             = " << toString(mFilePosition) << " (" << uint64_toHex(mFilePosition) << ")\n";
    stream << space(level) << "- fileType                 = " << toString(mFileType) << "\n";
    stream << space(level) << "- referenceTime            = " << getReferenceTime() << "\n";
    stream << space(level) << "- forecastTime             = " << getForecastTime() << "\n";
    stream << space(level) << "- gridProjection           = " << T::get_gridProjectionString(getGridProjection()) << "\n";
    stream << space(level) << "- gridGeometryId           = " << getGridGeometryId() << "\n";
    stream << space(level) << "- gridRowCount             = " << toString(getGridRowCount()) << "\n";
    stream << space(level) << "- gridColumnCount          = " << toString(getGridColumnCount()) << "\n";

    stream << space(level) << "- fmiParameterId           = " << toString(mFmiParameterId) << "\n";
    stream << space(level) << "- fmiParameterName         = " << getFmiParameterName() << "\n";
    stream << space(level) << "- fmiParameterUnits        = " << getFmiParameterUnits() << "\n";
    stream << space(level) << "- fmiParameterLevelId      = " << toString(mFmiParameterLevelId) << "\n";
    stream << space(level) << "- parameterLevel           = " << toString(getGridParameterLevel()) << "\n";

    stream << space(level) << "- gribParameterId          = " << toString(mGribParameterId) << "\n";
    if (mGribParameterId != 0)
      printGribParameterDef(stream,level,mGribParameterId);

    stream << space(level) << "- newbaseParameterId       = " << mNewbaseParameterId << "\n";
    stream << space(level) << "- newbaseParameterName     = " << getNewbaseParameterName() << "\n";

    stream << space(level) << "- netCdfParameterName      = " << getNetCdfParameterName() << "\n";

    stream << space(level) << "- gridHash                 = " << getGridHash() << "\n";
    stream << space(level) << "- WKT                      = " << getWKT() << "\n";

    if (mIndicatorSection)
      mIndicatorSection->print(stream,level+1,optionFlags);

    if (mIdentificationSection)
      mIdentificationSection->print(stream,level+1,optionFlags);

    if (mLocalSection)
      mLocalSection->print(stream,level+1,optionFlags);

    if (mGridSection)
      mGridSection->print(stream,level+1,optionFlags);

    if (mProductSection)
      mProductSection->print(stream,level+1,optionFlags);

    if (mRepresentationSection)
      mRepresentationSection->print(stream,level+1,optionFlags);

    if (mBitmapSection  ||  mPreviousBitmapSection)
    {
      T::Data_ptr bitmap = nullptr;
      if (mPreviousBitmapSection)
      {
        mPreviousBitmapSection->print(stream,level+1,optionFlags);
        bitmap = mPreviousBitmapSection->getBitmapDataPtr();
      }
      else
      {
        mBitmapSection->print(stream,level+1,optionFlags);
        bitmap = mBitmapSection->getBitmapDataPtr();
      }

      if ((optionFlags &  GRID::PrintFlag::bitmap) != 0  &&  mGridSection  &&  bitmap)
      {
        printBitmap(stream,bitmap,mGridSection->getGridDimensions());
      }
    }

    if (mDataSection)
    {
      mDataSection->print(stream,level+1,optionFlags);

      if ((optionFlags &  GRID::PrintFlag::data) != 0  &&  mGridSection)
      {
        auto d = mGridSection->getGridDimensions();
        d.print(stream,0,0);
        if (d.getDimensions() == 2)
        {
          T::ParamValue_vec values;
          mRepresentationSection->decodeValues(values);
          printCornerValues(stream,level,values,d);
        }
      }
    }
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.printError();
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}


}  // namespace GRIB2
}  // namespace SmartMet
