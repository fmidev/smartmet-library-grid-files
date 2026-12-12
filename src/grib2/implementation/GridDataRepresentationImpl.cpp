#include "GridDataRepresentationImpl.h"
#include <macgyver/Exception.h>
#include <cstring>
#include <limits>
#include <string>
#include <vector>
#include "../../common/GeneralFunctions.h"
#include "../../common/BitArrayWriter.h"
#include "../../common/MemoryReader.h"
#include "../Message.h"
#include "../../common/BitArrayReader.h"
#include "../DataSection.h"
#include "../RepresentationSection.h"
#include "../definition/GridDataRepresentation.h"
#include "../definition/PackingSettings.h"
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

const int bitmask[] = {128, 64, 32, 16, 8, 4, 2, 1};


/*! \brief The constructor of the class. */

GridDataRepresentationImpl::GridDataRepresentationImpl()
{
  try
  {
    mData = nullptr;
    mDataSize = 0;
    mBitmap = nullptr;
    mBinaryScaleFactor = 0;
    mDecimalScaleFactor = 0;
    mReferenceValue = 0;
    mBitsPerValue = 0;
    mEfac = 0;
    mDfac = 0;
    mRDfac = 0;
    mEDfac = 0;
    mInitialized = false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The copy constructor of the class. */

GridDataRepresentationImpl::GridDataRepresentationImpl(const GridDataRepresentationImpl& other)
:GridDataRepresentation(other)
{
}





/*! \brief The destructor of the class. */

GridDataRepresentationImpl::~GridDataRepresentationImpl()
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





/*! \brief The method creates a duplicate of the current object. */

RepresentationDefinition* GridDataRepresentationImpl::createRepresentationDefinition() const
{
  try
  {
    return (RepresentationDefinition*) new GridDataRepresentationImpl(*this);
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

void GridDataRepresentationImpl::read(MemoryReader& memoryReader)
{
  try
  {
    GridDataRepresentation::read(memoryReader);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Initializes cached decoding parameters from the message packing settings. */

void GridDataRepresentationImpl::init(Message *message) const
{
  try
  {
    // The objects are shared by the request threads: only one of them initializes
    std::lock_guard<std::recursive_mutex> lock(lazyInitMutex);
    if (mInitialized)
      return;

    mData = message->getDataPtr();
    mDataSize = message->getDataSize();
    mBinaryScaleFactor = *(mPacking.getBinaryScaleFactor());
    mDecimalScaleFactor = *(mPacking.getDecimalScaleFactor());
    mReferenceValue = mPacking.getReferenceValue();
    mBitsPerValue = *(mPacking.getBitsPerValue());

    mEfac = std::pow(2.0, mBinaryScaleFactor);
    mDfac = std::pow(10, -mDecimalScaleFactor);
    mRDfac = mReferenceValue * mDfac;
    mEDfac = mEfac * mDfac;

    mBitmap = message->getBitmapDataPtr();

    mInitialized = true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Decodes a single grid value at the given linear index from the packed data. */

bool GridDataRepresentationImpl::getValueByIndex(Message *message,uint index,T::ParamValue& value) const
{
  try
  {
    if (!mInitialized)
      init(message);

    if (mBitmap != nullptr &&  (mBitmap[index / 8] & bitmask[index % 8]) == 0)
      return false;

    if (mData == nullptr || mDataSize == 0)
    {
      if (!mBitsPerValue)
      {
        value = mReferenceValue;
        return true;
      }

      return false;
    }


    // If 'bitsPerValue' is zero then all values are same as the reference value

    if (!mBitsPerValue)
    {
      value = mReferenceValue;
      return true;
    }

    uint X = 0;
    uint a = mBitsPerValue % 8;

    if (a != 0)
    {
      BitArrayReader bitArrayReader(mData,mDataSize*8);
      bitArrayReader.setReadPosition(index*mBitsPerValue);
      bitArrayReader.readBits(mBitsPerValue,X);
    }
    else
    {
      uint b = mBitsPerValue / 8;
      //MemoryReader memoryReader(mData,mDataSize);
      //memoryReader.setReadPosition(index * b);
      switch (b)
      {
        case 1:
          X = read_uint8(mData,mDataSize,index * b);
          break;

        case 2:
          X = read_uint16(mData,mDataSize,index * b);
          break;

        case 3:
          X = read_uint24(mData,mDataSize,index * b);
          break;

        case 4:
          X = read_uint32(mData,mDataSize,index * b);
          break;
        default:
          break;
      }
    }

    value = (mRDfac + X * mEDfac);
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





namespace
{

/*! \brief Sets all values to the reference value, or to ParamValueMissing where the bitmap bit is not set. */

void fillReferenceValues(std::size_t numOfValues,T::Data_ptr bitmap,double R,T::ParamValue_vec& decodedValues)
{
  for (std::uint32_t i = 0; i < numOfValues; i++)
  {
    if (bitmap != nullptr && (bitmap[i / 8] & bitmask[i % 8]) == 0)
    {
      decodedValues.emplace_back(ParamValueMissing);
    }
    else
    {
      decodedValues.emplace_back(R);
    }
  }
}





/*! \brief Decodes numOfValues packed values using the given packed value reader, inserting
    ParamValueMissing where the bitmap bit is not set. */

template <class ReadValue>
void decodeScaledValues(std::size_t numOfValues,T::Data_ptr bitmap,double RDfac,double EDfac,T::ParamValue_vec& decodedValues,ReadValue readValue)
{
  if (bitmap == nullptr)
  {
    for (std::uint32_t i = 0; i < numOfValues; i++)
    {
      UInt64 X = readValue();

      // Output the calculated value
      double Y = RDfac + X * EDfac;
      decodedValues.emplace_back(Y);
    }
    return;
  }

  for (std::uint32_t i = 0; i < numOfValues; i++)
  {
    if ((bitmap[i / 8] & bitmask[i % 8]) == 0)
    {
      decodedValues.emplace_back(ParamValueMissing);
    }
    else
    {
      UInt64 X = readValue();

      // Output the calculated value
      double Y = RDfac + X * EDfac;
      decodedValues.emplace_back(Y);
    }
  }
}

}  // namespace





/*! \brief Decodes all grid values of the message and writes them into the output vector. */

void GridDataRepresentationImpl::decodeValues(Message *message,T::ParamValue_vec& decodedValues) const
{
  try
  {
    std::size_t numOfValues = message->getGridOriginalValueCount();
    T::Data_ptr data = message->getDataPtr();
    std::size_t dataSize = message->getDataSize();
    T::Data_ptr bitmap = message->getBitmapDataPtr();

    if (numOfValues == 0)
      return;

    // Guard against a bitmap shorter than the grid implies: every bitmap[i/8] read below
    // uses i in [0,numOfValues), so the bitmap must hold at least ceil(numOfValues/8) bytes.
    if (bitmap != nullptr)
    {
      std::size_t bitmapSizeInBytes = message->getBitmapDataSizeInBytes();
      if (bitmapSizeInBytes < (numOfValues + 7) / 8)
        throw Fmi::Exception(BCP,"GRIB2 bitmap is too short for the declared value count!");
    }

    // Vector to return
    decodedValues.clear();
    decodedValues.reserve(numOfValues);

    // Reference value R, IEEE 32-bit floating point value
    double R = mPacking.getReferenceValue();

    auto bits_per_value = mPacking.getBitsPerValue();
    if (!bits_per_value  ||  *bits_per_value == 0 ||  data == nullptr || dataSize == 0)
    {
      // If 'bitsPerValue' is zero then all values are same as the reference value
      fillReferenceValues(numOfValues,bitmap,R,decodedValues);
      return;
    }

    // Number of bits per value
    unsigned int nbits = *bits_per_value;

    //printf("BITS PER VALUE %u  DATASIZE %ld  NumOfValues %ld\n",nbits,dataSize,numOfValues);

    // Binary scale factor E, possibly negative
    std::int16_t E = (mPacking.getBinaryScaleFactor() ? *mPacking.getBinaryScaleFactor() : 0);

    // Decimal scale factor D, possibly negative
    std::int16_t D = (mPacking.getDecimalScaleFactor() ? *mPacking.getDecimalScaleFactor() : 0);

    // Optimization: (R + X * Efac) * Dfac = RDfac + X * EDFac

    const double Efac = std::pow(2.0, E);
    const double Dfac = std::pow(10, -D);

    const double RDfac = R * Dfac;
    const double EDfac = Efac * Dfac;

    uint a = nbits % 8;

    if (a != 0)
    {
      BitArrayReader bitArrayReader(data,dataSize*8);

      if (bitmap == nullptr)
      {
        decodeScaledValues(numOfValues,bitmap,RDfac,EDfac,decodedValues,[&bitArrayReader,nbits]() {
          UInt64 X = 0;
          bitArrayReader.readBits(nbits,X);
          return X;
        });
      }
      else
      {
        decodeScaledValues(numOfValues,bitmap,RDfac,EDfac,decodedValues,[&bitArrayReader,nbits]() {
          UInt64 X = 0;
          try
          {
            bitArrayReader.readBits(nbits,X);
          }
          catch (...)
          {
            //printf("READ VALUE %u/%u\n",i,numOfValues);
            throw Fmi::Exception(BCP,"Operation failed!",nullptr);
          }
          return X;
        });
      }
    }
    else
    {
      uint b = nbits / 8;
      MemoryReader memoryReader(data,dataSize);

      switch (b)
      {
        case 1:
          decodeScaledValues(numOfValues,bitmap,RDfac,EDfac,decodedValues,[&memoryReader]() -> UInt64 { return memoryReader.read_uint8(); });
          break;

        case 2:
          decodeScaledValues(numOfValues,bitmap,RDfac,EDfac,decodedValues,[&memoryReader]() -> UInt64 { return memoryReader.read_uint16(); });
          break;

        case 3:
          decodeScaledValues(numOfValues,bitmap,RDfac,EDfac,decodedValues,[&memoryReader]() -> UInt64 { return memoryReader.read_uint24(); });
          break;

        case 4:
          decodeScaledValues(numOfValues,bitmap,RDfac,EDfac,decodedValues,[&memoryReader]() -> UInt64 { return memoryReader.read_uint32(); });
          break;
        default:
          break;
      }
    }

  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





namespace
{

/*! \brief Counts the valid and missing values and finds the value range of the valid values. */

void scanValueRange(const T::ParamValue_vec& values,uint& valueCount,uint& missingCount,T::ParamValue& minValue,T::ParamValue& maxValue)
{
  for (const float & value : values)
  {
    if (value != ParamValueMissing)
    {
      if (minValue == ParamValueMissing || (value < minValue))
      {
        minValue = value;
      }

      if (maxValue == ParamValueMissing || (value > maxValue))
      {
        maxValue = value;
      }
      valueCount++;
    }
    else
    {
      missingCount++;
    }
  }
}

}  // namespace



/*! \brief Encodes the given grid values into the packed data buffer of the message. */

void GridDataRepresentationImpl::encodeValues(Message *message,T::ParamValue_vec& values)
{
  try
  {
    T::Int16_opt binaryScaleFactor = 0;
    T::Int16_opt decimalScaleFactor = 0;
    binaryScaleFactor = mPacking.getBinaryScaleFactor();
    decimalScaleFactor = mPacking.getDecimalScaleFactor();
    auto bitsPerValue = mPacking.getBitsPerValue();


    uint valueCount = 0;
    uint missingCount = 0;
    T::ParamValue minValue = ParamValueMissing;
    T::ParamValue maxValue = ParamValueMissing;

    scanValueRange(values,valueCount,missingCount,minValue,maxValue);

    std::int16_t E = 0;
    if (binaryScaleFactor)
      E =  *binaryScaleFactor;

    std::int16_t D = 0;
    if (decimalScaleFactor)
      D = *decimalScaleFactor;

    // The values are decoded as (R + X * 2^E) * 10^-D, so the reference value is the
    // smallest value scaled by 10^D.

    // The reference value is stored as a float: it must not be rounded above the smallest
    // scaled value, or the smallest values would be packed as negative numbers.

    double scaledMinValue = C_DOUBLE(minValue) * std::pow(10.0, D);
    float referenceValue = scaledMinValue;
    if (C_DOUBLE(referenceValue) > scaledMinValue)
      referenceValue = std::nextafter(referenceValue,-std::numeric_limits<float>::infinity());
    float R = referenceValue;


    uint bits = 0;

    if (!bitsPerValue)
    {
      // The biggest packed value must fit into the bits

      // (counted from the reference value, which may be below the smallest scaled value)

      double diff = C_DOUBLE(maxValue) - C_DOUBLE(minValue);
      UInt64 valuesInRange = 0;
      if (diff > 0)
        valuesInRange = C_UINT64(std::ceil((C_DOUBLE(maxValue) * std::pow(10.0, D) - C_DOUBLE(referenceValue)) / std::pow(2.0, E)));

      while (bits < 63  &&  (C_UINT64(1) << bits) <= valuesInRange)
        bits++;

      // A constant field is decoded as its reference value without the decimal scaling

      if (bits == 0)
        R = minValue;
    }
    else
    {
      bits = (*bitsPerValue);
    }


    if (missingCount > 0)
    {
      // Bitmap required
    }

    // Doubles: the float values lose the precision of the packing when it is finer than theirs
    const double Efac = std::pow(2.0, E);
    const double Dfac = std::pow(10.0, -D);

    const double RDfac = C_DOUBLE(R) * Dfac;
    const double EDfac = Efac * Dfac;

    const UInt64 maxPackedValue = (bits < 64 ? (C_UINT64(1) << bits) - 1 : ~C_UINT64(0));

    uint totalBits = (valueCount * bits);

    uint dataSize = totalBits / 8;
    if ((totalBits % 8) != 0)
      dataSize++;

    auto *data = new uchar[dataSize];
    memset(data,0,dataSize);
    BitArrayWriter bitArrayWriter(data,totalBits);

    for (float & value : values)
    {
      if (value != ParamValueMissing)
      {
        double Y = value;
        double X = (Y - RDfac) / EDfac;

        // A packed value is never negative and fits into the bits
        UInt64 v = 0;
        if (X > 0)
          v = C_UINT64(round(X));
        if (bits < 64  &&  v > maxPackedValue)
          v = maxPackedValue;
        bitArrayWriter.writeBits(bits,v);
      }
    }

    DataSect_sptr dataSection = message->getDataSection();

    if (!dataSection)
    {
      auto *section = new DataSection();
      section->setMessagePtr(message);
      section->setData(data,dataSize);
      message->setDataSection(section);
    }
    else
    {
      dataSection->setData(data,dataSize);
    }

    RepresentSect_sptr repSect = message->getRepresentationSection();
    if (repSect)
      repSect->setNumberOfValues(values.size());


    mPacking.setReferenceValue(R);
    mPacking.setBinaryScaleFactor(E);
    mPacking.setDecimalScaleFactor(D);
    mPacking.setBitsPerValue(bits);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}



}
}
