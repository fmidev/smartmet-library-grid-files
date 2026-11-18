#include "IndicatorSection.h"
#include <macgyver/Exception.h>
#include <iostream>
#include <cstdio>
#include <cstring>
#include "Message.h"
#include "../common/GeneralFunctions.h"
#include "../common/AttributeList.h"
#include "../common/DataWriter.h"
#include "../common/MemoryReader.h"
#include "Properties.h"
#include "../grid/MessageSection.h"
#include <fmt/format.h>
#include <string>

namespace SmartMet
{
namespace GRIB1
{


/*! \brief The constructor of the class. */

IndicatorSection::IndicatorSection()
{
  try
  {
    mMessage = nullptr;
    mFilePosition = 0;
    mIdentifier[0] = 'G';
    mIdentifier[1] = 'R';
    mIdentifier[2] = 'I';
    mIdentifier[3] = 'B';
    mTotalLength = 0;
    mEditionNumber = 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Constructor failed!",nullptr);
  }
}





/*! \brief The copy constructor of the class. */

IndicatorSection::IndicatorSection(const IndicatorSection& other)
:GRID::MessageSection(other)
{
  try
  {
    mMessage = nullptr;
    mFilePosition = other.mFilePosition;
    memcpy(mIdentifier,other.mIdentifier,4);
    mTotalLength = other.mTotalLength;
    mEditionNumber = other.mEditionNumber;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Constructor failed!",nullptr);
  }
}





/*! \brief The destructor of the class. */

IndicatorSection::~IndicatorSection() = default;





/*! \brief The method can be used for collecting all attributeList details related
    to the current section.
*/

void IndicatorSection::getAttributeList(const std::string& prefix,T::AttributeList& attributeList) const
{
  try
  {
    std::string name = fmt::format("{}indicator.editionNumber",prefix.c_str());
    attributeList.addAttribute(name,toString(getEditionNumber()));

    name = fmt::format("{}indicator.totalLength",prefix.c_str());
    attributeList.addAttribute(name,toString(getTotalLength()));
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

bool IndicatorSection::getProperty(uint propertyId,Int64& value) const
{
  try
  {
    switch (propertyId)
    {
      case Property::IndicatorSection::EditionNumber:
        value = mEditionNumber;
        return true;
      default:
        break;
    }
    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief The method collects the indicator section properties into the given vector. */

void IndicatorSection::getProperties(T::PropertySettingVec& properties)
{
  try
  {
    properties.emplace_back((uint)Property::IndicatorSection::EditionNumber,mEditionNumber);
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

bool IndicatorSection::setProperty(uint propertyId,Int64 value)
{
  try
  {
    switch (propertyId)
    {
      case Property::IndicatorSection::EditionNumber:
        mEditionNumber = value;
        return true;
      default:
        break;
    }
    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method is used for setting a (double) value for the property according to the property id.

        \param propertyId  The (numeric) identifier of the requested property.
        \param value       The value of the property to be set.
        \return            The method returns true if the value of the requested property was set.
*/

bool IndicatorSection::setProperty(uint propertyId,double value)
{
  try
  {
    return setProperty(propertyId,C_INT64(value));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method sets the pointer to the Message -object in which the current section
    object belongs to. This helps the object to reference information in other sections.

        \param message    The Message -object pointer.
*/

void IndicatorSection::setMessagePtr(Message *message)
{
  try
  {
    mMessage = message;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method reads and initializes all data related to the current section object.

        \param memoryReader  This object controls the access to the memory mapped file.
*/

void IndicatorSection::read(MemoryReader& memoryReader)
{
  try
  {
    mFilePosition = memoryReader.getGlobalReadPosition();

    uchar id[4];
    memoryReader.read_data(id,4);
    if (memcmp(mIdentifier,id,4) != 0)
    {
      Fmi::Exception exception(BCP,"Not a grib file!");
      exception.addParameter("Read position",uint64_toHex(memoryReader.getGlobalReadPosition()-1));
      throw exception;
    }

    mTotalLength = memoryReader.read_uint24();

    memoryReader >> mEditionNumber;
    if (mEditionNumber != 1)
    {
      Fmi::Exception exception(BCP,"Wrong edition number!");
      exception.addParameter("Read position",uint64_toHex(memoryReader.getGlobalReadPosition()-1));
      throw exception;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method writes all data related to the current object into the data stream.

        \param dataWriter  The data stream object.
*/

void IndicatorSection::write(DataWriter& dataWriter)
{
  try
  {
    mFilePosition = dataWriter.getWritePosition();
    mEditionNumber = 1;

    dataWriter.write_data(mIdentifier,4);
    dataWriter.write_uint24(mTotalLength);
    dataWriter << mEditionNumber;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the section start position in the grib file.

        \return  The section's start position in the grib file.
*/

T::FilePosition IndicatorSection::getFilePosition() const
{
  try
  {
    return mFilePosition;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the length of the section (in the grib file).

         \return  The length of the section expressed in bytes.
*/

std::uint32_t IndicatorSection::getSectionLength() const
{
  try
  {
    return 8;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the name of the section. */

std::string IndicatorSection::getSectionName() const
{
  try
  {
    return std::string("Indicator");
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the section number. */

std::uint8_t IndicatorSection::getSectionNumber() const
{
  try
  {
    return (std::uint8_t)Message::SectionNumber::indicator_section;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the GRIB edition number. */

std::uint8_t IndicatorSection::getEditionNumber() const
{
  try
  {
    return mEditionNumber;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the total length of the GRIB message. */

std::uint32_t IndicatorSection::getTotalLength() const
{
  try
  {
    return mTotalLength;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method sets the total length of the GRIB message. */

void IndicatorSection::setTotalLength(std::uint32_t length)
{
  try
  {
    mTotalLength = length;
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

void IndicatorSection::print(std::ostream& stream,uint level,uint /*optionFlags*/) const
{
  try
  {
    stream << space(level) << "SECTION ["<< toString(getSectionNumber()) << "] " << getSectionName() << "\n";
    stream << space(level) << "- filePosition  = " << toString(mFilePosition) << " (" << uint64_toHex(mFilePosition) << ")\n";
    stream << space(level) << "- totalLength   = " << toString(getTotalLength()) << "\n";
    stream << space(level) << "- editionNumber = " << toString(getEditionNumber()) << "\n";
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}


}  // namespace GRIB1
}  // namespace SmartMet
