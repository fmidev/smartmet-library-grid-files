#include "AttributeNode.h"
#include <macgyver/Exception.h>
#include <utility>
#include <cstdio>
#include <ostream>
#include "GeneralFunctions.h"
#include "Typedefs.h"
#include <fmt/format.h>
#include <string>



namespace SmartMet
{
namespace T
{



/*! \brief Default constructor for AttributeNode. */

AttributeNode::AttributeNode()
{
  try
  {
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Copy constructor for AttributeNode. */

AttributeNode::AttributeNode(const AttributeNode& attributeNode)
{
  try
  {
    mName = attributeNode.mName;
    mValue = attributeNode.mValue;
    mSubAttributes = attributeNode.mSubAttributes;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Constructs an AttributeNode with a C-string name and std::string value. */

AttributeNode::AttributeNode(const char *name,std::string value)
{
  try
  {
    mName = name;
    mValue = std::move(value);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Constructs an AttributeNode with C-string name and value. */

AttributeNode::AttributeNode(const char *name,const char *value)
{
  try
  {
    mName = name;
    mValue = value;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Constructs an AttributeNode with only a name. */

AttributeNode::AttributeNode(const char *name)
{
  try
  {
    mName = name;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Adds a sub-attribute with the given name and C-string value. */

std::shared_ptr<AttributeNode> AttributeNode::addAttribute(const char *name,const char *value)
{
  try
  {
    std::shared_ptr<AttributeNode> rec(new AttributeNode(name,value));
    mSubAttributes.push_back(rec);
    return rec;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Adds a sub-attribute with the given name and std::string value. */

std::shared_ptr<AttributeNode> AttributeNode::addAttribute(const char *name,std::string value)
{
  try
  {
    std::shared_ptr<AttributeNode> rec(new AttributeNode(name,std::move(value)));
    mSubAttributes.push_back(rec);
    return rec;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Adds a sub-attribute with the given name and integer value. */

std::shared_ptr<AttributeNode> AttributeNode::addAttribute(const char *name,int value)
{
  try
  {
    std::string val = fmt::format("{:d}",value);
    std::shared_ptr<AttributeNode> rec(new AttributeNode(name,val));
    mSubAttributes.push_back(rec);
    return rec;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Adds a sub-attribute with only the given name. */

std::shared_ptr<AttributeNode> AttributeNode::addAttribute(const char *name)
{
  try
  {
    std::shared_ptr<AttributeNode> rec(new AttributeNode(name));
    mSubAttributes.push_back(rec);
    return rec;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Destructor for AttributeNode. */

AttributeNode::~AttributeNode()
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




/*! \brief Prints the attribute node and its sub-attributes to the stream. */

void AttributeNode::print(std::ostream& stream,uint level,uint optionFlags)
{
  try
  {
    if (!mSubAttributes.empty())
    {
      stream << space(level) << "* " << mName << " :\n";
      for (auto& mSubAttribute : mSubAttributes)
      {
        mSubAttribute->print(stream,level+1,optionFlags);
      }
    }
    else
    {
      stream << space(level) << "- " << mName << " : " << mValue << "\n";
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




}
}
