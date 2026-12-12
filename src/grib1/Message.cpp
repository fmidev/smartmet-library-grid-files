#include "Message.h"
#include <macgyver/Exception.h>
#include <sys/mman.h>
#include <macgyver/StringConversion.h>
#include <ogr_spatialref.h>
#include <algorithm>
#include <ctime>
#include <iostream>
#include <memory>
#include <cstdio>
#include <set>
#include <vector>
#include "BitmapSection.h"
#include "DataSection.h"
#include "../common/Dimensions.h"
#include "../grid/PrintOptions.h"
#include "GridSection.h"
#include "IndicatorSection.h"
#include "ProductSection.h"
#include "../common/AutoThreadLock.h"
#include "../common/GeneralFunctions.h"
#include "../common/BitArrayWriter.h"
#include "../common/MemoryMapper.h"
#include "../identification/GridDef.h"
#include "../grid/ValueCache.h"
#include "../grid/GridFile.h"
#include "../common/ShowFunction.h"
#include "../common/AttributeList.h"
#include "../common/Coordinate.h"
#include "../common/DataWriter.h"
#include "../common/MemoryReader.h"
#include "../common/Point.h"
#include "../common/StringFactory.h"
#include "DataDefinition.h"
#include "Properties.h"
#include "../grid/Message.h"
#include "../grid/Typedefs.h"
#include "../identification/FmiParameterDef.h"
#include "../identification/Grib1ParameterDef.h"
#include "../identification/GribParameterDef.h"
#include <fmt/format.h>
#include <string>


#define FUNCTION_TRACE FUNCTION_TRACE_OFF

