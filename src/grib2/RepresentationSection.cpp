#include "RepresentationSection.h"
#include <macgyver/Exception.h>
#include <macgyver/StringConversion.h>
#include <iostream>
#include <cstdio>
#include <optional>
#include "Message.h"
#include "../common/GeneralFunctions.h"
#include "implementation/GridDataRepresentationImpl.h"                       // "5.0"
#include "implementation/MatrixDataRepresentationImpl.h"                     // "5.1"
#include "implementation/ComplexGridDataRepresentationImpl.h"                // "5.2"
#include "implementation/ComplexDifferenceGridDataRepresentationImpl.h"      // "5.3"
#include "implementation/FloatingPointGridDataRepresentationImpl.h"          // "5.4"
#include "implementation/PreprocessedGridDataRepresentationImpl.h"           // "5.6"
#include "implementation/JpegGridDataRepresentationImpl.h"                   // "5.40"
#include "implementation/PngGridDataRepresentationImpl.h"                    // "5.41"
#include "implementation/SpectralGridDataRepresentationImpl.h"               // "5.42"
#include "implementation/SpectralDataRepresentationImpl.h"                   // "5.50"
#include "implementation/SphericalHarmonicsDataRepresentationImpl.h"         // "5.51"
#include "implementation/LogarithmicGridDataRepresentationImpl.h"            // "5.61"
#include "implementation/ComplexSphericalHarmonicsDataRepresentationImpl.h"  // "5.50000"
#include "../common/AttributeList.h"
#include "../common/DataWriter.h"
#include "../common/MemoryReader.h"
#include "Properties.h"
#include "RepresentationDefinition.h"
#include "../grid/MessageSection.h"
#include <fmt/format.h>
#include <string>

