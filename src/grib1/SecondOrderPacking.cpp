#include "SecondOrderPacking.h"
#include <macgyver/Exception.h>
#include <vector>
#include <memory>
#include <ostream>
#include <string>
#include "DataSection.h"
#include "Message.h"
#include "../common/GeneralFunctions.h"
#include "../common/BitArrayReader.h"
#include "../common/MemoryReader.h"
#include "DataDefinition.h"


namespace SmartMet
{
namespace GRIB1
{


/*! \brief The constructor of the class. */

SecondOrderPacking::SecondOrderPacking()
{
  try
  {
    mN1 = 0;
    mExtendedFlags = 0;
    mN2 = 0;
    mP1 = 0;
    mP2 = 0;
    mExtraValues = 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The copy constructor of the class. */

SecondOrderPacking::SecondOrderPacking(const SecondOrderPacking& other)
:DataDefinition(other)
{
  try
  {
    mN1 = other.mN1;
    mExtendedFlags = other.mExtendedFlags;
    mN2 = other.mN2;
    mP1 = other.mP1;
    mP2 = other.mP2;
    mExtraValues = other.mExtraValues;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The destructor of the class. */

SecondOrderPacking::~SecondOrderPacking() = default;





/*! \brief The method creates a new SecondOrderPacking instance copying the current state. */

DataDefinition* SecondOrderPacking::createDataDefinition() const
{
  try
  {
    return (DataDefinition*) new SecondOrderPacking(*this);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the packing method identifier (second order packing). */

PackingMethod SecondOrderPacking::getPackingMethod() const
{
  try
  {
    return PackingMethod::SECOND_ORDER_PACKING;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method reads and initializes all data related to the current object.

        \param memoryReader  This object controls the access to the memory mapped file.
*/

void SecondOrderPacking::read(MemoryReader& memoryReader)
{
  try
  {
    memoryReader >> mN1;
    memoryReader >> mExtendedFlags;
    memoryReader >> mN2;
    memoryReader >> mP1;
    memoryReader >> mP2;
    memoryReader >> mExtraValues;

    // The rest of the information is stored to dataSection.mDataPtr, which
    // is delivered to the decodeValues() method when needed.
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method writes all data related to the current object into the data stream.

        \param dataWriter  The data stream object.
*/

void SecondOrderPacking::write(DataWriter& /*dataWriter*/)
{
  try
  {
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





namespace
{

/*! \brief Unpacks the second order values of all groups starting at the index c. */

void unpackGroupValues(BitArrayReader& bitArrayReader,uint numberOfGroups,const std::vector<uint>& valueSize,const std::vector<uint>& groupLength,const std::vector<uint>& groupValue,double *dataValues,uint& c)
{
  for (uint g=0; g<numberOfGroups; g++)
  {
    if (valueSize[g] > 0)
    {
      for (uint t=0; t<groupLength[g]; t++)
      {
        uint val = 0;
        bitArrayReader.readBits(valueSize[g],val);
        val += groupValue[g];
        dataValues[c] = val;
        c++;
      }
    }
    else
    {
      for (uint t=0; t<groupLength[g]; t++)
      {
        dataValues[c] = groupValue[g];
        c++;
      }
    }
  }
}





/*! \brief Reverses the spatial differencing of the given order in place. */

void undoSpatialDifferencing(double *dataValues,std::size_t numOfValues,uint orderOfSPD,double bias)
{
  switch (orderOfSPD)
  {
    case 1:
    {
      for (uint n=1; n<numOfValues; n++)
      {
        dataValues[n] = dataValues[n] + bias;
        dataValues[n] = dataValues[n] + dataValues[n-1];
      }
    }
    break;

    case 2:
    {
      for (uint n=2; n<numOfValues; n++)
      {
        dataValues[n] = dataValues[n] + bias;
        dataValues[n] = dataValues[n] + (2 * dataValues[n-1]) - dataValues[n-2];
      }
    }
    break;

    case 3:
    {
      double y = dataValues[2] - dataValues[1];
      double z = y-(dataValues[1]-dataValues[0]);
      double w = dataValues[2];
      for (uint n=3; n<numOfValues; n++)
      {
        z += dataValues[n] + bias;
        y += z;
        w += y;
        dataValues[n] = w;
      }
    }
    break;
    default:
      break;
  }
}





/*! \brief Reverses every second complete row of nx values, starting from the second row. */

void reverseBoustrophedonicRows(double *dataValues,std::size_t numOfValues,uint nx)
{
  uint count = nx;

  // Only complete rows can be reversed
  while (nx > 0 && count + nx <= numOfValues)
  {
    uint left = 0;
    uint right = nx-1;
    for (uint i=0; i<nx/2; i++)
    {
      double tmp = dataValues[count+left];
      dataValues[count+left] = dataValues[count+right];
      dataValues[count+right] = tmp;

      right--;
      left++;
    }
    count += nx*2;
  }
}

}  // namespace





/*! \brief The method decodes the second-order packed values from the message data. */

void SecondOrderPacking::decodeValues(Message *message,T::ParamValue_vec& decodedValues) const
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
    std::uint16_t decimalScaleFactor = message->getDecimalScaleFactor();
    std::float_t referenceValue = message->getReferenceValue();
    std::uint8_t bitsPerValue = message->getBitsPerValue();
    std::uint8_t flags = message->getFlags();

    if (data == nullptr)
      return;
      //throw Fmi::Exception(BCP,"The 'data' pointer points to nullptr!");

    // The documentation of this packing method is just terrible. The basic idea
    // of this packing method should be close to grib2 complex packing, but still
    // there are some issues that are not clear at all.

    // Octet 14 always holds the extended flags of second order packing. ecCodes writes them
    // without setting the "additional flags" bit 4 of octet 4 and also decodes them regardless
    // of it, so the bit is not required here either. With no extended flags set none of the
    // supported variants below matches and the field is rejected as before.
    if (!(flags & AdditionalFlags) && mExtendedFlags == 0)
      throw Fmi::Exception(BCP,"Second order packing without extended flags is not supported!");

    bool secondOrderOfDifferentWidth = (mExtendedFlags & DifferentValueWidths) != 0;
    bool matrixOfValues = (mExtendedFlags & MatrixOfValues) != 0;
    bool secondaryBitmapPresent = (mExtendedFlags & SecondaryBitmapsPresent) != 0;
    bool generalExtended2ordr = (mExtendedFlags & GeneralExtendedPacking) != 0;
    // bool boustrophedonic = (mExtendedFlags & BoustrophedonicOrdering) != 0;
    bool plusOneinOrdersOfSPD = (mExtendedFlags & SpatialDifferencingPlus1) != 0;
    bool twoOrdersOfSPD = (mExtendedFlags & SpatialDifferencingPlus2) != 0;

    if (matrixOfValues)
      throw Fmi::Exception(BCP,"Matrix of values not supported!");

    if (secondOrderOfDifferentWidth  &&  !secondaryBitmapPresent  && !generalExtended2ordr)
    {
      decodeValues_rowByRow(numOfValues,dimensions,data,dataSize,bitmap,bitmapSizeInBytes,
          binaryScaleFactor,decimalScaleFactor,referenceValue,bitsPerValue,flags,decodedValues);
    }

    if (!secondOrderOfDifferentWidth  &&  secondaryBitmapPresent  &&  !generalExtended2ordr)
    {
      decodeValues_constantWidth(numOfValues,dimensions,data,dataSize,bitmap,bitmapSizeInBytes,
          binaryScaleFactor,decimalScaleFactor,referenceValue,bitsPerValue,flags,decodedValues);
    }


    if (secondOrderOfDifferentWidth  &&  secondaryBitmapPresent  &&  !generalExtended2ordr)
    {
      decodeValues_differentWidth(numOfValues,dimensions,data,dataSize,bitmap,bitmapSizeInBytes,
          binaryScaleFactor,decimalScaleFactor,referenceValue,bitsPerValue,flags,decodedValues);
    }

    if (secondOrderOfDifferentWidth  &&  !secondaryBitmapPresent  &&  generalExtended2ordr)
    {
      // The order of the spatial differencing is 0..3 according to the "plus one" and
      // "plus two" flags.
      uint orderOfSPD = 0;
      if (plusOneinOrdersOfSPD)
        orderOfSPD += 1;
      if (twoOrdersOfSPD)
        orderOfSPD += 2;

      decodeValues_SPD(numOfValues,dimensions,data,dataSize,bitmap,bitmapSizeInBytes,
          binaryScaleFactor,decimalScaleFactor,referenceValue,bitsPerValue,flags,decodedValues,orderOfSPD);
      return;
    }

    throw Fmi::Exception(BCP,"Not supported!");
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method decodes second-order packed values row by row. */

void SecondOrderPacking::decodeValues_rowByRow(
    std::size_t /*numOfValues*/,
    const T::Dimensions& /*dimensions*/,
    T::Data_ptr /*data*/,
    std::size_t /*dataSize*/,
    T::Data_ptr /*bitmap*/,
    std::size_t /*bitmapSizeInBytes*/,
    std::int16_t /*binaryScaleFactor*/,
    std::uint16_t /*decimalScaleFactor*/,
    std::float_t /*referenceValue*/,
    std::uint8_t /*bitsPerValue*/,
    std::uint8_t /*flags*/,
    T::ParamValue_vec& /*decodedValues*/) const
{
  try
  {
    throw Fmi::Exception(BCP,"Second order packing (rowByRow) not implemented!");
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method decodes second-order packed values using a constant bit width. */

void SecondOrderPacking::decodeValues_constantWidth(
    std::size_t /*numOfValues*/,
    const T::Dimensions& /*dimensions*/,
    T::Data_ptr /*data*/,
    std::size_t /*dataSize*/,
    T::Data_ptr /*bitmap*/,
    std::size_t /*bitmapSizeInBytes*/,
    std::int16_t /*binaryScaleFactor*/,
    std::uint16_t /*decimalScaleFactor*/,
    std::float_t /*referenceValue*/,
    std::uint8_t /*bitsPerValue*/,
    std::uint8_t /*flags*/,
    T::ParamValue_vec& /*decodedValues*/) const
{
  try
  {
    throw Fmi::Exception(BCP,"Second order packing (constantWidth) not implemented!");
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method decodes second-order packed values using variable bit widths. */

void SecondOrderPacking::decodeValues_differentWidth(
    std::size_t /*numOfValues*/,
    const T::Dimensions& /*dimensions*/,
    T::Data_ptr /*data*/,
    std::size_t /*dataSize*/,
    T::Data_ptr /*bitmap*/,
    std::size_t /*bitmapSizeInBytes*/,
    std::int16_t /*binaryScaleFactor*/,
    std::uint16_t /*decimalScaleFactor*/,
    std::float_t /*referenceValue*/,
    std::uint8_t /*bitsPerValue*/,
    std::uint8_t /*flags*/,
    T::ParamValue_vec& /*decodedValues*/) const
{
  try
  {
    throw Fmi::Exception(BCP,"Second order packing (differentWidth) not implemented!");
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method decodes second-order packed values with spatial differencing. */

void SecondOrderPacking::decodeValues_SPD(
    std::size_t numOfValues,
    const T::Dimensions& dimensions,
    T::Data_ptr data,
    std::size_t dataSize,
    T::Data_ptr bitmap,
    std::size_t bitmapSizeInBytes,
    std::int16_t binaryScaleFactor,
    std::uint16_t decimalScaleFactor,
    std::float_t referenceValue,
    std::uint8_t bitsPerValue,
    std::uint8_t /*flags*/,
    T::ParamValue_vec& decodedValues,
    uint orderOfSPD) const
{
  try
  {
    // TODO: Check bitmap bits.
    if (bitmap != nullptr &&  bitmapSizeInBytes > 0)
      throw Fmi::Exception(BCP,"Bitmap not yet supported!");


    decodedValues.clear();
    decodedValues.reserve(numOfValues);

    uint numberOfGroups = mP1  + 65536 * mExtraValues;
    uint N1 = 0;
    uint N2 = 0;
    uint widthOfWidths = 0;
    uint widthOfLengths = 0;
    uint NL = 0;
    uint widthOfSPD = 0;
    std::size_t totalLength = 0;  // 64 bits: the sum of the 32 bit lengths must not wrap

    // Validate the (attacker-controllable) descriptors before allocating. The group arrays
    // used to be stack VLAs sized by numberOfGroups, and SPD by orderOfSPD; a crafted GRIB1
    // message could blow the stack. Allocate on the heap instead and reject implausible
    // sizes. orderOfSPD is a 2-bit spatial-differencing order (only 1..3 are meaningful),
    // and each group holds at least one value so numberOfGroups cannot exceed numOfValues.
    if (orderOfSPD > 3)
      throw Fmi::Exception(BCP,"Invalid GRIB1 second-order spatial differencing order!");

    if (numberOfGroups == 0 || numberOfGroups > numOfValues)
      throw Fmi::Exception(BCP,"Invalid GRIB1 second-order group count!");

    if (numOfValues < orderOfSPD)
      throw Fmi::Exception(BCP,"GRIB1 second-order value count is smaller than the differencing order!");

    std::vector<uint> SPD(orderOfSPD+1, 0);
    std::vector<uint> groupLength(numberOfGroups, 0);
    std::vector<uint> groupValue(numberOfGroups, 0);
    std::vector<uint> valueSize(numberOfGroups, 0);

    auto *dataValues = new double[numOfValues]();
    std::unique_ptr<double[]> dataValues_delete(dataValues);

    BitArrayReader bitArrayReader(data,dataSize*8);

    bitArrayReader.readBits(8,widthOfWidths);
    bitArrayReader.readBits(8,widthOfLengths);
    bitArrayReader.readBits(16,NL);
    bitArrayReader.readBits(8,widthOfSPD);

    NL = NL + 65536 * mExtraValues;

    for (uint t=0; t<=orderOfSPD; t++)
    {
      bitArrayReader.readBits(widthOfSPD,SPD[t]);
    }

    if (widthOfSPD == 0 || widthOfSPD > 32)
      throw Fmi::Exception(BCP,"Invalid GRIB1 second-order spatial differencing width!");

    double bias = SPD[orderOfSPD];
    uint max = 1U << (widthOfSPD-1);
    if (SPD[orderOfSPD] > max)
      bias = -(C_DOUBLE(SPD[orderOfSPD]) - C_DOUBLE(max));

    try
    {
      uint w = 1+((orderOfSPD+1)*widthOfSPD+7)/8;

      bitArrayReader.setReadPosition((4+w)*8);

      for (uint g=0; g<numberOfGroups; g++)
      {
        bitArrayReader.readBits(widthOfWidths,valueSize[g]);
      }
    }
    catch (...)
    {
      throw Fmi::Exception(BCP,"Reading group value widths failed!",nullptr);
    }


    try
    {
      bitArrayReader.setReadPosition((NL-22)*8);
      for (uint g=0; g<numberOfGroups; g++)
      {
        bitArrayReader.readBits(widthOfLengths,groupLength[g]);
        totalLength += groupLength[g];
      }
    }
    catch (...)
    {
      throw Fmi::Exception(BCP,"Reading group lengths failed!",nullptr);
    }


    // The unpack loop writes dataValues[c] with c starting at orderOfSPD and advancing by
    // totalLength, so the highest index is orderOfSPD + totalLength - 1. dataValues holds
    // numOfValues elements, so guard the full range (overflow-safe) to avoid a heap overflow.
    if (totalLength > numOfValues - orderOfSPD)
    {
      throw Fmi::Exception(BCP,"Total length is bigger than number of the values!");
    }

    try
    {
      uint dd = (bitArrayReader.getReadPosition()/8) % 65536;
      N1 = mN1 + ((bitArrayReader.getReadPosition()/8)-dd);

      bitArrayReader.setReadPosition((N1-22)*8);
      for (uint g=0; g<numberOfGroups; g++)
      {
        bitArrayReader.readBits(bitsPerValue,groupValue[g]);
      }
    }
    catch (...)
    {
      throw Fmi::Exception(BCP,"Reading group values failed!",nullptr);
    }

    try
    {
      uint dd = (bitArrayReader.getReadPosition()/8) % 65536;
      N2 = mN2 + ((bitArrayReader.getReadPosition()/8)-dd);

      uint c = orderOfSPD;
      bitArrayReader.setReadPosition((N2-22)*8);

      unpackGroupValues(bitArrayReader,numberOfGroups,valueSize,groupLength,groupValue,dataValues,c);
    }
    catch (...)
    {
      throw Fmi::Exception(BCP,"Reading second order values failed!",nullptr);
    }


    for (uint i=0; i<orderOfSPD; i++)
    {
      dataValues[i] = SPD[i];
    }

    undoSpatialDifferencing(dataValues,numOfValues,orderOfSPD,bias);

    double s = grib_power(binaryScaleFactor,2);
    double d = grib_power(-decimalScaleFactor,10);

    for (uint t=0; t<numOfValues; t++)
    {
      dataValues[t] = (((dataValues[t]*s)+referenceValue)*d);
    }

    if (mExtendedFlags & BoustrophedonicOrdering)
      reverseBoustrophedonicRows(dataValues,numOfValues,dimensions.nx());

    for (uint t=0; t<numOfValues; t++)
    {
      decodedValues.emplace_back(dataValues[t]);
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

void SecondOrderPacking::print(std::ostream& stream,uint level,uint /*optionFlags*/) const
{
  try
  {
    stream << space(level) << "SecondOrderPacking\n";
    stream << space(level) << "- N1            = " << toString(mN1) << " (octet number at which first-order packed data begin)\n";
    stream << space(level) << "- extendedFlags = " << toString(mExtendedFlags) << "\n";

    if (mExtendedFlags & MatrixOfValues)
      stream << space(level) << "  * Matrix of values at each grid point\n";
    else
      stream << space(level) << "  * Single datum at each grid point\n";

    if (mExtendedFlags & SecondaryBitmapsPresent)
      stream << space(level) << "  * Secondary bit map present\n";
    else
      stream << space(level) << "  * No secondary bit map present\n";

    if (mExtendedFlags & DifferentValueWidths)
      stream << space(level) << "  * Second order values have different widths\n";
    else
      stream << space(level) << "  * Second order values have constant width\n";

    if (mExtendedFlags & GeneralExtendedPacking)
      stream << space(level) << "  * General extended second order packing used\n";
    else
      stream << space(level) << "  * No general extended second order packing\n";

    if (mExtendedFlags & BoustrophedonicOrdering)
      stream << space(level) << "  * Boustrophedonic ordering in section 4\n";
    else
      stream << space(level) << "  * Standard field ordering in section 4\n";

    if ((mExtendedFlags & 3) == 0)
      stream << space(level) << "  * No spatial differencing used\n";

    if ((mExtendedFlags & 3) == 1)
      stream << space(level) << "  * 1st order spatial differencing used\n";

    if ((mExtendedFlags & 3) == 2)
      stream << space(level) << "  * 2nd order spatial differencing used\n";

    if ((mExtendedFlags & 3) == 3)
      stream << space(level) << "  * 3rd order spatial differencing used\n";

    stream << space(level) << "- N2            = " << toString(mN2) << " (octet number at which second-order packed data begin)\n";
    stream << space(level) << "- P1            = " << toString(mP1) << " (number of first-order packed values)\n";
    stream << space(level) << "- P2            = " << toString(mP2) << " (number of second-order packed values)\n";
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}


}  // namespace GRIB1
}  // namespace SmartMet
