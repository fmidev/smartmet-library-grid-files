#include "BitArrayWriter.h"
#include <macgyver/Exception.h>
#include <string>
#include "Typedefs.h"

namespace SmartMet
{



/*! \brief Constructs a BitArrayWriter over the given data buffer and bit count. */

BitArrayWriter::BitArrayWriter(unsigned char *data,UInt64 numberOfBits)
{
  try
  {
    if (data == nullptr)
      throw Fmi::Exception(BCP,"The 'data' parameter points to nullptr!");

    mData = data;
    mNumberOfBits = numberOfBits;
    mWritePosition = 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Destructor for BitArrayWriter. */

BitArrayWriter::~BitArrayWriter()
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





/*! \brief Returns the total number of bits in the array. */

UInt64 BitArrayWriter::getNumberOfBits() const
{
  try
  {
    return mNumberOfBits;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the current bit write position. */

UInt64 BitArrayWriter::getWritePosition() const
{
  try
  {
    return mWritePosition;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}






/*! \brief Sets the current bit write position, with range checking. */

void BitArrayWriter::setWritePosition(UInt64 writePosition)
{
  try
  {
    if (writePosition >= mNumberOfBits)
    {
      Fmi::Exception exception(BCP,"The 'writePosition' parameter is out the range!");
      exception.addParameter("Requested write position",std::to_string(writePosition));
      exception.addParameter("Number of bits",std::to_string(mNumberOfBits));
      throw exception;
    }

    mWritePosition = writePosition;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Writes a single bit value into the bit array. */

void BitArrayWriter:: writeBit(bool bitOn)
{
  try
  {
    if (mData == nullptr)
      throw Fmi::Exception(BCP,"The 'mData' attribute points to nullptr!");

    if ((mWritePosition + 1) > mNumberOfBits)
    {
      Fmi::Exception exception(BCP,"Cannot write a bit outside of the memory area !");
      exception.addParameter("Write position",std::to_string(mWritePosition));
      exception.addParameter("Number of bits",std::to_string(mNumberOfBits));
      throw exception;
    }

    writeBitNoCheck(bitOn);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Writes the given number of bits from the value into the bit array. */

void BitArrayWriter::writeBits(unsigned int numberOfBits,UInt64 value)
{
  try
  {
    if (mData == nullptr)
      throw Fmi::Exception(BCP,"The 'mData' attribute points to nullptr!");

    if (numberOfBits > 64)
    {
      Fmi::Exception exception(BCP,"Cannot write more than 64 bits!");
      exception.addParameter("Requested bits",std::to_string(numberOfBits));
      throw exception;
    }

    if ((mWritePosition + numberOfBits) > mNumberOfBits)
    {
      Fmi::Exception exception(BCP,"Cannot write bits outside of the memory area !");
      exception.addParameter("Write position",std::to_string(mWritePosition));
      exception.addParameter("Number of bits",std::to_string(mNumberOfBits));
      exception.addParameter("Requested bits",std::to_string(numberOfBits));
      throw exception;
    }

    for (unsigned int i=0; i<numberOfBits; i++)
    {
      UInt64 m = C_UINT64(1) << (numberOfBits-i-1);
      if ((value & m) != 0)
        writeBitNoCheck(true);
      else
        writeBitNoCheck(false);
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Writes a single bit without bounds checking. */

void BitArrayWriter::writeBitNoCheck(bool bitOn)
{
  try
  {
    UInt64 byt = mWritePosition / 8;
    UInt64 bit = 7 - (mWritePosition % 8);

    mWritePosition++;

    unsigned char m = (1 << bit);

    if (bitOn)
      mData[byt] = mData[byt] | m;
    else
      mData[byt] = mData[byt] & ~m;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}



}