namespace
{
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
namespace GRIB1
{

namespace
{
/*! \brief Creates the section, attaches it to the message and reads it. */

template <class SectionType,class SectionPtr>
void readSection(Message *message,MemoryReader& memoryReader,SectionPtr& sectionPtr,const char *errorMessage)
{
  auto rPos = memoryReader.getGlobalReadPosition();
  try
  {
    auto *section = new SectionType();
    section->setMessagePtr(message);
    sectionPtr.reset(section);
    section->read(memoryReader);
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,errorMessage,nullptr);
    exception.addParameter("Section start position",uint64_toHex(rPos));
    throw exception;
  }
}





/*! \brief Reads the sections of the message. The grid and the bitmap sections are optional. */

template <class IndicatorPtr,class ProductPtr,class GridPtr,class BitmapPtr,class DataPtr>
void readSections(Message *message,MemoryReader& memoryReader,IndicatorPtr& indicatorSection,ProductPtr& productSection,GridPtr& gridSection,BitmapPtr& bitmapSection,DataPtr& dataSection)
{
  readSection<IndicatorSection>(message,memoryReader,indicatorSection,"Indicator section creation failed!");

  readSection<ProductSection>(message,memoryReader,productSection,"Product section creation failed!");

  if (productSection->getSectionFlags() & 0x80)
  {
    readSection<GridSection>(message,memoryReader,gridSection,"Grid section creation failed!");
  }

  if (productSection->getSectionFlags() & 0x40)
  {
    readSection<BitmapSection>(message,memoryReader,bitmapSection,"Bitmap section creation failed!");
  }

  readSection<DataSection>(message,memoryReader,dataSection,"Data section creation failed!");
}





/*! \brief Prints the geometry definition line of a geometry which is not configured. */

void printMissingGeometry(const std::string& fileName,const Message& message)
{
  std::cout << "\n** GRIB1 Geometry not configured : " << fileName << "\n";
  std::cout << "** Add the following line into the geometry definition file (=> fill id,name and description fields) :\n\n";
  std::cout << message.getGridGeometryLine() << "\n\n";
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



/*! \brief Prints the values of the grid corners. */

void printCornerValues(std::ostream& stream,uint level,const T::ParamValue_vec& values,uint ny,uint nx)
{
  stream << space(level+1) << "- data (from the grid corners):\n";

  std::string st;
  uint c = 0;
  std::size_t sz = values.size();

  for (uint y=0; y < ny; y++)
  {
    for (uint x=0; x < nx; x++)
    {
      if ((y < 3  ||  y >= ny-3)  &&  (x < 3  ||  x >= nx-3))
      {
        if (c < sz)
        {
          auto val = values[c];
          if (val != ParamValueMissing)
            st = fmt::format("[{:d},{:d}] {:f}",y+1,x+1,val);
          else
            st = fmt::format("[{:d},{:d}] NA",y+1,x+1);
          stream << space(level+3) << st << "\n";
        }
      }
      c++;
    }
  }
}
}  // namespace




/*! \brief The constructor of the class. */

Message::Message()
{
  FUNCTION_TRACE
  try
  {
    mFilePosition = 0;
    mMessageSize = 0;
    mFileMemoryPtr = nullptr;
    mFmiParameterLevelId = 0;
    mGeometryId = 0;
    mCacheKey = 0;
    mOrigCacheKey = 0;
    mOriginalFilePosition = 0;
    mValueDecodingFailedTime = 0;
    mIsRead = false;
    mFileType = T::FileTypeValue::Grib1;
    mForecastTimeT = 0;
    mDataLocked = false;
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
    mFileType = T::FileTypeValue::Grib1;
    mForecastTimeT = messageInfo.mForecastTime;
    mDataLocked = false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The copy-constructor of the class. */

Message::Message(const Message& other)
:GRID::Message(other)
{
  FUNCTION_TRACE
  try
  {
    mGridFilePtr = nullptr;
    mIsRead = true;
    mFilePosition = other.mFilePosition;
    mMessageSize = other.mMessageSize;
    mFileType = other.mFileType;
    mForecastTimeT = other.mForecastTimeT;
    mOriginalFilePosition = other.mOriginalFilePosition;

    if (other.mIndicatorSection)
    {
      mIndicatorSection = std::make_shared<IndicatorSection>(*(other.mIndicatorSection.get()));
      mIndicatorSection->setMessagePtr(this);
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


    mCacheKey = 0;
    mOrigCacheKey = 0;
    mValueDecodingFailedTime = other.mValueDecodingFailedTime;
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





/*! \brief The method collects the file positions of all sections of the message. */

void Message::getSectionPositions(std::set<T::FilePosition>& positions)
{
  FUNCTION_TRACE
  try
  {
    if (mIndicatorSection)
      positions.insert(mIndicatorSection->getFilePosition());

    if (mGridSection)
      positions.insert(mGridSection->getFilePosition());

    if (mProductSection)
      positions.insert(mProductSection->getFilePosition());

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
    attributeList.addAttribute(name,toString(mFmiParameterId));

    name = fmt::format("{}message[{:d}].fmiParameterLevelId",prefix.c_str(),mMessageIndex);
    attributeList.addAttribute(name,toString(mFmiParameterLevelId));

    name = fmt::format("{}message[{:d}].fmiParameterName",prefix.c_str(),mMessageIndex);
    attributeList.addAttribute(name,getFmiParameterName());

    name = fmt::format("{}message[{:d}].fmiParameterUnits",prefix.c_str(),mMessageIndex);
    attributeList.addAttribute(name,getFmiParameterUnits());

    name = fmt::format("{}message[{:d}].newbaseParameterId",prefix.c_str(),mMessageIndex);
    attributeList.addAttribute(name,toString(mNewbaseParameterId));

    name = fmt::format("{}message[{:d}].newbaseParameterName",prefix.c_str(),mMessageIndex);
    attributeList.addAttribute(name,getNewbaseParameterName());

    name = fmt::format("{}message[{:d}].parameterLevel",prefix.c_str(),mMessageIndex);
    attributeList.addAttribute(name,toString(getGridParameterLevel()));

    name = fmt::format("{}message[{:d}].parameterLevelId",prefix.c_str(),mMessageIndex);
    attributeList.addAttribute(name,toString(getGridParameterLevelId()));

    name = fmt::format("{}message[{:d}].foracastTime",prefix.c_str(),mMessageIndex);
    attributeList.addAttribute(name,getForecastTime());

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

    if (mGridSection)
      mGridSection->getAttributeList(name,attributeList);

    if (mProductSection)
      mProductSection->getAttributeList(name,attributeList);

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




/*! \brief The method returns the file type of the message (GRIB1). */

T::FileType Message::getMessageType() const
{
  return T::FileTypeValue::Grib1;
}




/*! \brief The method returns the memory pointer to the message data. */

char* Message::getMemoryPtr() const
{
  try
  {
    if (mGridFilePtr == nullptr)
    {
      Fmi::Exception exception(BCP,"No pointer to the grib file!");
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
      Fmi::Exception exception(BCP,"No pointer to the grib file!");
      throw exception;
    }

    Int64 s = mGridFilePtr->getSize();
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
    throw exception;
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

    readSections(this,memoryReader,mIndicatorSection,mProductSection,mGridSection,mBitmapSection,mDataSection);

    if (mFmiParameterId != 0)
    {
      // We have fmi-id, which means that we can use parameter mappings;

      Identification::Grib1ParameterDef def;
      if (Identification::gridDef.getGrib1ParameterDefByFmiId(mFmiParameterId,def))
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

    }

    if (mGribParameterId != 0  &&  mFmiParameterId == 0)
    {
      Identification::FmiParameterDef def;
      if (Identification::gridDef.getFmiParameterDefByGribId(mGribParameterId,def))
      {
        mFmiParameterId = def.mFmiParameterId;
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

    int gi = getGridGeometryId();
    if (gi == 0)
    {
      int geometryId = Identification::gridDef.getGrib1GeometryId(*this);
      if (geometryId != 0)
      {
        setGridGeometryId(geometryId);
      }
      else
      {
        printMissingGeometry(mGridFilePtr->getFileName(),*this);
      }
    }
    else if (mGeometryId == 0)
    {
      setGridGeometryId(gi);
    }

    if (mGeometryId != 0)
      setGridGeometryId(mGeometryId);

    if (mMessageSize == 0)
      mMessageSize = (memoryReader.getGlobalReadPosition() - mFilePosition);


    if (mProductSection  &&  mForecastTimeT == 0)
    {
      std::string fTime = mProductSection->getForecastTime();
      mForecastTimeT = utcTimeToTimeT(fTime);
    }

    mIsRead = true;
    mRowCount = getGridRowCount();
    mColumnCount = getGridColumnCount();
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    exception.addParameter("Message start position",uint64_toHex(memoryReader.getStartPtr()-memoryReader.getParentPtr()));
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
    if (!mIndicatorSection)
      throw Fmi::Exception(BCP,"The indicator section is missing!");

    if (!mProductSection)
      throw Fmi::Exception(BCP,"The product section is missing!");

    if (!mGridSection)
      throw Fmi::Exception(BCP,"The grid section is missing!");

    if (!mDataSection)
      throw Fmi::Exception(BCP,"The data section is missing!");


    mFilePosition = dataWriter.getWritePosition();

    mIndicatorSection->write(dataWriter);
    mProductSection->write(dataWriter);
    mGridSection->write(dataWriter);

    if (mBitmapSection)
      mBitmapSection->write(dataWriter);  // ToDo: Set product section flags 0x40 to indicate that the bitmap is present

    mDataSection->write(dataWriter);

    dataWriter.write_nTimes('7',4);

    // Updating the size of the message

    UInt64 fPos = dataWriter.getWritePosition();
    mIndicatorSection->setTotalLength((fPos-mFilePosition));
    dataWriter.setWritePosition(mFilePosition);
    mIndicatorSection->write(dataWriter);
    dataWriter.setWritePosition(fPos);
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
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
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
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
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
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
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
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
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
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
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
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
    if (propertyId >= Property::IndicatorSection::FirstProperty  &&  propertyId <= Property::IndicatorSection::LastProperty)
    {
      if (mIndicatorSection)
        return mIndicatorSection->getProperty(propertyId,value);
    }

    if (propertyId >= Property::ProductSection::FirstProperty  &&  propertyId <= Property::ProductSection::LastProperty)
    {
      if (mProductSection)
        return mProductSection->getProperty(propertyId,value);
    }

    if (propertyId >= Property::DataSection::FirstProperty  &&  propertyId <= Property::DataSection::LastProperty)
    {
      if (mDataSection)
        return mDataSection->getProperty(propertyId,value);
    }

    if (propertyId >= Property::GridSection::FirstProperty  &&  propertyId <= Property::GridSection::LastProperty)
    {
      if (mGridSection)
        return mGridSection->getProperty(propertyId,value);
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

    if (mProductSection)
      mProductSection->getProperties(properties);

    if (mDataSection)
      mDataSection->getProperties(properties);

    if (mGridSection)
      mGridSection->getProperties(properties);

    //if (mBitmapSection)
    //  mBitmapSection->getProperties(properties);
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    throw exception;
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

    if (propertyId >= Property::ProductSection::FirstProperty  &&  propertyId <= Property::ProductSection::LastProperty)
    {
      initProductSection();
      return mProductSection->setProperty(propertyId,value);
    }

    if (propertyId >= Property::DataSection::FirstProperty  &&  propertyId <= Property::DataSection::LastProperty)
    {
      initDataSection();
      return mDataSection->setProperty(propertyId,value);
    }

    if (propertyId >= Property::GridSection::FirstProperty  &&  propertyId <= Property::GridSection::LastProperty)
    {
      initGridSection();
      return mGridSection->setProperty(propertyId,value);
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
    if (propertyId >= Property::IndicatorSection::FirstProperty  &&  propertyId <= Property::IndicatorSection::LastProperty)
    {
      initIndicatorSection();
      return mIndicatorSection->setProperty(propertyId,value);
    }

    if (propertyId >= Property::ProductSection::FirstProperty  &&  propertyId <= Property::ProductSection::LastProperty)
    {
      initProductSection();
      return mProductSection->setProperty(propertyId,value);
    }

    if (propertyId >= Property::DataSection::FirstProperty  &&  propertyId <= Property::DataSection::LastProperty)
    {
      initDataSection();
      return mDataSection->setProperty(propertyId,value);
    }

    if (propertyId >= Property::GridSection::FirstProperty  &&  propertyId <= Property::GridSection::LastProperty)
    {
      initGridSection();
      return mGridSection->setProperty(propertyId,value);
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
    exception.addParameter("value",std::to_string(value));
    throw exception;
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
    // If the grid values contains "ParamValueMissing" values then we should use bitmap
    // in ordered to indicate which values are in place.

    uint size = values.size();

    for (uint t=0; t<size; t++)
    {
      if (values[t] == ParamValueMissing)
      {
        // We found a missing value. Let's create a bitmap.

        initBitmapSection();

        // Defining the bitmap for the current values.

        uint bmSize = size /  8 + 1;
        auto *bm = new uchar[bmSize];

        BitArrayWriter bmWriter(bm,size);
        for (uint a=0; a<size; a++)
        {
          if (values[a] == ParamValueMissing)
            bmWriter.writeBit(false);
          else
            bmWriter.writeBit(true);
        }

        // Setting the bitmap data into the BitmapSection. Notice that the this object will release
        // the data that we just allocated.

        mBitmapSection->setBitmapData(bm,bmSize);

        // We should set a flag that indicates that the bitmap is in use.

        mProductSection->setSectionFlags(mProductSection->getSectionFlags() | 0x40);

        // Ending the for -loop

        t = size;
      }
    }

    // Creating the DataSection object if it does not exists.

    initDataSection();

    // Setting the values for the DataSection object.

    if (mDataSection)
      mDataSection->encodeValues(values);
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
    if (mProductSection)
      return mProductSection->getReferenceTime();

    return "";
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns the forecast start time. This is calculated from the reference
    time and other time parameters (=> NormalProduct->parameter()).

        \return   The forecast start time of the current message.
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





/*! \brief The method returns the GRIB version number of the current message.

        \return   The GRIB version number.
*/


uint Message::getGribVersion() const
{
  FUNCTION_TRACE
  try
  {
    return 1;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the GRIB 1 centre identifier.

        \return   The GRIB 1 centre identifier.
*/

uint Message::getGribCentre() const
{
  FUNCTION_TRACE
  try
  {
    if (mProductSection)
      return mProductSection->getCentre();

    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the GRIB 1 sub-centre identifier.

        \return   The GRIB 1 sub-centre identifier.
*/

uint Message::getGribSubCentre() const
{
  FUNCTION_TRACE
  try
  {
    if (mProductSection)
      return mProductSection->getSubCentre();

    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the GRIB 1 processing identifier.

        \return   The GRIB 1 processing identifier.
*/

uint Message::getGribGeneratingProcessIdentifier() const
{
  FUNCTION_TRACE
  try
  {
    if (mProductSection)
      return mProductSection->getGeneratingProcessIdentifier();

    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the GRIB 1 table version.

        \return   The GRIB 1 table version.
*/

uint Message::getGribTableVersion() const
{
  FUNCTION_TRACE
  try
  {
    if (mProductSection)
      return mProductSection->getTableVersion();

    return 0;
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





/*! \brief The method set the data compression method that is used when new grid values are set into
    the place. In other words, the method does not change the compression method of the existing grid values.

        \param compressionMethod  The grid value compression method.
*/

void Message::setGridValueCompressionMethod(ushort compressionMethod)
{
  FUNCTION_TRACE
  try
  {
    initDataSection();
    if (mDataSection)
      mDataSection->setDataDefinition(compressionMethod);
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





/*! \brief The method returns all grid coordinates as a coordinate vector (in original projection).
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
  {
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

        \return  The messages's start position in the grib file.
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
  FUNCTION_TRACE
  try
  {
    return mBitmapSection;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns a shared pointer to the GridSection object. */

GridSect_sptr Message::getGridSection() const
{
  FUNCTION_TRACE
  try
  {
    return mGridSection;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns a shared pointer to the IndicatorSection object. */

IndicatorSect_sptr Message::getIndicatorSection() const
{
  FUNCTION_TRACE
  try
  {
    return mIndicatorSection;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns a pointer to the ProductSection object. */

ProductSect_sptr Message::getProductSection() const
{
  FUNCTION_TRACE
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
  FUNCTION_TRACE
  try
  {
    return mDataSection;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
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




/*! \brief This method calculates the estimated grid position of the the given original
    coordinates. The estimated grid position is returned in the 'grid_i' and 'grid_j' parameters.

        \param x       The original x-coordinate.
        \param y       The original y-coordinate.
        \param grid_i  The returned grid i-position.
        \param grid_j  The returned grid j-position.
        \return        The method returns 'false' if the given coordinates are
                       outside of the grid.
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





/*! \brief The method returns the number of rows used in the original grid.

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





/*! \brief The method returns the number of columns used in the given original grid row.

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





/*! \brief The method reads the grid value directly from simple packed data without a bitmap.

        \param idx      The value index.
        \param value    The returned parameter value.
        \return         True if the value could be read directly.
*/

bool Message::getSimplePackedValueByIndex(int idx,T::ParamValue& value) const
{
  FUNCTION_TRACE
  try
  {
    if (mBitmapSection == nullptr  ||  mBitmapSection->getBitmapDataSizeInBytes() == 0)
    {
      if (mDataSection->getPackingMethod() == PackingMethod::SIMPLE_PACKING)
      {
        //mRequestCounter++;
        if (!mPremapped  &&  memoryMapper.isPremapEnabled())
          premap();

        if (mDataSection->getValueByIndex(idx,value))
        {
          if (mGridFilePtr->hasMemoryMapperError())
          {
            Fmi::Exception exception(BCP,"Memory mapper has set fail flag for the current file!",nullptr);
            exception.addParameter("Filename",mGridFilePtr->getFileName());
            throw exception;
          }
          return true;
        }
      }
    }
    return false;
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
    if (mDataSection == nullptr)
      throw Fmi::Exception(BCP,"The 'mDataSection' attribute points to nullptr!");


    if (decodingFailedRecently(mValueDecodingFailedTime))
    {
      // We have failed to decode parameter values
      return ParamValueMissing;
    }

    int idx = 0;

    if (grid_j >= mRowCount)
      return ParamValueMissing;

    if (grid_i >= mColumnCount &&  !isGridGlobal())
      return ParamValueMissing;

    idx = C_INT((grid_j * mColumnCount) + (grid_i % mColumnCount));

    if (idx < 0)
      return ParamValueMissing;

    T::ParamValue value = 0;
    if (getSimplePackedValueByIndex(idx,value))
      return value;

    if (mCacheKey > 0)
    {
      // Trying to get a memory cached value.

      if (GRID::valueCache.getValue(mCacheKey,idx,value))
      {
        return value;
      }
    }

    T::ParamValue_vec values;
    getGridValueVector(values);
    if ((std::size_t)idx >= values.size())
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

    if (mDataSection == nullptr)
      throw Fmi::Exception(BCP,"The 'mDataSection' attribute points to nullptr!");

    if (decodingFailedRecently(mValueDecodingFailedTime))
    {
      // We have failed to decode parameter values
      return;
    }

    values.reserve(gridPoints.size());


    if ((mBitmapSection == nullptr  ||  mBitmapSection->getBitmapDataSizeInBytes() == 0)  &&  mDataSection->getPackingMethod() == PackingMethod::SIMPLE_PACKING)
    {
      if (!mPremapped  &&  memoryMapper.isPremapEnabled())
        premap();

      getGridValuesByIndex(*this,*mDataSection,mGridFilePtr,gridPoints,mRowCount,mColumnCount,values);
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





/*! \brief The method returns all grid data values (also missing values) as the grid
    would be regular. in the case of an irregular grid, the grid rows are filled so that
    the grid looks like a regular grid.

        \param values   The returned grid values.
*/

void Message::getGridValueVector(T::ParamValue_vec& values) const
{
  FUNCTION_TRACE
  try
  {
    if (mDataSection == nullptr)
      throw Fmi::Exception(BCP,"The 'mDataSection' attribute points to nullptr!");

    if (mGridSection == nullptr)
      throw Fmi::Exception(BCP,"The 'mGridSection' attribute points to nullptr!");

    values.clear();
    if (decodingFailedRecently(mValueDecodingFailedTime))
    {
      // We have tried to decode parameter values, but failed. It does not make
      // sense to try again.
      return;
    }


    if (mCacheKey > 0)
    {
      if (GRID::valueCache.getValues(mCacheKey,values))
        return;
    }

    //auto n = mGridSection->getGridOriginalValueCount();
    auto d = getGridDimensions();

    try
    {
      premap();
      mDataSection->decodeValues(values);
      if (mGridFilePtr->hasMemoryMapperError())
      {
        Fmi::Exception exception(BCP,"Memory mapper has set fail flag for the current file!",nullptr);
        exception.addParameter("Filename",mGridFilePtr->getFileName());
        throw exception;
      }


      if (mDataSection->getPackingMethod() != PackingMethod::SIMPLE_PACKING || (mBitmapSection != nullptr  &&  mBitmapSection->getBitmapDataSizeInBytes() > 0))
        mOrigCacheKey = GRID::valueCache.addValues(values);

      mCacheKey = mOrigCacheKey.load();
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





/*! \brief The method returns the original grid data values. If the grid
    is regular then the 'getGridValueVector()' method returns the same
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
    if (mDataSection == nullptr)
      throw Fmi::Exception(BCP,"The 'mDataSection' attribute points to nullptr!");

    values.clear();
    if (decodingFailedRecently(mValueDecodingFailedTime))
    {
      // We have tried to decode parameter values, but failed. It does not make
      // sense to try again.
      return;
    }

    if (mOrigCacheKey > 0)
    {
      if (GRID::valueCache.getValues(mOrigCacheKey,values))
        return;
    }

    auto d = getGridDimensions();
    try
    {
      premap();
      mDataSection->decodeValues(values);
      if (mGridFilePtr->hasMemoryMapperError())
      {
        Fmi::Exception exception(BCP,"Memory mapper has set fail flag for the current file!",nullptr);
        exception.addParameter("Filename",mGridFilePtr->getFileName());
        throw exception;
      }

      if (mDataSection->getPackingMethod() != PackingMethod::SIMPLE_PACKING || (mBitmapSection != nullptr  &&  mBitmapSection->getBitmapDataSizeInBytes() > 0))
        mOrigCacheKey = GRID::valueCache.addValues(values);

      mCacheKey = mOrigCacheKey.load();
      return;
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
    if (mProductSection != nullptr)
      return static_cast<T::ParamLevel>(mProductSection->getLevel());

    return mParameterLevel;
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns the type of the parameter level.

         \return   The parameter level type (= enum value).
*/

T::ParamLevelId Message::getGridParameterLevelId() const
{
  FUNCTION_TRACE
  try
  {
    if (mProductSection != nullptr)
      return mProductSection->getIndicatorOfTypeOfLevel();

    return 0;
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method initializes the grid's spatial reference that is used for coordinate conversions. */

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





/*! \brief The method returns the forecast type of the current grid.

        \return   The forecast type.
*/

T::ForecastType Message::getForecastType() const
{
  FUNCTION_TRACE
  try
  {
    if (mProductSection)
      return mProductSection->getForecastType();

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
    if (mProductSection)
      return mProductSection->getForecastNumber();

    return -1;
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





/*! \brief The method returns the max size of the grid data expressed in bytes.
 * This value is used if the original data size is too small (because of the
 * error in the grib file */

std::size_t Message::getDataSizeMax() const
{
  FUNCTION_TRACE
  try
  {
    if (mDataSection)
      return mDataSection->getDataSizeMax();

    return 0;
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns the value of the binary scale factor. */

std::int16_t Message::getBinaryScaleFactor() const
{
  FUNCTION_TRACE
  try
  {
    if (mDataSection)
      return mDataSection->getBinaryScaleFactor();

    return 0;
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns the value of the decimal scale factor. */

std::int16_t Message::getDecimalScaleFactor() const
{
  FUNCTION_TRACE
  try
  {
    if (mProductSection)
      return mProductSection->getDecimalScaleFactor();

    return 0;
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns the reference value of the grid data. */

std::float_t Message::getReferenceValue() const
{
  FUNCTION_TRACE
  try
  {
    if (mDataSection)
      return mDataSection->getReferenceValue();

    return 0;
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns the number of bits used per grid value. */

std::uint8_t Message::getBitsPerValue() const
{
  FUNCTION_TRACE
  try
  {
    if (mDataSection)
      return mDataSection->getBitsPerValue();

    return 0;
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





/*! \brief The method returns the grid decoding flags. */

std::uint8_t Message::getFlags() const
{
  FUNCTION_TRACE
  try
  {
    if (mDataSection)
      return mDataSection->getFlags();

    return 0;
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Operation failed!",nullptr);
    exception.addParameter("Message index",Fmi::to_string(mMessageIndex));
    throw exception;
  }
}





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

    if (mProductSection)
      mProductSection->print(stream,level+1,optionFlags);

    if (mGridSection)
      mGridSection->print(stream,level+1,optionFlags);

    if (mBitmapSection)
      mBitmapSection->print(stream,level+1,optionFlags);

    if (mDataSection)
    {
      mDataSection->print(stream,level+1,optionFlags);

      if (optionFlags &  GRID::PrintFlag::data)
      {
        T::ParamValue_vec values;
        getGridValueVector(values);

        printCornerValues(stream,level,values,mGridSection->getGridRowCount(),mGridSection->getGridColumnCount());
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


}  // namespace GRIB1
}  // namespace SmartMet