namespace SmartMet
{
namespace GRIB2
{


/*! \brief The constructor of the class. */

RepresentationSection::RepresentationSection()
{
  try
  {
    mMessage = nullptr;
    mFilePosition = 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Constructor failed!",nullptr);
  }
}





/*! \brief The copy constructor of the class. */

RepresentationSection::RepresentationSection(const RepresentationSection& other)
:GRID::MessageSection(other)
{
  try
  {
    mMessage = nullptr;
    mFilePosition = other.mFilePosition;
    mSectionLength = other.mSectionLength;
    mNumberOfSection = other.mNumberOfSection;
    mNumberOfValues = other.mNumberOfValues;
    mDataRepresentationTemplateNumber = other.mDataRepresentationTemplateNumber;

    if (other.mRepresentationDefinition)
    {
      RepresentationDefinition *def = other.mRepresentationDefinition->createRepresentationDefinition();
      mRepresentationDefinition.reset(def);
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Constructor failed!",nullptr);
  }
}





/*! \brief The destructor of the class. */

RepresentationSection::~RepresentationSection() = default;





/*! \brief The method can be used for collecting all attributeList details related
    to the current section.
*/

void RepresentationSection::getAttributeList(const std::string& prefix,T::AttributeList& attributeList) const
{
  try
  {
    std::string name = fmt::format("{}representation.numberOfValues",prefix.c_str());
    attributeList.addAttribute(name,toString(getNumberOfValues()));


    name = fmt::format("{}representation.dataRepresentationTemplateNumber",prefix.c_str());
    attributeList.addAttribute(name,toString(getDataRepresentationTemplateNumber()));

    //sprintf(name,"%srepresentation.dataRepresentationString",prefix.c_str());
    //attributeList.addAttribute(name,getDataRepresentationString());

    name = fmt::format("{}representation.def.",prefix.c_str());
    if (mRepresentationDefinition)
      mRepresentationDefinition->getAttributeList(name,attributeList);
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

void RepresentationSection::setMessagePtr(Message *message)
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

bool RepresentationSection::getProperty(uint propertyId,Int64& value)
{
  try
  {
    switch (propertyId)
    {
      case Property::RepresentationSection::RepresentationTemplateNumber:
        value = *mDataRepresentationTemplateNumber;
        return true;
      default:
        break;
    }

    if (mRepresentationDefinition)
      return mRepresentationDefinition->getProperty(propertyId,value);

    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method collects the representation section properties into the given vector. */

void RepresentationSection::getProperties(T::PropertySettingVec& properties)
{
  try
  {
    if (mDataRepresentationTemplateNumber)
      properties.emplace_back((uint)Property::RepresentationSection::RepresentationTemplateNumber,*mDataRepresentationTemplateNumber);

    if (mRepresentationDefinition)
      mRepresentationDefinition->getProperties(properties);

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

bool RepresentationSection::setProperty(uint propertyId,Int64 value)
{
  try
  {
    switch (propertyId)
    {
      case Property::RepresentationSection::RepresentationTemplateNumber:
        setRepresentationDefinition((std::uint16_t)value);
        return true;
      default:
        break;
    }

    if (mRepresentationDefinition)
      return mRepresentationDefinition->setProperty(propertyId,value);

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

void RepresentationSection::read(MemoryReader& memoryReader)
{
  try
  {
    mFilePosition = memoryReader.getGlobalReadPosition();

    memoryReader >> mSectionLength;
    if (missing(mSectionLength))
    {
      Fmi::Exception exception(BCP,"Section length cannot be missing!");
      exception.addParameter("Read position",uint64_toHex(memoryReader.getGlobalReadPosition()-4));
      throw exception;
    }

    memoryReader >> mNumberOfSection;

    memoryReader >> mNumberOfValues;
    if (missing(mNumberOfValues))
    {
      Fmi::Exception exception(BCP,"Number of values in section cannot be missing");
      exception.addParameter("Read position",uint64_toHex(memoryReader.getGlobalReadPosition()-4));
      throw exception;
    }

    memoryReader >> mDataRepresentationTemplateNumber;
    if (missing(mDataRepresentationTemplateNumber))
    {
      Fmi::Exception exception(BCP,"Data representation template number cannot be missing");
      exception.addParameter("Read position",uint64_toHex(memoryReader.getGlobalReadPosition()-2));
      throw exception;
    }

    if (mDataRepresentationTemplateNumber)
    {
      auto *representationDefinition = createRepresentationDefinition(*mDataRepresentationTemplateNumber);
      mRepresentationDefinition.reset(representationDefinition);
      representationDefinition->read(memoryReader);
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

void RepresentationSection::write(DataWriter& dataWriter)
{
  try
  {
    if (!mRepresentationDefinition)
      throw Fmi::Exception(BCP,"Missing representation definition");

    if (missing(mNumberOfValues))
      throw Fmi::Exception(BCP,"Number of values in section cannot be missing");

    mFilePosition = dataWriter.getWritePosition();
    mDataRepresentationTemplateNumber = mRepresentationDefinition->getTemplateNumber();
    mNumberOfSection = GRIB2::Message::SectionNumber::representation_section;

    dataWriter << mSectionLength;
    dataWriter << mNumberOfSection;
    dataWriter << mNumberOfValues;
    dataWriter << mDataRepresentationTemplateNumber;

    mRepresentationDefinition->write(dataWriter);

    UInt64 fPos = dataWriter.getWritePosition();
    mSectionLength = fPos - mFilePosition;
    dataWriter.setWritePosition(mFilePosition);
    dataWriter << mSectionLength;
    dataWriter.setWritePosition(fPos);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the section start position in the grib file.

        \return  The section's start position in the grib file.
*/

T::FilePosition RepresentationSection::getFilePosition() const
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

std::uint32_t RepresentationSection::getSectionLength() const
{
  try
  {
    if (mSectionLength)
      return *mSectionLength;

    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the name of the section. */

std::string RepresentationSection::getSectionName() const
{
  try
  {
    return std::string("Representation");
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the default section number. */

std::uint8_t RepresentationSection::getSectionNumber() const
{
  try
  {
    return (std::uint8_t)Message::SectionNumber::representation_section;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the section number that was read from the grib file. */

std::uint8_t RepresentationSection::getNumberOfSection() const
{
  try
  {
    // No missing check necessary here, we cannot know the section type without the number
    // anyway
    if (mNumberOfSection)
      return *mNumberOfSection;

    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the number of values in the representation section. */

std::uint32_t RepresentationSection::getNumberOfValues() const
{
  try
  {
    if (mNumberOfValues)
      return *mNumberOfValues;

    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method sets the number of values in the representation section. */

void RepresentationSection::setNumberOfValues(std::uint32_t numOfValues)
{
  try
  {
    mNumberOfValues = numOfValues;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the data representation template number. */

std::uint16_t RepresentationSection::getDataRepresentationTemplateNumber() const
{
  try
  {
    return *mDataRepresentationTemplateNumber;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the decoded value at the given index. */

bool RepresentationSection::getValueByIndex(uint index,T::ParamValue& value) const
{
  try
  {
    if (mRepresentationDefinition)
      return mRepresentationDefinition->getValueByIndex(mMessage,index,value);

    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method decodes the packed values into the given vector. */

void RepresentationSection::decodeValues(T::ParamValue_vec& decodedValues) const
{
  try
  {
    if (mRepresentationDefinition)
      mRepresentationDefinition->decodeValues(mMessage,decodedValues);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method encodes the given values via the representation definition. */

void RepresentationSection::encodeValues(Message * /*message*/,T::ParamValue_vec& values)
{
  try
  {
    if (!mRepresentationDefinition)
      throw Fmi::Exception(BCP,"The 'mRepresentationDefinition' attribute points to nullptr!");

    mRepresentationDefinition->encodeValues(mMessage,values);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method returns the representation definition shared pointer. */

RepresentationDefinition_sptr RepresentationSection::getRepresentationDefinition()
{
  try
  {
    return mRepresentationDefinition;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method sets the representation definition using the given pointer. */

void RepresentationSection::setRepresentationDefinition(RepresentationDefinition *representationDefinition)
{
  try
  {
    if (representationDefinition == nullptr)
      throw Fmi::Exception(BCP,"The 'representationDefinition' parameter points to nullptr!");

    mDataRepresentationTemplateNumber = representationDefinition->getTemplateNumber();
    mRepresentationDefinition.reset(representationDefinition);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method sets the representation definition using the given template number. */

void RepresentationSection::setRepresentationDefinition(std::uint16_t templateNumber)
{
  try
  {
    RepresentationDefinition *representationDefinition = createRepresentationDefinition(templateNumber);
    if (representationDefinition == nullptr)
    {
      Fmi::Exception exception(BCP,"Unsupported template number!");
      exception.addParameter("Template number",Fmi::to_string(templateNumber));
      throw exception;
    }

    mDataRepresentationTemplateNumber = templateNumber;
    mRepresentationDefinition.reset(representationDefinition);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The method creates a RepresentationDefinition object for the given template number. */

RepresentationDefinition* RepresentationSection::createRepresentationDefinition(std::uint16_t templateNumber)
{
  try
  {
    switch (templateNumber)
    {
      case Template::GridDataRepresentation:
        return new GridDataRepresentationImpl();

      case Template::MatrixDataRepresentation:
        return new MatrixDataRepresentationImpl();

      case Template::ComplexGridDataRepresentation:
        return new ComplexGridDataRepresentationImpl();

      case Template::ComplexDifferenceGridDataRepresentation:
        return new ComplexDifferenceGridDataRepresentationImpl();

      case Template::FloatingPointGridDataRepresentation:
        return new FloatingPointGridDataRepresentationImpl();

      case Template::PreprocessedGridDataRepresentation:
        return new PreprocessedGridDataRepresentationImpl();

      case Template::JpegGridDataRepresentation:
        return new JpegGridDataRepresentationImpl();

      case Template::PngGridDataRepresentation:
        return new PngGridDataRepresentationImpl();

      case Template::SpectralGridDataRepresentation:
        return new SpectralGridDataRepresentationImpl();

      case Template::SpectralDataRepresentation:
        return new SpectralDataRepresentationImpl();

      case Template::SphericalHarmonicsDataRepresentation:
        return new SphericalHarmonicsDataRepresentationImpl();

      case Template::LogarithmicGridDataRepresentation:
        return new LogarithmicGridDataRepresentationImpl();

      case Template::ComplexSphericalHarmonicsDataRepresentation:
        return new ComplexSphericalHarmonicsDataRepresentationImpl();
      default:
        break;
    }

    Fmi::Exception exception(BCP,"Unknown representation definition template number!'");
    exception.addParameter("Template number",Fmi::to_string(templateNumber));
    throw exception;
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

void RepresentationSection::print(std::ostream& stream,uint level,uint optionFlags) const
{
  try
  {
    stream << space(level) << "SECTION ["<< toString(getSectionNumber()) << "] " << getSectionName() << "\n";
    stream << space(level) << "- filePosition                     = " << toString(mFilePosition) << " (" << uint64_toHex(mFilePosition) << ")\n";
    stream << space(level) << "- sectionLength                    = " << toString(mSectionLength) << "\n";
    stream << space(level) << "- numberOfSection                  = " << toString(mNumberOfSection) << "\n";
    stream << space(level) << "- numberOfValues                   = " << toString(getNumberOfValues()) << "\n";
    stream << space(level) << "- dataRepresentationTemplateNumber = " << toString(getDataRepresentationTemplateNumber()) << "\n";

    if (mRepresentationDefinition)
      mRepresentationDefinition->print(stream,level+1,optionFlags);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}


}  // namespace GRIB2
}  // namespace SmartMet
