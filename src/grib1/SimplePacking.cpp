#include "SimplePacking.h"
#include <macgyver/Exception.h>
#include <cmath>
#include <macgyver/StringConversion.h>
#include <macgyver/FastMath.h>
#include <cstring>
#include <ostream>
#include <string>
#include <vector>
#include "Message.h"
#include "../common/GeneralFunctions.h"
#include "../common/BitArrayWriter.h"
#include "../common/BitArrayReader.h"
#include "../common/Dimensions.h"
#include "../common/MemoryReader.h"
#include "DataDefinition.h"
#include "DataSection.h"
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

const int bitmask[] = {128, 64, 32, 16, 8, 4, 2, 1};


/*! \brief The constructor of the class. */

SimplePacking::SimplePacking()
{
  try
  {
    mNumOfValues = 0;
    mData = nullptr;
    mDataSize = 0;
    mBinaryScaleFactor = 0;
    mDecimalScaleFactor = 0;
    mReferenceValue = 0;
    mBitsPerValue = 0;
    mInitialized = false;
    mEfac = 0;
    mDfac = 0;
    mRDfac = 0;
    mEDfac = 0;

  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The copy constructor of the class. */

SimplePacking::SimplePacking(const SimplePacking& other)
:DataDefinition(other)
{
  try
  {
    mNumOfValues = 0;
    mData = nullptr;
    mDataSize = 0;
    mBinaryScaleFactor = 0;
    mDecimalScaleFactor = 0;
    mReferenceValue = 0;
    mBitsPerValue = 0;
    mInitialized = false;
    mEfac = other.mEfac;
    mDfac = other.mDfac;
    mRDfac = other.mRDfac;
    mEDfac = other.mEDfac;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The destructor of the class. */

SimplePacking::~SimplePacking()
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





/*! \brief The method returns the packing method identifier (simple packing). */

PackingMethod SimplePacking::getPackingMethod() const
{
  try
  {
    return PackingMethod::SIMPLE_PACKING;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method creates a new SimplePacking instance copying the current state. */

DataDefinition* SimplePacking::createDataDefinition() const
{
  try
  {
    return (DataDefinition*) new SimplePacking(*this);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method initializes the packing parameters from the given message. */

void SimplePacking::init(Message *message) const
{
  try
  {
    // The objects are shared by the request threads: only one of them initializes
    std::lock_guard<std::recursive_mutex> lock(lazyInitMutex);

    if (mInitialized)
      return;

    mNumOfValues = message->getGridOriginalValueCount();
    mData = message->getDataPtr();
    mDataSize = message->getDataSize();
    mBinaryScaleFactor = message->getBinaryScaleFactor();
    mDecimalScaleFactor = message->getDecimalScaleFactor();
    mReferenceValue = message->getReferenceValue();
    mBitsPerValue = message->getBitsPerValue();

    mEfac = std::pow(2.0, mBinaryScaleFactor);
    mDfac = std::pow(10, -mDecimalScaleFactor);
    mRDfac = mReferenceValue * mDfac;
    mEDfac = mEfac * mDfac;

    std::size_t ss = ((mNumOfValues * mBitsPerValue) / 8) + 1;
    if (mDataSize < ss)
      mDataSize = message->getDataSizeMax();

    mInitialized = true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the decoded value at the given index. */

bool SimplePacking::getValueByIndex(Message *message,uint index,T::ParamValue& value) const
{
  try
  {
    //T::Data_ptr bitmap = message->getBitmapDataPtr();
    //if (bitmap != nullptr && (bitmap[index / 8] & bitmask[index % 8]) == 0)
    //  return false;

    if (message->getDataPtr() == nullptr || message->getDataSize() == 0)
    {
      if (!mBitsPerValue)
      {
        // If 'bitsPerValue' is zero then all values are same as the reference value
        value = mReferenceValue;
        return true;
      }

      return false;
    }

    if (index >= message->getGridOriginalValueCount())
      return false;

    if (!mInitialized)
      init(message);

    if (!mBitsPerValue)
    {
      // If 'bitsPerValue' is zero then all values are same as the reference value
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
      MemoryReader memoryReader(mData,mDataSize);
      memoryReader.setReadPosition(index * b);
      switch (b)
      {
        case 1:
          X = memoryReader.read_uint8();
          break;

        case 2:
          X = memoryReader.read_uint16();
          break;

        case 3:
          X = memoryReader.read_uint24();
          break;

        case 4:
          X = memoryReader.read_uint32();
          break;
        default:
          break;
      }
    }

    double Y = mRDfac + X * mEDfac;

    if (!std::isfinite(Y) || (Y >= 9998.5 && Y < 9999.5))
      value = ParamValueMissing;
    else
      value = Y;

    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





namespace
{

/*! \brief Appends the scaled value, or ParamValueMissing if the value is the GRIB1 missing value 9999. */

inline void addScaledValue(T::ParamValue_vec& decodedValues,double Y)
{
  if (!std::isfinite(Y) || (Y >= 9998.5 && Y < 9999.5))
    decodedValues.emplace_back(ParamValueMissing);
  else
    decodedValues.emplace_back(Y);
}





/*! \brief Decodes numOfValues packed values using the given packed value reader, skipping the
    values whose bitmap bit is not set. */

template <class ReadValue>
void decodeScaledValues(std::size_t numOfValues,T::Data_ptr bitmap,double RDfac,double EDfac,T::ParamValue_vec& decodedValues,ReadValue readValue)
{
  if (bitmap == nullptr)
  {
    for (std::uint32_t i = 0; i < numOfValues; i++)
    {
      uint X = readValue();
      addScaledValue(decodedValues,RDfac + X * EDfac);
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
      uint X = readValue();
      addScaledValue(decodedValues,RDfac + X * EDfac);
    }
  }
}

}  // namespace





/*! \brief The method decodes the simple-packed values from the message data. */

void SimplePacking::decodeValues(Message *message,T::ParamValue_vec& decodedValues) const
{
  try
  {
    std::size_t numOfValues = message->getGridOriginalValueCount();
    T::Dimensions dimensions = message->getGridDimensions();
    T::Data_ptr data = message->getDataPtr();
    std::size_t dataSize = message->getDataSize();
    T::Data_ptr bitmap = message->getBitmapDataPtr();
    std::size_t bitmapSizeInBytes = message->getBitmapDataSizeInBytes();
    std::int16_t binaryScaleFactor = message->getBinaryScaleFactor();
    std::int16_t decimalScaleFactor = message->getDecimalScaleFactor();
    std::float_t referenceValue = message->getReferenceValue();
    std::uint8_t bitsPerValue = message->getBitsPerValue();

    // Vector to return
    decodedValues.clear();
    decodedValues.reserve(numOfValues);


    if (numOfValues == 0)
      return;

    if (bitmap != nullptr  &&  numOfValues > (bitmapSizeInBytes*8))
    {
      Fmi::Exception exception(BCP,"The bitmap does not contain enough bits!");
      exception.addParameter("Number of values",Fmi::to_string(numOfValues));
      exception.addParameter("MaxBits in bitmap",Fmi::to_string(bitmapSizeInBytes*8));
      throw exception;
    }


    if (!bitsPerValue)
    {
      // If 'bitsPerValue' is zero then all values are same as the reference value
      for (std::uint32_t i = 0; i < numOfValues; i++)
      {
        if (bitmap != nullptr && (bitmap[i / 8] & bitmask[i % 8]) == 0)
        {
          decodedValues.emplace_back(ParamValueMissing);
        }
        else
        {
          decodedValues.emplace_back(referenceValue);
        }
      }
      return;
    }

    // Reference value R, IEEE 32-bit floating point value
    // TODO: GRIB1 USES IBM-FLOATS INSTEAD OF IEEE-754!!!!!
    double R = referenceValue;

    // Binary scale factor E, possibly negative
    std::int16_t E = binaryScaleFactor;

    // Decimal scale factor D, possibly negative
    std::int16_t D = decimalScaleFactor;

    const double Efac = std::pow(2.0, E);
    const double Dfac = std::pow(10, -D);

    const double RDfac = R * Dfac;
    const double EDfac = Efac * Dfac;

    // Note: It would be nice to just read a full 64-bit value and shift it all at once.
    // However, the data section is only guaranteed to be followed by the 4 bytes of an
    // End section. If we are extremely unlucky, the minimum one byte required by the
    // packed value plus the 4 bytes of the End section are very close to a memory block
    // mapped to the program, and reading the 3 extra bytes could in theory cause a
    // segmentation fault. If not, we'd get a bus error. However, assuming that the have
    // validated the message, we know there should be at least 8+32 = 40 bits left in
    // the memory mapped file.
    // For now we'll settle for the safe option of reading one byte at a time.
    // TODO: Optimize for speed.

    uint a = bitsPerValue % 8;

    if (a != 0)
    {
      BitArrayReader bitArrayReader(data,dataSize*8);

      decodeScaledValues(numOfValues,bitmap,RDfac,EDfac,decodedValues,[&bitArrayReader,bitsPerValue]() {
        uint X = 0;
        bitArrayReader.readBits(bitsPerValue,X);
        return X;
      });
    }
    else
    {
      uint b = bitsPerValue / 8;
      MemoryReader memoryReader(data,dataSize);
      switch (b)
      {
        case 1:
          decodeScaledValues(numOfValues,bitmap,RDfac,EDfac,decodedValues,[&memoryReader]() -> uint { return memoryReader.read_uint8(); });
          break;

        case 2:
          decodeScaledValues(numOfValues,bitmap,RDfac,EDfac,decodedValues,[&memoryReader]() -> uint { return memoryReader.read_uint16(); });
          break;

        case 3:
          decodeScaledValues(numOfValues,bitmap,RDfac,EDfac,decodedValues,[&memoryReader]() -> uint { return memoryReader.read_uint24(); });
          break;

        case 4:
          decodeScaledValues(numOfValues,bitmap,RDfac,EDfac,decodedValues,[&memoryReader]() -> uint { return memoryReader.read_uint32(); });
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





/*! \brief The method encodes the given values using simple packing into the message data. */

void SimplePacking::encodeValues(Message *message,T::ParamValue_vec& values)
{
  try
  {
    std::int16_t binaryScaleFactor = message->getBinaryScaleFactor();
    std::int16_t decimalScaleFactor = message->getDecimalScaleFactor();
    std::uint8_t bitsPerValue = message->getBitsPerValue();

    uint valueCount = 0;
    uint missingCount = 0;
    T::ParamValue minValue = ParamValueMissing;
    T::ParamValue maxValue = ParamValueMissing;

    for (float & value : values)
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


    std::int16_t E = binaryScaleFactor;
    std::int16_t D = decimalScaleFactor;

    // The values are decoded as (R + X * 2^E) * 10^-D, so the reference value is the
    // smallest value scaled by 10^D.

    // The reference value is stored as an IBM float, which has 21-24 significant bits. The
    // values are packed with the value the file will have, or they would all be decoded with
    // another reference value than they were packed with. It must not be above the smallest
    // scaled value, or the smallest values would be packed as negative numbers.

    double scaledMinValue = C_DOUBLE(minValue) * std::pow(10.0, D);
    std::float_t referenceValue = ibmFloatFloor(scaledMinValue);
    double R = referenceValue;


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
        R = ibmFloatRound(minValue);
    }
    else
    {
      bits = bitsPerValue;
    }

    if (missingCount > 0)
    {
      // Bitmap required
    }


    const double Efac = std::pow(2.0, E);
    const double Dfac = std::pow(10, -D);

    const double RDfac = R * Dfac;
    const double EDfac = Efac * Dfac;

    const UInt64 maxPackedValue = (bits < 64 ? (C_UINT64(1) << bits) - 1 : ~C_UINT64(0));

    uint totalBits = (valueCount * bits);

    uint dataSize = totalBits / 8;
    //if ((totalBits % 8) != 0)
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

    if (dataSection)
    {
      dataSection->setData(data,dataSize);
      dataSection->setReferenceValue(R);
      dataSection->setBitsPerValue(bits);
    }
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

void SimplePacking::print(std::ostream& stream,uint level,uint /*optionFlags*/) const
{
  try
  {
    stream << space(level) << "SimplePacking\n";
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}


}  // namespace GRIB1
}  // namespace SmartMet
