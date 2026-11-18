#include "IndicatorSection.h"
#include <macgyver/Exception.h>
#include <iostream>
#include <cstdio>
#include <cstring>
#include <optional>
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
namespace GRIB2
{



/*! \brief The constructor of the class. */

IndicatorSection::IndicatorSection()
{
  try
  {
    mMessage = nullptr;
    mFilePosition = 0;
    mTotalLength = 0;
    mIdentifier[0] = 'G';
    mIdentifier[1] = 'R';
    mIdentifier[2] = 'I';
    mIdentifier[3] = 'B';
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
    mReserved = other.mReserved;
    mDiscipline = other.mDiscipline;
    mEditionNumber = other.mEditionNumber;
    mTotalLength = other.mTotalLength;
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
    std::string name = fmt::format("{}indicator.discipline",prefix.c_str());
    attributeList.addAttribute(name,toString(getDiscipline()));

    name = fmt::format("{}indicator.editionNumber",prefix.c_str());
    attributeList.addAttribute(name,toString(getEditionNumber()));

    name = fmt::format("{}indicator.totalLength",prefix.c_str());
    attributeList.addAttribute(name,toString(getTotalLength()));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the value of the named indicator attribute. */

bool IndicatorSection::getAttributeValue(const char *attributeName, std::string& attributeValue) const
{
  try
  {
    if (strcasecmp(attributeName,"discipline") == 0)
    {
      attributeValue = toString(getDiscipline());
      return true;
    }

    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief The method returns true if the named attribute matches the given value. */

bool IndicatorSection::hasAttributeValue(const char *attributeName, const char *attributeValue) const
{
  try
  {
    return strcasecmp(attributeName,"discipline") == 0  &&  strcasecmp(attributeValue,toString(getDiscipline()).c_str()) == 0;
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
      case Property::IndicatorSection::Discipline:
        value = *getDiscipline();
        return true;

      case Property::IndicatorSection::EditionNumber:
        value = *getEditionNumber();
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
    if (mDiscipline)
      properties.emplace_back((uint)Property::IndicatorSection::Discipline,*mDiscipline);

    if (mEditionNumber)
      properties.emplace_back((uint)Property::IndicatorSection::EditionNumber,*mEditionNumber);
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
      case Property::IndicatorSection::Discipline:
        setDiscipline(value);
        return true;

      case Property::IndicatorSection::EditionNumber:
        setEditionNumber(value);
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





/*! \brief The method reads and initializes all data related to the current section object.

        \param memoryReader  This object controls the access to the memory mapped file.
*/

void IndicatorSection::read(MemoryReader& memoryReader)
{
  try
  {
    mFilePosition = memoryReader.getGlobalReadPosition();

    memoryReader.read_data(mIdentifier,4);
    memoryReader >> mReserved;

    memoryReader >> mDiscipline;

    if (missing(mDiscipline))
    {
      /*
      Fmi::Exception exception(BCP,"Discipline cannot be missing!");
      exception.addParameter("Read position",uint64_toHex(memoryReader.getGlobalReadPosition()-1));
      throw exception;
      */
    }


    memoryReader >> mEditionNumber;
    if (missing(mEditionNumber))
    {
      Fmi::Exception exception(BCP,"GRIB edition number cannot be missing!");
      exception.addParameter("Read position",uint64_toHex(memoryReader.getGlobalReadPosition()-1));
      throw exception;
    }

    memoryReader >> mTotalLength;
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
    if (missing(mDiscipline))
      throw Fmi::Exception(BCP,"Discipline cannot be missing!");

    mEditionNumber = 2;
    //if (missing(mEditionNumber))
    //  throw Fmi::Exception(BCP,"GRIB edition number cannot be missing!");


    mFilePosition = dataWriter.getWritePosition();

    dataWriter.write_data(mIdentifier,4);
    dataWriter << mReserved;
    dataWriter << mDiscipline;
    dataWriter << mEditionNumber;
    dataWriter << mTotalLength;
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
    return 16;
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





/*! \brief The method returns the default section number. */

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





/*! \brief The method returns the reserved field value. */

T::UInt16_opt IndicatorSection::getReserved() const
{
  try
  {
    return mReserved;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the discipline value. */

T::UInt8_opt IndicatorSection::getDiscipline() const
{
  try
  {
    return mDiscipline;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the GRIB edition number. */

T::UInt8_opt IndicatorSection::getEditionNumber() const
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

std::uint64_t IndicatorSection::getTotalLength() const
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




/*! \brief The method sets the discipline value. */

void IndicatorSection::setDiscipline(std::uint8_t discipline)
{
  try
  {
    mDiscipline = discipline;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method sets the GRIB edition number. */

void IndicatorSection::setEditionNumber(std::uint8_t editionNumber)
{
  try
  {
    mEditionNumber = editionNumber;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method sets the total length of the GRIB message. */

void IndicatorSection::setTotalLength(std::uint64_t totalLength)
{
  try
  {
    mTotalLength = totalLength;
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
    stream << space(level) << "- filePosition     = " << toString(mFilePosition) << " (" << uint64_toHex(mFilePosition) << ")\n";
    stream << space(level) << "- reserved         = " << toString(getReserved()) << "\n";
    stream << space(level) << "- discipline       = " << toString(getDiscipline()) << "\n";
    stream << space(level) << "- editionNumber    = " << toString(getEditionNumber()) << "\n";
    stream << space(level) << "- totalLength      = " << toString(getTotalLength()) << "\n";
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}


}  // namespace GRIB2
}  // namespace SmartMet
