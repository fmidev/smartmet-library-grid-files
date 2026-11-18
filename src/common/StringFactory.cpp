#include "StringFactory.h"
#include <macgyver/Exception.h>
#include <cstring>
#include <utility>
#include "AutoWriteLock.h"
#include "AutoReadLock.h"

namespace SmartMet
{

StringFactory stringFactory;



/*! \brief Default constructor that allocates the string table. */

StringFactory::StringFactory()
{
  try
  {
    stringArraySize = 10000;
    stringArrayCount = 1000;
    stringTable = new StringArray[stringArrayCount];
    for (uint t=0; t<stringArrayCount; t++)
      stringTable[t] = nullptr;

    create("");
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Destructor that frees all interned strings and the string table. */

StringFactory::~StringFactory()
{
  try
  {
    if (stringTable != nullptr)
    {
      for (uint t=0; t<stringArrayCount; t++)
      {
        if (stringTable[t] != nullptr)
        {
          for (uint a=0; a<stringArraySize;a++)
          {
            if (stringTable[t][a] != nullptr)
              delete[] stringTable[t][a];
          }
        }
        delete [] stringTable[t];
      }
      delete [] stringTable;
    }
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Destructor failed",nullptr);
    exception.printError();
  }
}





/*! \brief Interns a C-string and returns its index in the string table. */

uint StringFactory::create(const char *str)
{
  try
  {
    if (str == nullptr)
      return 0;

    {
      AutoReadLock readLock(&modificationLock);
      auto res = stringIndex.find(str);
      if (res != stringIndex.end())
        return res->second;
    }

    AutoWriteLock writeLock(&modificationLock);

    // Re-check after acquiring write lock: another thread may have inserted between the two locks
    auto res = stringIndex.find(str);
    if (res != stringIndex.end())
      return res->second;

    uint idx = stringIndex.size();
    uint arrayNum = idx / stringArraySize;
    uint arrayIdx = idx % stringArraySize;

    if (arrayNum >= stringArrayCount)
    {
      Fmi::Exception exception(BCP, "StringFactory capacity exceeded!");
      exception.addParameter("Capacity", std::to_string(stringArrayCount * stringArraySize));
      throw exception;
    }

    if (stringTable[arrayNum] == nullptr)
    {
      stringTable[arrayNum] = new pchar[stringArraySize];
      for (uint t=0; t<stringArraySize; t++)
        stringTable[arrayNum][t] = nullptr;
    }

    uint len = strlen(str);
    stringTable[arrayNum][arrayIdx] = new char[len+1];
    memcpy(stringTable[arrayNum][arrayIdx],str,len+1);

    stringIndex.insert(std::pair<std::string,uint>(std::string(str),idx));
    return idx;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Interns a std::string and returns its index in the string table. */

uint StringFactory::create(const std::string& str)
{
  try
  {
    return create(str.c_str());
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the interned string at the given index, or nullptr. */

pchar StringFactory::operator[](uint index)
{
  try
  {
    uint arrayNum = index / stringArraySize;
    uint arrayIdx = index % stringArraySize;

    if (arrayNum >= stringArrayCount ||  stringTable[arrayNum] == nullptr)
      return nullptr;

    return stringTable[arrayNum][arrayIdx];
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}


}
