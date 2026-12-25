#include "GridDef.h"
#include <macgyver/Exception.h>
#include <macgyver/StringConversion.h>
#include <ogr_spatialref.h>
#include <cpl_error.h>
#include <functional>
#include <algorithm>
#include <memory>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <list>
#include <utility>
#include "../common/GeneralFunctions.h"
#include "../common/ShowFunction.h"
#include "../common/CoordinateConversions.h"
#include "../grib1/implementation/LatLonImpl.h"
#include "../grib1/implementation/MercatorImpl.h"
#include "../grib1/implementation/LambertConformalImpl.h"
#include "../grib1/implementation/PolarStereographicImpl.h"
#include "../grib1/implementation/RotatedLatLonImpl.h"
#include "../grib2/implementation/LatLonImpl.h"                             //  "3.0"
#include "../grib2/implementation/RotatedLatLonImpl.h"                      //  "3.1"
#include "../grib2/implementation/TransverseMercatorImpl.h"                 //  "3.12"
#include "../grib2/implementation/PolarStereographicImpl.h"                 //  "3.20"
#include "../grib2/implementation/LambertConformalImpl.h"                   //  "3.30"
#include "../grib2/implementation/LambertAzimuthalEqualAreaImpl.h"          //  "3.140"
#include "../common/AttributeList.h"
#include "../common/AutoReadLock.h"
#include "../common/AutoWriteLock.h"
#include "../common/ConfigurationFile.h"
#include "../common/Dimensions.h"
#include "../common/StringFactory.h"
#include "../grib1/Message.h"
#include "../grib1/definition/GridAreaSettings.h"
#include "../grib1/definition/ResolutionFlagsSettings.h"
#include "../grib1/definition/RotationSettings.h"
#include "../grib1/definition/ScanningModeSettings.h"
#include "../grib2/GridDefinition.h"
#include "../grib2/Message.h"
#include "../grib2/definition/GridSettings.h"
#include "../grib2/definition/LatLonSettings.h"
#include "../grib2/definition/ResolutionSettings.h"
#include "../grib2/definition/RotationSettings.h"
#include "../grib2/definition/ScanningModeSettings.h"
#include "../grid/Typedefs.h"
#include "AggregationDef.h"
#include "FmiGeometryGroupDef.h"
#include "FmiLevelId_grib.h"
#include "FmiParameterDef.h"
#include "FmiParameterId_grib.h"
#include "FmiParameterId_netCdf.h"
#include "FmiParameterId_newbase.h"
#include "ForecastTypeDef.h"
#include "Grib1ParameterDef.h"
#include "Grib2ParameterDef.h"
#include "GribParameterDef.h"
#include "LevelDef.h"
#include "NetCdfParameterDef.h"
#include "NewbaseParameterDef.h"
#include "ProcessingTypeDef.h"
#include <fmt/format.h>
#include <string>

#define FUNCTION_TRACE FUNCTION_TRACE_OFF



namespace SmartMet
{
namespace Identification
{

namespace
{
/*! \brief Splits the CSV line into fields separated by ';' or '\n' (outside of quotes).
    The separators are replaced by '\0' characters. Returns the number of fields. */

uint splitCsvFields(char *st,char *field[100])
{
  bool ind = false;
  uint c = 1;
  field[0] = st;
  char *p = st;
  while (*p != '\0'  &&  c < 100)
  {
    if (*p == '"')
      ind = !ind;

    if ((*p == ';'  || *p == '\n') && !ind)
    {
      *p = '\0';
      p++;
      field[c] = p;
      c++;
    }
    else
    {
      p++;
    }
  }
  return c;
}





/*! \brief Reads the CSV file and calls the handler for each non-comment line
    containing more than minFields fields. */

void readCsvRecords(const char *filename,uint minFields,const std::function<void(char *field[],uint c)>& handler)
{
  FILE *file = fopen(filename,"re");
  if (file == nullptr)
  {
    Fmi::Exception exception(BCP,"Cannot open file!");
    exception.addParameter("Filename",std::string(filename));
    throw exception;
  }

  char st[1000];

  while (fgets(st,1000,file) != nullptr)
  {
    if (st[0] != '#')
    {
      char *field[100];
      uint c = splitCsvFields(st,field);

      if (c > minFields)
        handler(field,c);
    }
  }
  (void)fclose(file);
}





/*! \brief Calls the clear function and the load function for each file if the
    modification time of the files has changed. */

void reloadIfModified(const string_vec& files,time_t tt,time_t& modificationTime,const std::function<void()>& clear,const std::function<void(const char *file)>& load)
{
  if (tt == modificationTime)
    return;

  clear();
  for (const auto& file : files)
    load(file.c_str());

  modificationTime = tt;
}





/*! \brief Counts the parameter definition attributes matching the message, stopping at the first mismatch. */

template <class MessageType,class DefType>
uint countMatchingAttributes(const MessageType& message,const DefType& def)
{
  uint points = 0;
  bool failed = false;

  for (auto pm = def.mParameterList.begin(); pm != def.mParameterList.end() && !failed; ++pm)
  {
    if (message.hasAttributeValue(stringFactory[pm->first],pm->second.c_str()))
      points++;
    else
      failed = true;
  }
  return points;
}





/*! \brief Returns the index of the definition which matches the message with the most attributes
    (the first one of them), or -1. If an index list is given then only those definitions
    are searched. */

template <class MessageType,class DefType>
int findBestParameterDef(const MessageType& message,const std::vector<DefType>& records,const std::vector<uint> *indexList)
{
  int best = -1;
  uint maxPoints = 0;
  std::size_t count = (indexList != nullptr ? indexList->size() : records.size());

  for (std::size_t t=0; t<count; t++)
  {
    uint index = (indexList != nullptr ? (*indexList)[t] : t);
    const DefType& rec = records[index];
    uint requiredPoints = rec.mParameterList.size();
    if (maxPoints < requiredPoints)
    {
      uint points = countMatchingAttributes(message,rec);
      if (points == requiredPoints && points > maxPoints)
      {
        best = index;
        maxPoints = points;
      }
    }
  }
  return best;
}





/*! \brief Returns the indexes of the definitions which can match a message matching the given
    definition at least as well as it does: they have at least as many attributes and no
    attribute with a different value. The definition itself is one of them. */

template <class DefType>
std::vector<uint> findCompetingParameterDefs(const DefType& def,const std::vector<DefType>& records)
{
  std::vector<uint> indexList;
  uint sz = records.size();
  for (uint t=0; t<sz; t++)
  {
    const DefType& rec = records[t];
    if (rec.mParameterList.size() < def.mParameterList.size())
      continue;

    bool compatible = true;
    for (auto a = def.mParameterList.begin(); a != def.mParameterList.end() && compatible; ++a)
    {
      for (auto b = rec.mParameterList.begin(); b != rec.mParameterList.end() && compatible; ++b)
      {
        if (a->first == b->first  &&  a->second != b->second)
          compatible = false;
      }
    }

    if (compatible)
      indexList.push_back(t);
  }
  return indexList;
}





/*! \brief Returns the GRIB parameter id of the message. A definition found from the cache
    is not the answer as such: a more specific definition may also match the message, hence
    the definitions competing with the cached one are searched too. */

template <class MessageType,class DefType>
T::GribParamId findGribParameterId(const MessageType& message,const std::vector<DefType>& records,std::list<DefType>& cache,std::list<std::vector<uint>>& cacheCompetitors)
{
  auto competitors = cacheCompetitors.begin();
  for (auto p = cache.begin(); p != cache.end() && competitors != cacheCompetitors.end(); ++p, ++competitors)
  {
    uint requiredPoints = p->mParameterList.size();
    uint points = countMatchingAttributes(message,*p);
    if (points == requiredPoints)
    {
      int index = findBestParameterDef(message,records,&(*competitors));
      if (index >= 0)
        return records[index].mGribParameterId;

      return p->mGribParameterId;
    }
  }

  int index = findBestParameterDef(message,records,nullptr);
  if (index < 0  ||  records[index].mGribParameterId == 0)
    return 0;

  cache.push_front(records[index]);
  cacheCompetitors.push_front(findCompetingParameterDefs(records[index],records));
  if (cache.size() > 100)
  {
    cache.pop_back();
    cacheCompetitors.pop_back();
  }

  return records[index].mGribParameterId;
}
}  // namespace


namespace
{
    std::shared_ptr<OGRCoordinateTransformation> make_ptr(OGRCoordinateTransformation* transformation)
    {
        const auto destroy_transformation = [](OGRCoordinateTransformation* transformation) {
            OCTDestroyCoordinateTransformation(transformation); };
        return std::shared_ptr<OGRCoordinateTransformation>(
            transformation, destroy_transformation);
    }
}

// This is a global object that contains global configuration information.

GridDef gridDef;


/*! \brief The constructor of the class. */

GridDef::GridDef()
{
  FUNCTION_TRACE
  try
  {
    mInitialized = false;
    mLastCheckTime = 0;
    mGrib_parameterDef_modificationTime = 0;
    mGrib1_parameterDef_modificationTime = 0;
    mGrib2_parameterDef_modificationTime = 0;
    mFmi_parameterDef_modificationTime = 0;
    mFmi_levelDef_modificationTime = 0;
    mFmi_parametersFromGrib_modificationTime = 0;
    mFmi_parametersFromNetCdf_modificationTime = 0;
    mFmi_parametersFromNewbase_modificationTime = 0;
    mFmi_levelsFromGrib1_modificationTime = 0;
    mFmi_levelsFromGrib2_modificationTime = 0;
    mFmi_levelsFromNewbase_modificationTime = 0;
    mFmi_geometryDef_modificationTime = 0;
    mNetCdf_parameterDef_modificationTime = 0;
    mNewbase_parameterDef_modificationTime = 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The destructor of the class. */

GridDef::~GridDef()
{
  FUNCTION_TRACE
  try
  {
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Destructor failed",nullptr);
    exception.printError();
  }
}




/*! \brief Initializes the registry from the given configuration file. */

void GridDef::init(const char* configFile)
{
  FUNCTION_TRACE
  try
  {
    const char *configAttribute[] =
    {
      "smartmet.library.grid-files.grib.parameterDef[]",
      "smartmet.library.grid-files.grib1.parameterDef[]",
      "smartmet.library.grid-files.grib2.parameterDef[]",
      "smartmet.library.grid-files.fmi.parameterDef[]",
      "smartmet.library.grid-files.fmi.levelDef[]",
      "smartmet.library.grid-files.fmi.forecastTypeDef[]",
      "smartmet.library.grid-files.fmi.geometryDef[]",
      "smartmet.library.grid-files.fmi.parametersFromGrib[]",
//      "smartmet.library.grid-files.fmi.parametersFromNetCdf[]",
      "smartmet.library.grid-files.fmi.parametersFromNewbase[]",
      "smartmet.library.grid-files.fmi.levelsFromGrib1[]",
      "smartmet.library.grid-files.fmi.levelsFromGrib2[]",
//    "smartmet.library.grid-files.fmi.levelsFromNewbase[]",
      "smartmet.library.grid-files.netcdf.parameterDef[]",
      "smartmet.library.grid-files.newbase.parameterDef[]",
       nullptr
    };

    if (mInitialized)
      return;

    mConfigFileName = configFile;
    mConfigurationFile.readFile(configFile);

    uint t=0;
    while (configAttribute[t])
    {
      if (!mConfigurationFile.findAttribute(configAttribute[t]))
      {
        Fmi::Exception exception(BCP, "Missing configuration attribute!");
        exception.addParameter("File",mConfigFileName);
        exception.addParameter("Attribute",configAttribute[t]);
        throw exception;
      }
      t++;
    }

    mConfigurationFile.getAttributeValue("smartmet.library.grid-files.grib.parameterDef",mGrib_parameterDef_files);
    mConfigurationFile.getAttributeValue("smartmet.library.grid-files.grib1.parameterDef",mGrib1_parameterDef_files);
    mConfigurationFile.getAttributeValue("smartmet.library.grid-files.grib2.parameterDef",mGrib2_parameterDef_files);
    mConfigurationFile.getAttributeValue("smartmet.library.grid-files.fmi.parameterDef",mFmi_parameterDef_files);
    mConfigurationFile.getAttributeValue("smartmet.library.grid-files.fmi.levelDef",mFmi_levelDef_files);
    mConfigurationFile.getAttributeValue("smartmet.library.grid-files.fmi.forecastTypeDef",mFmi_forecastTypeDef_files);
    mConfigurationFile.getAttributeValue("smartmet.library.grid-files.fmi.processingTypeDef",mFmi_processingTypeDef_files);
    mConfigurationFile.getAttributeValue("smartmet.library.grid-files.fmi.aggregationDef",mFmi_aggregationDef_files);
    mConfigurationFile.getAttributeValue("smartmet.library.grid-files.fmi.geometryDef",mFmi_geometryDef_files);
    mConfigurationFile.getAttributeValue("smartmet.library.grid-files.fmi.geometryGroupDef",mFmi_geometryGroupDef_files);
    mConfigurationFile.getAttributeValue("smartmet.library.grid-files.fmi.parametersFromGrib",mFmi_parametersFromGrib_files);
    mConfigurationFile.getAttributeValue("smartmet.library.grid-files.fmi.parametersFromNetCdf",mFmi_parametersFromNetCdf_files);
    mConfigurationFile.getAttributeValue("smartmet.library.grid-files.fmi.parametersFromNewbase",mFmi_parametersFromNewbase_files);
    mConfigurationFile.getAttributeValue("smartmet.library.grid-files.fmi.levelsFromGrib1",mFmi_levelsFromGrib1_files);
    mConfigurationFile.getAttributeValue("smartmet.library.grid-files.fmi.levelsFromGrib2",mFmi_levelsFromGrib2_files);
    mConfigurationFile.getAttributeValue("smartmet.library.grid-files.fmi.levelsFromNewbase",mFmi_levelsFromNewbase_files);
    mConfigurationFile.getAttributeValue("smartmet.library.grid-files.netcdf.parameterDef",mNetCdf_parameterDef_files);
    mConfigurationFile.getAttributeValue("smartmet.library.grid-files.newbase.parameterDef",mNewbase_parameterDef_files);

    mInitialized = true;

    updateCheck();
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Initialization failed!",nullptr);
    exception.addParameter("Configuration File",configFile);
    throw exception;
  }
}





/*! \brief Checks whether the configuration files have been modified and reloads them if needed. */

void GridDef::updateCheck()
{
  FUNCTION_TRACE
  try
  {
    if (!mInitialized)
      throw Fmi::Exception(BCP,"The 'GridDef' object is not initialized! Call init() first!");

    if ((mLastCheckTime + 60) < time(nullptr))
    {
      AutoWriteLock lock(&mModificationLock);
      if ((mLastCheckTime + 60) < time(nullptr))
      {
        mLastCheckTime = time(nullptr);
        updateGrib();
        updateGrib1();
        updateGrib2();
        updateNewbase();
        updateNetCdf();
        updateFmi();
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the latest modification time across the given files. */

time_t GridDef::getModificationTime(const string_vec& files)
{
  FUNCTION_TRACE
  try
  {
    time_t t = 0;
    for (const auto& file : files)
    {
      time_t tt = getFileModificationTime(file.c_str());
      t = std::max(tt, t);
    }

    return t;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Reloads GRIB parameter definitions when their files have been modified. */

void GridDef::updateGrib()
{
  FUNCTION_TRACE
  try
  {
    time_t tt = getModificationTime(mGrib_parameterDef_files);
    if (tt != mGrib_parameterDef_modificationTime)
    {
      mGrib_parameterDef_records.clear();
      for (auto& mGrib_parameterDef_file : mGrib_parameterDef_files)
      {
        loadGribParameterDefinitions(mGrib_parameterDef_file.c_str());
      }
      mGrib_parameterDef_modificationTime = tt;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Reloads GRIB1 parameter definitions when their files have been modified. */

void GridDef::updateGrib1()
{
  FUNCTION_TRACE
  try
  {
    time_t tt = getModificationTime(mGrib1_parameterDef_files);
    if (tt != mGrib1_parameterDef_modificationTime)
    {
      mGrib1_parameterDef_records.clear();
      mGrib1_parameterDef_cache.clear();
      mGrib1_parameterDef_cacheCompetitors.clear();
      for (auto& mGrib1_parameterDef_file : mGrib1_parameterDef_files)
      {
        loadGrib1ParameterDefs(mGrib1_parameterDef_file.c_str());
      }
      mGrib1_parameterDef_modificationTime = tt;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Reloads GRIB2 parameter definitions when their files have been modified. */

void GridDef::updateGrib2()
{
  FUNCTION_TRACE
  try
  {
    time_t tt = getModificationTime(mGrib2_parameterDef_files);
    if (tt != mGrib2_parameterDef_modificationTime)
    {
      mGrib2_parameterDef_records.clear();
      mGrib2_parameterDef_cache.clear();
      mGrib2_parameterDef_cacheCompetitors.clear();
      for (auto& mGrib2_parameterDef_file : mGrib2_parameterDef_files)
      {
        loadGrib2ParameterDefs(mGrib2_parameterDef_file.c_str());
      }
      mGrib2_parameterDef_modificationTime = tt;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Reloads FMI definition files (parameters, geometries, levels, mappings) when modified. */

void GridDef::updateFmi()
{
  FUNCTION_TRACE
  try
  {
    reloadIfModified(mFmi_parameterDef_files,getModificationTime(mFmi_parameterDef_files),mFmi_parameterDef_modificationTime,
        [&]{ mFmi_parameterDef_records.clear(); mFmiNameToId.clear(); },
        [&](const char *file){ loadFmiParameterDefinitions(file); });

    reloadIfModified(mFmi_geometryGroupDef_files,getModificationTime(mFmi_geometryGroupDef_files),mFmi_geometryGroupDef_modificationTime,
        [&]{ mFmi_geometryGroupDef_records.clear(); },
        [&](const char *file){ loadFmiGeometryGroupDefinitions(file); });

    reloadIfModified(mFmi_levelDef_files,getModificationTime(mFmi_levelDef_files),mFmi_levelDef_modificationTime,
        [&]{ mFmi_levelDef_records.clear(); },
        [&](const char *file){ loadFmiLevelDefinitions(file); });

    reloadIfModified(mFmi_forecastTypeDef_files,getModificationTime(mFmi_forecastTypeDef_files),mFmi_forecastTypeDef_modificationTime,
        [&]{ mFmi_forecastTypeDef_records.clear(); },
        [&](const char *file){ loadFmiForecastTypeDefinitions(file); });

    reloadIfModified(mFmi_processingTypeDef_files,getModificationTime(mFmi_processingTypeDef_files),mFmi_processingTypeDef_modificationTime,
        [&]{ mFmi_processingTypeDef_records.clear(); },
        [&](const char *file){ loadFmiProcessingTypeDefinitions(file); });

    reloadIfModified(mFmi_aggregationDef_files,getModificationTime(mFmi_aggregationDef_files),mFmi_aggregationDef_modificationTime,
        [&]{ mFmi_aggregationDef_records.clear(); },
        [&](const char *file){ loadFmiAggregationDefinitions(file); });

    reloadIfModified(mFmi_parametersFromGrib_files,getModificationTime(mFmi_parametersFromGrib_files),mFmi_parametersFromGrib_modificationTime,
        [&]{ mFmi_parametersFromGrib_records.clear(); mGribIdToFmiId.clear(); },
        [&](const char *file){ loadFmiParameterId_grib(file); });

    reloadIfModified(mFmi_parametersFromNewbase_files,getModificationTime(mFmi_parametersFromNewbase_files),mFmi_parametersFromNewbase_modificationTime,
        [&]{ mFmi_parametersFromNewbase_records.clear(); mNewbaseIdToFmiId.clear(); mFmiIdToNewbaseId.clear(); },
        [&](const char *file){ loadFmiParameterId_newbase(file); });

    reloadIfModified(mFmi_parametersFromNetCdf_files,getModificationTime(mFmi_parametersFromNetCdf_files),mFmi_parametersFromNetCdf_modificationTime,
        [&]{ mFmi_parametersFromNetCdf_records.clear(); mNetCdfNameToFmiId.clear(); },
        [&](const char *file){ loadFmiParameterId_netCdf(file); });

    reloadIfModified(mFmi_levelsFromGrib1_files,getModificationTime(mFmi_levelsFromGrib1_files),mFmi_levelsFromGrib1_modificationTime,
        [&]{ mFmi_levelsFromGrib1_records.clear(); },
        [&](const char *file){ loadFmiLevelId_grib1(file); });

    reloadIfModified(mFmi_levelsFromGrib2_files,getModificationTime(mFmi_levelsFromGrib2_files),mFmi_levelsFromGrib2_modificationTime,
        [&]{ mFmi_levelsFromGrib2_records.clear(); },
        [&](const char *file){ loadFmiLevelId_grib2(file); });

    reloadIfModified(mFmi_levelsFromNewbase_files,getModificationTime(mFmi_levelsFromNewbase_files),mFmi_levelsFromNewbase_modificationTime,
        [&]{ mNewbaseLevelIdToFmiLevelId.clear(); },
        [&](const char *file){ loadFmiLevelId_newbase(file); });

    reloadIfModified(mFmi_geometryDef_files,getModificationTime(mFmi_geometryDef_files),mFmi_geometryDef_modificationTime,
        [&]{ mGridDefinitions1.clear(); mGridDefinitions2.clear(); },
        [&](const char *file){ loadGeometryDefinitions(file); });

  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Reloads newbase parameter definitions when their files have been modified. */

void GridDef::updateNewbase()
{
  FUNCTION_TRACE
  try
  {
    time_t tt = getModificationTime(mNewbase_parameterDef_files);
    if (tt != mNewbase_parameterDef_modificationTime)
    {
      mNewbase_parameterDef_records.clear();
      mNewbaseNameToId.clear();
      for (auto& mNewbase_parameterDef_file : mNewbase_parameterDef_files)
      {
        loadNewbaseParameterDefinitions(mNewbase_parameterDef_file.c_str());
      }
      mNewbase_parameterDef_modificationTime = tt;
    }

  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Reloads NetCDF parameter definitions when their files have been modified. */

void GridDef::updateNetCdf()
{
  FUNCTION_TRACE
  try
  {
    time_t tt = getModificationTime(mNetCdf_parameterDef_files);
    if (tt != mNetCdf_parameterDef_modificationTime)
    {
      mNetCdf_parameterDef_records.clear();
      for (auto& mNetCdf_parameterDef_file : mNetCdf_parameterDef_files)
      {
        loadNetCdfParameterDefinitions(mNetCdf_parameterDef_file.c_str());
      }
      mNetCdf_parameterDef_modificationTime = tt;
    }

  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the number of loaded GRIB1 parameter definitions. */

uint GridDef::getGrib1ParameterDefCount()
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    return mGrib1_parameterDef_records.size();
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Fetches a GRIB1 parameter definition by GRIB parameter id (copy out). */

bool GridDef::getGrib1ParameterDefById(T::GribParamId gribParamId,Grib1ParameterDef& paramDef)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    const auto *def = getGrib1ParameterDefById(gribParamId);
    if (def == nullptr)
      return false;

    paramDef = *def;
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Fetches a GRIB1 parameter definition by FMI parameter id (copy out). */

bool GridDef::getGrib1ParameterDefByFmiId(T::FmiParamId fmiParamId,Grib1ParameterDef& paramDef)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    const auto *def = getGrib1ParameterDefByFmiId(fmiParamId);
    if (def == nullptr)
      return false;

    paramDef = *def;
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Fetches a GRIB1 parameter definition by index (copy out). */

bool GridDef::getGrib1ParameterDefByIndex(uint index,Grib1ParameterDef& paramDef)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    if (index >= C_UINT(mGrib1_parameterDef_records.size()))
      return false;

    paramDef = mGrib1_parameterDef_records[index];
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns a pointer to the GRIB1 parameter definition for the given GRIB parameter id. */

Grib1ParamDef_cptr GridDef::getGrib1ParameterDefById(T::GribParamId gribParamId)
{
  FUNCTION_TRACE
  try
  {
    for (auto& mGrib1_parameterDef_record : mGrib1_parameterDef_records)
    {
      if (mGrib1_parameterDef_record.mGribParameterId == gribParamId)
        return &mGrib1_parameterDef_record;
    }
    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns a pointer to the GRIB1 parameter definition for the given FMI parameter id. */

Grib1ParamDef_cptr GridDef::getGrib1ParameterDefByFmiId(T::FmiParamId fmiParamId)
{
  FUNCTION_TRACE
  try
  {
    FmiParamId_grib_cptr p = getGribParameterMappingByFmiId(fmiParamId);
    if (p)
      return getGrib1ParameterDefById(p->mGribParameterId);

    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the number of loaded GRIB2 parameter definitions. */

uint GridDef::getGrib2ParameterDefCount()
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    return mGrib2_parameterDef_records.size();
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Fetches a GRIB2 parameter definition by GRIB parameter id (copy out). */

bool GridDef::getGrib2ParameterDefById(T::GribParamId gribParamId,Grib2ParameterDef& paramDef)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    const auto *def = getGrib2ParameterDefById(gribParamId);
    if (def == nullptr)
      return false;

    paramDef = *def;
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Fetches a GRIB2 parameter definition by FMI parameter id (copy out). */

bool GridDef::getGrib2ParameterDefByFmiId(T::FmiParamId fmiParamId,Grib2ParameterDef& paramDef)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    const auto *def = getGrib2ParameterDefByFmiId(fmiParamId);
    if (def == nullptr)
      return false;

    paramDef = *def;
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Fetches the GRIB parameter mapping entry for the given FMI parameter id (copy out). */

bool GridDef::getGribParameterMappingByFmiId(T::FmiParamId fmiParamId,FmiParameterId_grib& def)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    const auto *pdef =  getGribParameterMappingByFmiId(fmiParamId);
    if (pdef == nullptr)
      return false;

    def = *pdef;
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Fetches a GRIB2 parameter definition by index (copy out). */

bool GridDef::getGrib2ParameterDefByIndex(uint index,Grib2ParameterDef& paramDef)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    if (index >= C_UINT(mGrib2_parameterDef_records.size()))
      return false;

    paramDef = mGrib2_parameterDef_records[index];
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns a pointer to the GRIB2 parameter definition for the given GRIB parameter id. */

Grib2ParamDef_cptr GridDef::getGrib2ParameterDefById(T::GribParamId gribParamId)
{
  FUNCTION_TRACE
  try
  {
    for (auto& mGrib2_parameterDef_record : mGrib2_parameterDef_records)
    {
      if (mGrib2_parameterDef_record.mGribParameterId == gribParamId)
        return &mGrib2_parameterDef_record;
    }
    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns a pointer to the GRIB2 parameter definition for the given FMI parameter id. */

Grib2ParamDef_cptr GridDef::getGrib2ParameterDefByFmiId(T::FmiParamId fmiParamId)
{
  FUNCTION_TRACE
  try
  {
    FmiParamId_grib_cptr p = getGribParameterMappingByFmiId(fmiParamId);
    if (p)
      return getGrib2ParameterDefById(p->mGribParameterId);

    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Loads GRIB parameter definitions from the given CSV file. */

void GridDef::loadGribParameterDefinitions(const char *filename)
{
  FUNCTION_TRACE
  try
  {
    readCsvRecords(filename,3,[&](char *field[],uint c)
    {
      GribParameterDef rec;

      if (field[0][0] != '\0')
        rec.mGribParameterId = toUInt32(field[0]);

      if (field[1][0] != '\0')
        rec.mParameterName = field[1];

      if (field[2][0] != '\0')
        rec.mParameterUnits = field[2];

      if (field[3][0] != '\0')
        rec.mParameterDescription = field[3];

      mGrib_parameterDef_records.emplace_back(rec);
    });
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Fetches a generic GRIB parameter definition by GRIB parameter id (copy out). */

bool GridDef::getGribParameterDefById(T::GribParamId gribParamId,GribParameterDef&  paramDef)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    const auto *def = getGribParameterDefById(gribParamId);
    if (def == nullptr)
      return false;

    paramDef = *def;
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Fetches a generic GRIB parameter definition by parameter name (copy out). */

bool GridDef::getGribParameterDefByName(const std::string& gribParamName,GribParameterDef&  paramDef)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    const auto *def = getGribParameterDefByName(gribParamName);
    if (def == nullptr)
      return false;

    paramDef = *def;
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns a pointer to the generic GRIB parameter definition for the given GRIB parameter id. */

GribParamDef_cptr GridDef::getGribParameterDefById(T::GribParamId gribParamId)
{
  FUNCTION_TRACE
  try
  {
    for (auto& mGrib_parameterDef_record : mGrib_parameterDef_records)
    {
      if (mGrib_parameterDef_record.mGribParameterId == gribParamId)
        return &mGrib_parameterDef_record;
    }
    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns a pointer to the generic GRIB parameter definition for the given parameter name. */

GribParamDef_cptr GridDef::getGribParameterDefByName(const std::string& gribParamName)
{
  FUNCTION_TRACE
  try
  {
    for (auto& mGrib_parameterDef_record : mGrib_parameterDef_records)
    {
      if (strcasecmp(mGrib_parameterDef_record.mParameterName.c_str(),gribParamName.c_str()) == 0)
        return &mGrib_parameterDef_record;
    }
    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Fetches an FMI geometry group definition by producer name and group type (copy out). */

bool GridDef::getFmiGeometryGroupDef(const char *producerName,uint groupType,FmiGeometryGroupDef& geometryGroupDef)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    const auto *def = getFmiGeometryGroupDef(producerName,groupType);
    if (def == nullptr)
      return false;

    geometryGroupDef = *def;
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Fetches an FMI geometry group definition by geometry group id (copy out). */

bool GridDef::getFmiGeometryGroupDef(uint geometryGroupId,FmiGeometryGroupDef& geometryGroupDef)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    const auto *def = getFmiGeometryGroupDef(geometryGroupId);
    if (def == nullptr)
      return false;

    geometryGroupDef = *def;
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the FMI geometry groups of the given type that contain the geometry id. */

void GridDef::getFmiGeometryGroupsByGeometryId(int geometryId,uint groupType,std::vector<uint>& groupIdentifiers)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    for (auto& mFmi_geometryGroupDef_record : mFmi_geometryGroupDef_records)
    {
      if (mFmi_geometryGroupDef_record.mGroupType == groupType)
      {
        for (auto gIt = mFmi_geometryGroupDef_record.mGeometryIdList.begin(); gIt != mFmi_geometryGroupDef_record.mGeometryIdList.end(); ++gIt)
        {
          if (*gIt == geometryId)
            groupIdentifiers.push_back(mFmi_geometryGroupDef_record.mGeometryGroupId);
        }
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Returns all FMI geometry groups that contain the given geometry id (vector). */

void GridDef::getFmiGeometryGroupsByGeometryId(int geometryId,std::vector<uint>& groupIdentifiers)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    for (auto& mFmi_geometryGroupDef_record : mFmi_geometryGroupDef_records)
    {
      for (auto gIt = mFmi_geometryGroupDef_record.mGeometryIdList.begin(); gIt != mFmi_geometryGroupDef_record.mGeometryIdList.end(); ++gIt)
      {
        if (*gIt == geometryId)
          groupIdentifiers.push_back(mFmi_geometryGroupDef_record.mGeometryGroupId);
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns all FMI geometry groups that contain the given geometry id (set). */

void GridDef::getFmiGeometryGroupsByGeometryId(int geometryId,std::set<uint>& groupIdentifiers)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    for (auto& mFmi_geometryGroupDef_record : mFmi_geometryGroupDef_records)
    {
      for (auto gIt = mFmi_geometryGroupDef_record.mGeometryIdList.begin(); gIt != mFmi_geometryGroupDef_record.mGeometryIdList.end(); ++gIt)
      {
        if (*gIt == geometryId)
          groupIdentifiers.insert(mFmi_geometryGroupDef_record.mGeometryGroupId);
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Fetches an FMI level definition by level id (copy out). */

bool GridDef::getFmiLevelDef(uint levelId,LevelDef& levelDef)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    const auto *def = getFmiLevelDef(levelId);
    if (def == nullptr)
      return false;

    levelDef = *def;
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Fetches an FMI aggregation definition by aggregation id (copy out). */

bool GridDef::getFmiAggregationDef(int aggregationId,AggregationDef& aggregationDef)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    const auto *def = getFmiAggregationDef(aggregationId);
    if (def == nullptr)
      return false;

    aggregationDef = *def;
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Fetches an FMI processing type definition by id (copy out). */

bool GridDef::getFmiProcessingTypeDef(int processingTypeId,ProcessingTypeDef& processingTypeDef)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    const auto *def = getFmiProcessingTypeDef(processingTypeId);
    if (def == nullptr)
      return false;

    processingTypeDef = *def;
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Fetches an FMI forecast type definition by id (copy out). */

bool GridDef::getFmiForecastTypeDef(int forecastTypeId,ForecastTypeDef& forecastTypeDef)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    const auto *def = getFmiForecastTypeDef(forecastTypeId);
    if (def == nullptr)
      return false;

    forecastTypeDef = *def;
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns a pointer to the FMI geometry group definition for the given producer and group type. */

FmiGeomGroupDef_cptr GridDef::getFmiGeometryGroupDef(const char *producerName,uint groupType)
{
  FUNCTION_TRACE
  try
  {
    for (auto& mFmi_geometryGroupDef_record : mFmi_geometryGroupDef_records)
    {
      if (mFmi_geometryGroupDef_record.mGroupType == groupType  &&  strcasecmp(producerName,mFmi_geometryGroupDef_record.mProducerName.c_str())== 0)
        return &mFmi_geometryGroupDef_record;
    }
    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns a pointer to the FMI geometry group definition for the given geometry group id. */

FmiGeomGroupDef_cptr GridDef::getFmiGeometryGroupDef(uint geometryGroupId)
{
  FUNCTION_TRACE
  try
  {
    for (auto& mFmi_geometryGroupDef_record : mFmi_geometryGroupDef_records)
    {
      if (mFmi_geometryGroupDef_record.mGeometryGroupId == geometryGroupId)
        return &mFmi_geometryGroupDef_record;
    }
    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns a pointer to the FMI level definition for the given level id. */

LevelDef_cptr GridDef::getFmiLevelDef(uint levelId)
{
  FUNCTION_TRACE
  try
  {
    for (auto& mFmi_levelDef_record : mFmi_levelDef_records)
    {
      if (mFmi_levelDef_record.mLevelId == levelId)
        return &mFmi_levelDef_record;
    }
    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns a pointer to the FMI forecast type definition for the given forecast type id. */

ForecastTypeDef_cptr GridDef::getFmiForecastTypeDef(int forecastTypeId)
{
  FUNCTION_TRACE
  try
  {
    for (auto& mFmi_forecastTypeDef_record : mFmi_forecastTypeDef_records)
    {
      if (mFmi_forecastTypeDef_record.mForecastTypeId == forecastTypeId)
        return &mFmi_forecastTypeDef_record;
    }
    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns a pointer to the FMI processing type definition for the given processing type id. */

ProcessingTypeDef_cptr GridDef::getFmiProcessingTypeDef(int processingTypeId)
{
  FUNCTION_TRACE
  try
  {
    for (auto& mFmi_processingTypeDef_record : mFmi_processingTypeDef_records)
    {
      if (mFmi_processingTypeDef_record.mProcessingTypeId == processingTypeId)
        return &mFmi_processingTypeDef_record;
    }
    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Loads GRIB1 parameter definitions from the given CSV file. */

void GridDef::loadGrib1ParameterDefs(const char *filename)
{
  FUNCTION_TRACE
  try
  {
    readCsvRecords(filename,1,[&](char *field[],uint c)
    {
      Grib1ParameterDef rec;

      if (field[0][0] != '\0')
        rec.mGribParameterId = toUInt32(field[0]);

      if (field[1][0] != '\0')
      {
        std::vector<std::string> partList;
        splitString(field[1],',',partList);

        for (auto& it : partList)
        {
          std::vector<std::string> list;
          splitString(it,'=',list);
          if (list.size() == 2)
          {
            rec.mParameterList.emplace_back(stringFactory.create(list[0].c_str()),list[1]);
          }
        }
      }
      mGrib1_parameterDef_records.emplace_back(rec);
    });
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Loads GRIB2 parameter definitions from the given CSV file. */

void GridDef::loadGrib2ParameterDefs(const char *filename)
{
  FUNCTION_TRACE
  try
  {
    readCsvRecords(filename,1,[&](char *field[],uint c)
    {
      Grib2ParameterDef rec;

      if (field[0][0] != '\0')
        rec.mGribParameterId = toUInt32(field[0]);

      if (field[1][0] != '\0')
      {
        std::vector<std::string> partList;
        splitString(field[1],',',partList);

        for (auto& it : partList)
        {
          std::vector<std::string> list;
          splitString(it,'=',list);
          if (list.size() == 2)
          {
            rec.mParameterList.emplace_back(stringFactory.create(list[0].c_str()),list[1]);
          }
        }
      }

      mGrib2_parameterDef_records.emplace_back(rec);
    });
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Loads FMI level definitions from the given CSV file. */

void GridDef::loadFmiLevelDefinitions(const char *filename)
{
  FUNCTION_TRACE
  try
  {
    readCsvRecords(filename,3,[&](char *field[],uint c)
    {
      LevelDef rec;

      if (field[0][0] != '\0')
        rec.mLevelId = toUInt32(field[0]);

      if (field[1][0] != '\0')
        rec.mName = field[1];

      if (field[2][0] != '\0')
        rec.mType = toUInt32(field[2]);

      if (field[3][0] != '\0')
        rec.mDescription = field[3];

      if (c > 4  && field[4][0] != '\0')
        rec.mUnits = field[4];

      mFmi_levelDef_records.emplace_back(rec);
    });
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Loads FMI geometry group definitions from the given CSV file. */

void GridDef::loadFmiGeometryGroupDefinitions(const char *filename)
{
  FUNCTION_TRACE
  try
  {
    readCsvRecords(filename,4,[&](char *field[],uint c)
    {
      FmiGeometryGroupDef rec;

      if (field[0][0] != '\0')
        rec.mGeometryGroupId = toUInt32(field[0]);

      if (field[1][0] != '\0')
        rec.mGroupType = toUInt32(field[1]);

      if (field[2][0] != '\0')
        rec.mProducerName = field[2];

      if (field[3][0] != '\0')
        splitString(field[3],',',rec.mGeometryIdList);

      mFmi_geometryGroupDef_records.emplace_back(rec);
    });
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Loads FMI forecast type definitions from the given CSV file. */

void GridDef::loadFmiForecastTypeDefinitions(const char *filename)
{
  FUNCTION_TRACE
  try
  {
    readCsvRecords(filename,2,[&](char *field[],uint c)
    {
      ForecastTypeDef rec;

      if (field[0][0] != '\0')
        rec.mForecastTypeId = toInt32(field[0]);

      if (field[1][0] != '\0')
        rec.mName = field[1];

      if (field[2][0] != '\0')
        rec.mDescription = field[2];

      mFmi_forecastTypeDef_records.emplace_back(rec);
    });
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Loads FMI processing type definitions from the given CSV file. */

void GridDef::loadFmiProcessingTypeDefinitions(const char *filename)
{
  FUNCTION_TRACE
  try
  {
    readCsvRecords(filename,2,[&](char *field[],uint c)
    {
      ProcessingTypeDef rec;

      if (field[0][0] != '\0')
        rec.mProcessingTypeId = toInt32(field[0]);

      if (field[1][0] != '\0')
        rec.mName = field[1];

      if (field[2][0] != '\0')
        rec.mDescription = field[2];

      mFmi_processingTypeDef_records.emplace_back(rec);
    });
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Loads FMI aggregation definitions from the given CSV file. */

void GridDef::loadFmiAggregationDefinitions(const char *filename)
{
  FUNCTION_TRACE
  try
  {
    readCsvRecords(filename,2,[&](char *field[],uint c)
    {
      AggregationDef rec;

      if (field[0][0] != '\0')
        rec.mAggregationId = toInt32(field[0]);

      if (field[1][0] != '\0')
        rec.mName = field[1];

      if (field[2][0] != '\0')
        rec.mDescription = field[2];

      mFmi_aggregationDef_records.emplace_back(rec);
    });
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Loads the FMI parameter mappings to GRIB parameters from the given CSV file. */

void GridDef::loadFmiParameterId_grib(const char *filename)
{
  FUNCTION_TRACE
  try
  {
    readCsvRecords(filename,2,[&](char *field[],uint c)
    {
      FmiParameterId_grib rec;

      if (field[0][0] != '\0')
      {
        if (isdigit(field[0][0]))
        {
          rec.mFmiParameterId = toUInt32(field[0]);
        }
        else
        {
          const auto *def = getFmiParameterDefByName(field[0]);
          if (def)
            rec.mFmiParameterId = def->mFmiParameterId;
        }
      }

      if (field[1][0] != '\0')
        rec.mGribParameterId = toUInt32(field[1]);

      if (field[2][0] != '\0')
        rec.mConversionFunction = field[2];

      if (c > 3 && field[3][0] != '\0')
        rec.mReverseConversionFunction = field[3];

      mFmi_parametersFromGrib_records.insert(std::pair<uint,FmiParameterId_grib>(rec.mFmiParameterId,rec));
      mGribIdToFmiId.insert(std::pair<uint,uint>(rec.mGribParameterId,rec.mFmiParameterId));
    });
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Loads the FMI parameter mappings to newbase parameters from the given CSV file. */

void GridDef::loadFmiParameterId_newbase(const char *filename)
{
  FUNCTION_TRACE
  try
  {
    readCsvRecords(filename,2,[&](char *field[],uint c)
    {
      FmiParameterId_newbase rec;

      if (field[0][0] != '\0' && isdigit(field[0][0]))
      {
        rec.mFmiParameterId = toUInt32(field[0]);
      }
      else if (field[0][0] != '\0')
      {
        const auto *def = getFmiParameterDefByName(field[0]);
        if (def)
          rec.mFmiParameterId = def->mFmiParameterId;
      }

      if (field[1][0] != '\0' && isdigit(field[1][0]))
      {
        rec.mNewbaseParameterId = toUInt32(field[1]);
      }
      else if (field[1][0] != '\0')
      {
        const auto *def = getNewbaseParameterDefByName(field[1]);
        if (def)
          rec.mNewbaseParameterId = def->mNewbaseParameterId;
      }

      if (field[2][0] != '\0')
        rec.mConversionFunction = field[2];

      if (c > 3 && field[3][0] != '\0')
        rec.mReverseConversionFunction = field[3];

      mFmi_parametersFromNewbase_records.insert(std::pair<uint,FmiParameterId_newbase>(rec.mFmiParameterId,rec));
      if (rec.mConversionFunction.empty())
        mNewbaseIdToFmiId.insert(std::pair<uint,uint>(rec.mNewbaseParameterId,rec.mFmiParameterId));

      if (rec.mReverseConversionFunction.empty())
        mFmiIdToNewbaseId.insert(std::pair<uint,uint>(rec.mFmiParameterId,rec.mNewbaseParameterId));
    });
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Loads the FMI parameter mappings to NetCDF parameters from the given CSV file. */

void GridDef::loadFmiParameterId_netCdf(const char *filename)
{
  FUNCTION_TRACE
  try
  {
    readCsvRecords(filename,2,[&](char *field[],uint c)
    {
      FmiParameterId_netCdf rec;

      if (field[0][0] != '\0')
      {
        if (isdigit(field[0][0]))
        {
          rec.mFmiParameterId = toUInt32(field[0]);
        }
        else
        {
          const auto *def = getFmiParameterDefByName(field[0]);
          if (def)
            rec.mFmiParameterId = def->mFmiParameterId;
        }
      }

      if (field[1][0] != '\0')
        rec.mNetCdfParameterName = field[1];

      if (field[2][0] != '\0')
        rec.mConversionFunction = field[2];

      if (c > 3 && field[3][0] != '\0')
        rec.mReverseConversionFunction = field[3];

      //rec.print(std::cout,0,0);

      mFmi_parametersFromNetCdf_records.insert(std::pair<uint,FmiParameterId_netCdf>(rec.mFmiParameterId,rec));
      std::string key = toUpperString(rec.mNetCdfParameterName);
      mNetCdfNameToFmiId.insert(std::pair<std::string,uint>(key,rec.mFmiParameterId));
    });
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Loads FMI parameter definitions from the given CSV file. */

void GridDef::loadFmiParameterDefinitions(const char *filename)
{
  FUNCTION_TRACE
  try
  {
    readCsvRecords(filename,3,[&](char *field[],uint c)
    {
      FmiParameterDef rec;

      if (field[0][0] != '\0')
        rec.mFmiParameterId = toUInt32(field[0]);

      if (field[1][0] != '\0')
        rec.mParameterName = field[1];

      if (field[2][0] != '\0')
        rec.mParameterUnits = field[2];

      if (field[3][0] != '\0')
        rec.mParameterDescription = field[3];

      if (c > 4 &&  field[4][0] != '\0')
        rec.mAreaInterpolationMethod = toInt16(field[4]);

      if (c > 5 &&  field[5][0] != '\0')
        rec.mTimeInterpolationMethod = toInt16(field[5]);

      if (c > 6 &&  field[6][0] != '\0')
        rec.mLevelInterpolationMethod = toInt16(field[6]);

      if (c > 7 &&  field[7][0] != '\0')
        rec.mDefaultPrecision = toInt16(field[7]);

      mFmi_parameterDef_records.insert(std::pair<uint,FmiParameterDef>(rec.mFmiParameterId,rec));
      std::string key = toUpperString(rec.mParameterName);
      mFmiNameToId.insert(std::pair<std::string,uint>(key,rec.mFmiParameterId));
    });
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Loads the FMI level mappings to GRIB1 levels from the given CSV file. */

void GridDef::loadFmiLevelId_grib1(const char *filename)
{
  FUNCTION_TRACE
  try
  {
    readCsvRecords(filename,2,[&](char *field[],uint c)
    {
      FmiLevelId_grib rec;

      if (field[0][0] != '\0')
        rec.mFmiLevelId = toUInt32(field[0]);

      if (field[1][0] != '\0')
      {
        std::vector<std::string> partList;
        splitString(field[1],',',partList);

        for (auto& it : partList)
        {
          std::vector<std::string> list;
          splitString(it,'=',list);
          if (list.size() == 2)
          {
            rec.mParameterList.emplace_back(stringFactory.create(list[0].c_str()),list[1]);
          }
        }
      }

      mFmi_levelsFromGrib1_records.emplace_back(rec);
    });
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Loads the FMI level mappings to GRIB2 levels from the given CSV file. */

void GridDef::loadFmiLevelId_grib2(const char *filename)
{
  FUNCTION_TRACE
  try
  {
    readCsvRecords(filename,2,[&](char *field[],uint c)
    {
      FmiLevelId_grib rec;

      if (field[0][0] != '\0')
        rec.mFmiLevelId = toUInt32(field[0]);

      if (field[1][0] != '\0')
      {
        std::vector<std::string> partList;
        splitString(field[1],',',partList);

        for (auto& it : partList)
        {
          std::vector<std::string> list;
          splitString(it,'=',list);
          if (list.size() == 2)
          {
            rec.mParameterList.emplace_back(stringFactory.create(list[0].c_str()),list[1]);
          }
        }
      }

      mFmi_levelsFromGrib2_records.emplace_back(rec);
    });
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Loads the FMI level mappings to newbase levels from the given CSV file. */

void GridDef::loadFmiLevelId_newbase(const char *filename)
{
  FUNCTION_TRACE
  try
  {
    FILE *file = fopen(filename,"re");
    if (file == nullptr)
    {
      Fmi::Exception exception(BCP,"Cannot open file!");
      exception.addParameter("Filename",std::string(filename));
      throw exception;
    }

    char st[1000];

    while (fgets(st,1000,file) != nullptr)
    {
      if (st[0] != '#')
      {
        char *field[100];
        uint c = splitCsvFields(st,field);

        if (c >= 2)
        {
          uint fmiLevelId = 0;
          uint newbaseLevelId = 0;

          if (field[0][0] != '\0')
            fmiLevelId = toUInt32(field[0]);

          if (field[1][0] != '\0')
            newbaseLevelId = toUInt32(field[1]);

          if (newbaseLevelId != 0 || fmiLevelId != 0)
            mNewbaseLevelIdToFmiLevelId.insert(std::pair<uint,uint>(newbaseLevelId,fmiLevelId));
        }
      }
    }
    (void)fclose(file);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the FMI level id corresponding to the given newbase level id. */

uint GridDef::getFmiLevelIdByNewbaseLevelId(uint newbaseLevelId)
{
  FUNCTION_TRACE
  try
  {
    auto f = mNewbaseLevelIdToFmiLevelId.find(newbaseLevelId);
    if (f != mNewbaseLevelIdToFmiLevelId.end())
      return f->second;

    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Loads newbase parameter definitions from the given CSV file. */

void GridDef::loadNewbaseParameterDefinitions(const char *filename)
{
  FUNCTION_TRACE
  try
  {
    readCsvRecords(filename,1,[&](char *field[],uint c)
    {
      NewbaseParameterDef rec;

      if (field[0][0] != '\0')
        rec.mNewbaseParameterId = toUInt32(field[0]);

      if (field[1][0] != '\0')
        rec.mParameterName = field[1];

      if (c > 2  &&  field[2][0] != '\0')
        rec.mFmiName = field[2];

      mNewbase_parameterDef_records.insert(std::pair<uint,NewbaseParameterDef>(rec.mNewbaseParameterId,rec));
      std::string key = toUpperString(rec.mParameterName);
      mNewbaseNameToId.insert(std::pair<std::string,uint>(key,rec.mNewbaseParameterId));
    });
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Loads NetCDF parameter definitions from the given CSV file. */

void GridDef::loadNetCdfParameterDefinitions(const char *filename)
{
  FUNCTION_TRACE
  try
  {
    readCsvRecords(filename,1,[&](char *field[],uint c)
    {
      NetCdfParameterDef rec;

      if (field[0][0] != '\0')
        rec.mParameterName = field[0];

      if (field[1][0] != '\0')
        rec.mFmiLevelId = field[1];

      if (c > 2 && field[2][0] != '\0')
        rec.mParameterUnits = field[2];

      mNetCdf_parameterDef_records.insert(std::pair<std::string,NetCdfParameterDef>(toUpperString(rec.mParameterName),rec));
    });
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the latlon corner coordinates of the given grid geometry. */

bool GridDef::getGridLatLonAreaByGeometryId(T::GeometryId geometryId,T::Coordinate& topLeft,T::Coordinate& topRight,T::Coordinate& bottomLeft,T::Coordinate& bottomRight)
{
  FUNCTION_TRACE
  try
  {
    auto g2 = GridDef::getGrib2DefinitionByGeometryId(geometryId);
    if (g2)
    {
      return g2->getGridLatLonArea(topLeft,topRight,bottomLeft,bottomRight);
    }

    auto g1 = GridDef::getGrib1DefinitionByGeometryId(geometryId);
    if (g1)
    {
      return g1->getGridLatLonArea(topLeft,topRight,bottomLeft,bottomRight);
    }

    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the average grid cell width and height for the given geometry. */

bool GridDef::getGridCellAverageSizeByGeometryId(T::GeometryId geometryId,double& width,double& height)
{
  FUNCTION_TRACE
  try
  {
    auto g2 = GridDef::getGrib2DefinitionByGeometryId(geometryId);
    if (g2)
    {
      g2->getGridCellAverageSize(width,height);
      if (width != 0  &&  height != 0)
        return true;
    }

    auto g1 = GridDef::getGrib1DefinitionByGeometryId(geometryId);
    if (g1)
    {
      g1->getGridCellAverageSize(width,height);
      if (width != 0  &&  height != 0)
        return true;
    }

    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the grid coordinates in the original projection for the given geometry. */

T::Coordinate_svec GridDef::getGridOriginalCoordinatesByGeometryId(T::GeometryId  geometryId)
{
  FUNCTION_TRACE
  try
  {
    auto g2 = GridDef::getGrib2DefinitionByGeometryId(geometryId);
    if (g2)
      return g2->getGridOriginalCoordinates();

    auto g1 = GridDef::getGrib1DefinitionByGeometryId(geometryId);
    if (g1)
      return g1->getGridOriginalCoordinates();

    T::Coordinate_svec empty(new T::Coordinate_vec());
    return empty;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





// Use the same definition priority as getGridLatLonCoordinatesByGeometryId.
// Only regular, unrotated grids have independent longitude and latitude axes.
bool GridDef::getRegularLatLonAxes(T::GeometryId id, std::vector<double>& lon, std::vector<double>& lat)
{
  AutoReadLock lock(&mModificationLock);
  if (auto g = getGrib2DefinitionByGeometryId(id))
  {
    const auto* regular = dynamic_cast<const GRIB2::LatLonImpl*>(g.get());
    return regular && typeid(*regular) == typeid(GRIB2::LatLonImpl) &&
           regular->getLatLonAxes(lon, lat);
  }
  if (auto g = getGrib1DefinitionByGeometryId(id))
  {
    const auto* regular = dynamic_cast<const GRIB1::LatLonImpl*>(g.get());
    return regular && typeid(*regular) == typeid(GRIB1::LatLonImpl) &&
           regular->getLatLonAxes(lon, lat);
  }
  return false;
}

/*! \brief Returns the latlon coordinates of all grid points for the given geometry. */

T::Coordinate_svec GridDef::getGridLatLonCoordinatesByGeometryId(T::GeometryId  geometryId)
{
  FUNCTION_TRACE
  try
  {
    auto g2 = GridDef::getGrib2DefinitionByGeometryId(geometryId);
    if (g2)
    {
      return g2->getGridLatLonCoordinates();
    }

    auto g1 = GridDef::getGrib1DefinitionByGeometryId(geometryId);
    if (g1)
    {
      return g1->getGridLatLonCoordinates();
    }

    // Coordinates not found by the geometry
    T::Coordinate_svec empty(new T::Coordinate_vec());
    return empty;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





namespace
{
/*! \brief Sets the latlon coordinates of the geometry definition, flipping the rows if requested. */

void setGeometryLatLonCoordinates(GRIB2::GridDef_sptr& def,const char *flipped,T::Coordinate_svec& latLonCoordinates)
{
  if (!flipped)
  {
    latLonCoordinates = def->getGridLatLonCoordinates();
    return;
  }

  auto originalCoords = def->getGridLatLonCoordinates();
  int sz = originalCoords->size();

  if (sz)
  {
    T::Coordinate_svec newCoords(new T::Coordinate_vec());
    newCoords->reserve(sz);

    T::Dimensions d = def->getGridDimensions();
    int nx = d.nx();
    int ny = d.ny();

    for (int y = ny-1; y >= 0; y--)
    {
      for (int x = 0; x < nx; x++)
      {
        auto cc = (*originalCoords)[y*nx + x];
        newCoords->emplace_back(cc);
      }
    }

    latLonCoordinates = newCoords;
  }
}





/*! \brief Sets the grid size and the original cell size attributes of the geometry definition. */

void setGeometryAttributes(GRIB2::GridDef_sptr& def,T::AttributeList& attributeList,uint& width,uint& height)
{
  // If we have valid geometry definition then we know the grid width and the height.

  T::Dimensions d = def->getGridDimensions();
  width = d.nx();
  height = d.ny();
  attributeList.setAttribute("grid.original.reverseYDirection",Fmi::to_string((int)def->reverseYDirection()));
  attributeList.setAttribute("grid.original.reverseXDirection",Fmi::to_string((int)def->reverseXDirection()));

  double wm = 0;
  double hm = 0;
  if (def->getGridMetricCellSize(wm,hm))
  {
    attributeList.setAttribute("grid.cell.width",Fmi::to_string(wm));
    attributeList.setAttribute("grid.cell.height",Fmi::to_string(hm));
  }
  else
  {
    attributeList.setAttribute("grid.original.cell.width.degrees",Fmi::to_string(wm));
    attributeList.setAttribute("grid.original.cell.height.degrees",Fmi::to_string(hm));

    def->getGridCellAverageSize(wm,hm);
    attributeList.setAttribute("grid.original.cell.width",Fmi::to_string(wm));
    attributeList.setAttribute("grid.original.cell.height",Fmi::to_string(hm));
  }
}





/*! \brief Resolves the geometry definition by the geometry id or by the geometry string. Returns
    false if the geometry definition is requested but it cannot be resolved. */

bool resolveGeometryDefinition(GridDef& gridDefinitions,T::AttributeList& attributeList,const char *geometryIdStr,const char *geometryStringStr,const char *flipped,T::Coordinate_svec& latLonCoordinates,uint& width,uint& height)
{
  // Checking if the geometry is defined by the geometryId

  GRIB2::GridDef_sptr def;
  if (geometryIdStr)
  {
    def = gridDefinitions.getGrib2DefinitionByGeometryId(toInt32(geometryIdStr));
    if (!def)
      return false;

    setGeometryLatLonCoordinates(def,flipped,latLonCoordinates);
  }


  // Checking if the geometry is defigned by the geometry string

  if (!def &&  geometryStringStr)
  {
    auto *defPtr = Identification::gridDef.createGrib2GridDefinition(geometryStringStr);
    if (!defPtr)
      return false;

    def.reset(defPtr);
    latLonCoordinates = def->getGridLatLonCoordinates();
  }

  if (def)
    setGeometryAttributes(def,attributeList,width,height);

  return true;
}





/*! \brief The grid size related attributes. */

struct GridSizeAttributes
{
  const char *gridWidthStr = nullptr;
  const char *gridHeightStr = nullptr;
  const char *gridCountSizeStr = nullptr;
  const char *gridCellWidthStr = nullptr;
  const char *gridCellHeightStr = nullptr;
  const char *gridCellWidthDegrStr = nullptr;
  const char *gridCellHeightDegrStr = nullptr;
  const char *gridOriginalProjectionStr = nullptr;

  explicit GridSizeAttributes(T::AttributeList& attributeList)
  {
    gridWidthStr = attributeList.getAttributeValue("grid.width");
    gridHeightStr = attributeList.getAttributeValue("grid.height");
    gridCountSizeStr = attributeList.getAttributeValue("grid.countSize");
    gridCellWidthStr = attributeList.getAttributeValue("grid.original.cell.width");
    gridCellHeightStr = attributeList.getAttributeValue("grid.original.cell.height");
    gridCellWidthDegrStr = attributeList.getAttributeValue("grid.original.cell.width.degrees");
    gridCellHeightDegrStr = attributeList.getAttributeValue("grid.original.cell.height.degrees");
    gridOriginalProjectionStr = attributeList.getAttributeValue("grid.original.projectionType");
  }
};





/*! \brief Checks if the grid size should be counted from the original cell size. */

bool isCountSize(const GridSizeAttributes& attr)
{
  bool countSize = false;

  if (attr.gridCountSizeStr)
  {
    bool res = (bool)toInt32(attr.gridCountSizeStr);
    if (res  &&  attr.gridCellWidthStr  &&  attr.gridCellHeightStr)
      countSize = true;
  }

  if (!attr.gridWidthStr &&  !attr.gridHeightStr)
    countSize = true;

  return countSize;
}





/*! \brief Initializes the spatial reference from the URN, the proj4 or the CRS definition. */

void setSpatialReference(OGRSpatialReference& sr,const char *urnStr,const char *proj4Str,const char *crsStr,bool proj4BeforeCrs)
{
  if (urnStr)
  {
    std::string urn = urnStr;
    if (strncasecmp(urnStr,"urn:ogc:def:crs:",16) != 0)
      urn = std::string("urn:ogc:def:crs:") + urnStr;

    if (sr.importFromURN(urn.c_str()) != OGRERR_NONE)
      throw Fmi::Exception(BCP, "Invalid urn '" + std::string(urnStr) + "'!").addParameter("GDAL error",CPLGetLastErrorMsg());
  }
  else if (proj4Str && (proj4BeforeCrs || !crsStr))
  {
    OGRErr err = sr.SetFromUserInput(proj4Str,OGRSpatialReference::SET_FROM_USER_INPUT_LIMITATIONS_get());
    if (err != OGRERR_NONE)
      throw Fmi::Exception(BCP, "Invalid proj4 '" + std::string(proj4Str) + "'!").addParameter("GDAL error",CPLGetLastErrorMsg());
  }
  else if (crsStr)
  {
    OGRErr err = sr.SetFromUserInput(crsStr,OGRSpatialReference::SET_FROM_USER_INPUT_LIMITATIONS_get());
    if (err != OGRERR_NONE)
      throw Fmi::Exception(BCP, "Invalid crs '" + std::string(crsStr) + "'!").addParameter("GDAL error",CPLGetLastErrorMsg());
  }

  sr.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);
}





/*! \brief Transforms the latlon bounding box into the target projection. */

void transformLatLonBox(OGRSpatialReference& sr_latlon,OGRSpatialReference& sr,const std::vector<double>& aa,std::vector<double>& cc,bool& targetIsLatlon)
{
  std::shared_ptr<OGRCoordinateTransformation> reverseTransformation = make_ptr(OGRCreateCoordinateTransformation(&sr_latlon,&sr));
  if (not reverseTransformation)
  {
    throw Fmi::Exception(BCP,"Cannot create coordinate transformation!").addParameter("GDAL error",CPLGetLastErrorMsg());
  }

  double lon1 = aa[0];
  double lat1 = aa[1];
  double lon2 = aa[2];
  double lat2 = aa[3];

  int ok1 = 0;
  int ok2 = 0;
  int rc1 = reverseTransformation->Transform(1, &lon1, &lat1, nullptr, &ok1);
  int rc2 = reverseTransformation->Transform(1, &lon2, &lat2, nullptr, &ok2);

  // Do not silently use an unchanged (failed) result as projected coordinates
  if (!(rc1 && ok1 && rc2 && ok2))
    throw Fmi::Exception(BCP, "Failed to transform latlon bbox to the requested crs");

  cc.emplace_back(lon1);
  cc.emplace_back(lat1);
  cc.emplace_back(lon2);
  cc.emplace_back(lat2);

  if (lon1 == aa[0]  &&  lat1 == aa[1]  && lon2 == aa[2]  &&  lat2 == aa[3])
    targetIsLatlon = true;
}





/*! \brief Counts the grid size from the original cell size. */

void countGridSizeByCellSize(const GridSizeAttributes& attr,const std::vector<double>& cc,bool targetIsLatlon,double diffx,double diffy,uint& width,uint& height)
{
  // Size of the original grid cell (this might be metric or in degrees)
  double dxx = toDouble(attr.gridCellWidthStr);
  double dyy = toDouble(attr.gridCellHeightStr);

  int origProjectionType = 0;
  if (attr.gridOriginalProjectionStr)
    origProjectionType = toInt32(attr.gridOriginalProjectionStr);

  if (!targetIsLatlon)
  {
    // The target projection is metric

    width = C_UINT(fabs(diffx) / (dxx*1000) + 1);
    height = C_UINT(fabs(diffy) / (dyy*1000) + 1);
    return;
  }

  // The target projection is latlon

  if (origProjectionType == T::GridProjectionValue::LatLon || origProjectionType == T::GridProjectionValue::RotatedLatLon)
  {
    // The source projection is also latlon.
    if (attr.gridCellWidthDegrStr  &&  attr.gridCellHeightDegrStr)
    {
      dxx = toDouble(attr.gridCellWidthDegrStr);
      dyy = toDouble(attr.gridCellHeightDegrStr);
    }

    width = C_UINT(fabs(diffx) / dxx + 1);
    height = C_UINT(fabs(diffy) / dyy + 1);
  }
  else
  {
    // The source is metric

    // Counting metric width and height of the target projection

    double longitudes = (cc[2]-cc[0]);
    double latitudes = (cc[3]-cc[1]);

    double centerLongitude = cc[0] + longitudes/2;
    double centerLatitude = cc[1] + latitudes/2;

    double w = latlon_width(centerLatitude,longitudes);
    double h = latlon_height(centerLongitude,latitudes);

    // Width and height (in pixels) for the new grid

    width =  C_UINT(w/dxx);
    height = C_UINT(h/dyy);
  }
}





/*! \brief Counts the grid size and the grid cell size of the new grid. */

void countGridSize(const GridSizeAttributes& attr,const std::vector<double>& cc,bool targetIsLatlon,bool countSize,uint& width,uint& height,double& dx,double& dy)
{
  double diffx = cc[2] - cc[0];
  double diffy = cc[3] - cc[1];

  if (!countSize  &&  attr.gridWidthStr  &&  attr.gridHeightStr)
  {
    width = toUInt32(attr.gridWidthStr);
    height = toUInt32(attr.gridHeightStr);

    dx = diffx / C_DOUBLE(width-1);
    dy = diffy / C_DOUBLE(height-1);
  }
  else if (attr.gridCellWidthStr  &&  attr.gridCellHeightStr)
  {
    // Trying to define width and height for the new grid.

    countGridSizeByCellSize(attr,cc,targetIsLatlon,diffx,diffy,width,height);

    if (attr.gridWidthStr  &&  attr.gridHeightStr)
    {
      uint w = toUInt32(attr.gridWidthStr);
      uint h = toUInt32(attr.gridHeightStr);

      if (width >= w  ||  height >= h)
      {
        width = w;
        height = h;
      }
    }

    dx = diffx / C_DOUBLE(width-1);
    dy = diffy / C_DOUBLE(height-1);
  }

  if (width == 0 || height == 0 || width > 10000 || height > 10000)
  {
    Fmi::Exception exception(BCP,"Invalid grid size!");
    exception.addParameter("width",std::to_string(width));
    exception.addParameter("height",std::to_string(height));
    throw exception;
  }
}





/*! \brief Creates the grid coordinates in the target projection (if requested) and in latlon. */

void createGridCoordinates(OGRCoordinateTransformation& transformation,const std::vector<double>& cc,uint width,uint height,double dx,double dy,T::Coordinate_svec& latLonCoordinates,T::Coordinate_vec *coordinates)
{
  uint sz = width*height;

  if (!latLonCoordinates)
    latLonCoordinates = std::make_shared<T::Coordinate_vec>();

  latLonCoordinates->reserve(sz);

  auto *lon = new double[sz+1];
  auto *lat = new double[sz+1];

  std::unique_ptr<double[]> rlat(lat);
  std::unique_ptr<double[]> rlon(lon);

  double yy = cc[1];
  int c = 0;
  for (uint y=0; y<height; y++)
  {
    double xx = cc[0];
    for (uint x=0; x<width; x++)
    {
      lon[c] = xx;
      lat[c] = yy;

      if (coordinates != nullptr)
        coordinates->emplace_back(xx,yy);

      xx = xx + dx;
      c++;
    }
    yy = yy + dy;
  }

  transformation.Transform(c,lon,lat);

  for (int t=0; t<c; t++)
  {
    latLonCoordinates->emplace_back(getLongitude(lon[t]),lat[t]);
  }
}





/*! \brief Sets the llbox (and the bbox if the target is latlon) attributes from the corner coordinates. */

void setLatLonBoxAttributes(T::AttributeList& attributeList,T::Coordinate_svec& latLonCoordinates,const char *flipped,bool targetIsLatlon)
{
  int last = latLonCoordinates->size() - 1;
  std::string tmp = fmt::format("{:.15f},{:.15f},{:.15f},{:.15f}",(*latLonCoordinates)[0].x(),(*latLonCoordinates)[0].y(),(*latLonCoordinates)[last].x(),(*latLonCoordinates)[last].y());


  if (!flipped)
    attributeList.setAttribute("grid.llbox",tmp);

  if (targetIsLatlon &&  !flipped)
    attributeList.setAttribute("grid.bbox",tmp);
}





/*! \brief Creates the grid defined by the projection and the bounding box. If the coordinates
    pointer is given then also the projected coordinates are returned. */

void createProjectedGrid(T::AttributeList& attributeList,const GridSizeAttributes& attr,const char *urnStr,const char *proj4Str,const char *crsStr,bool proj4BeforeCrs,const char *bboxStr,const char *llboxStr,bool countSize,bool& targetIsLatlon,uint& width,uint& height,T::Coordinate_svec& latLonCoordinates,T::Coordinate_svec *coordinates)
{
  // If the geometry id defined by the URN / CRS then we need to the bounding box coordinates and preferred grid width and height.

  std::vector<double> aa;
  std::vector<double> bb;

  if (bboxStr)
    splitString(bboxStr,',',aa);

  if (llboxStr)
  {
    splitString(llboxStr,',',bb);
    if (bboxStr == nullptr)
      aa = bb;
  }

  // The target is latlon if its bounding box is equal to its latlon bounding box. A latlon
  // bounding box given alone does not tell this: it is compared with the bounding box counted
  // from it below (transformLatLonBox). Otherwise the latlon box would be returned as the
  // bounding box of a projected or a rotated latlon grid, which gives a wrong grid when the same
  // attributes are used again.

  if (bboxStr  &&  aa.size() == 4  &&  bb.size() == 4 && aa[0] == bb[0]  &&  aa[1] == bb[1]  &&  aa[2] == bb[2]  &&  aa[3] == bb[3])
    targetIsLatlon = true;

  if (aa.size() != 4)
    return;

  std::vector<double> cc;

  OGRSpatialReference sr_latlon;
  // Use the well-known WGS84 geographic CRS rather than importFromEPSG(4326);
  // the latter carries an authority (lat,lon) axis order that older GDAL/PROJ
  // versions may not fully override with the traditional axis mapping, which
  // can make the latlon->projected transform fail and leave the coordinates
  // unchanged (then used as projected metres, producing a degenerate grid).
  sr_latlon.SetWellKnownGeogCS("WGS84");
  sr_latlon.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);

  OGRSpatialReference sr;
  setSpatialReference(sr,urnStr,proj4Str,crsStr,proj4BeforeCrs);

  auto transformation = make_ptr(OGRCreateCoordinateTransformation(&sr,&sr_latlon));
  if (not transformation)
    throw Fmi::Exception(BCP,"Cannot create coordinate transformation!").addParameter("GDAL error",CPLGetLastErrorMsg());

  if (bboxStr)
    cc = aa;
  else if (llboxStr)
    transformLatLonBox(sr_latlon,sr,aa,cc,targetIsLatlon);

  // The coordinates of the target are degrees also if it is a rotated latlon grid, or a latlon
  // grid whose bounding box was given without the latlon bounding box.

  bool degrees = (targetIsLatlon  ||  !sr.IsProjected());

  // The longitudes of a latlon grid increase from the first corner to the last one. If the last
  // longitude is not greater than the first one, the grid crosses the antimeridian (170 ... -170)
  // or goes around the globe (0 ... -0.1): the corners of the grid are returned with longitudes
  // in the range -180 ... 180. Otherwise the grid would cover the rest of the globe from east to
  // west, or have no width at all.

  if (degrees  &&  (cc[2] < cc[0]  ||  (cc[2] == cc[0]  &&  cc[3] != cc[1])))
    cc[2] += 360;

  double dx = 0;
  double dy = 0;

  countGridSize(attr,cc,degrees,countSize,width,height,dx,dy);

  if (degrees)
  {
    attributeList.setAttribute("grid.cell.width",Fmi::to_string(fabs(dx)));
    attributeList.setAttribute("grid.cell.height",Fmi::to_string(fabs(dy)));
  }
  else
  {
    attributeList.setAttribute("grid.cell.width",Fmi::to_string(fabs(dx/1000)));
    attributeList.setAttribute("grid.cell.height",Fmi::to_string(fabs(dy/1000)));
  }

  if (!latLonCoordinates || latLonCoordinates->empty())
  {
    T::Coordinate_vec *projectedCoordinates = nullptr;
    if (coordinates != nullptr)
    {
      if (!(*coordinates))
        *coordinates = std::make_shared<T::Coordinate_vec>();

      (*coordinates)->reserve(width*height);
      projectedCoordinates = coordinates->get();
    }

    createGridCoordinates(*transformation,cc,width,height,dx,dy,latLonCoordinates,projectedCoordinates);
  }
}
}  // namespace





/*! \brief Resolves grid coordinates in the original projection from the given geometry attributes. */

void GridDef::getGridOriginalCoordinatesByGeometry(T::AttributeList& attributeList,T::Coordinate_svec& latLonCoordinates,T::CoordinateType /*coordinateType*/,T::Coordinate_svec& coordinates,uint& width,uint& height)
{
  FUNCTION_TRACE
  try
  {
    const char *crsStr = attributeList.getAttributeValue("grid.crs");
    const char *proj4Str = attributeList.getAttributeValue("grid.proj4");
    const char *originalCrsStr = attributeList.getAttributeValue("grid.original.crs");
    const char *urnStr = attributeList.getAttributeValue("grid.urn");
    const char *bboxStr = attributeList.getAttributeValue("grid.bbox");
    const char *llboxStr = attributeList.getAttributeValue("grid.llbox");
    const char *geometryIdStr = attributeList.getAttributeValue("grid.geometryId");
    const char *geometryStringStr = attributeList.getAttributeValue("grid.geometryString");
    GridSizeAttributes attr(attributeList);
    const char *flipped = attributeList.getAttributeValue("grid.flipped");

    if (geometryIdStr == nullptr  &&  geometryStringStr == nullptr  &&  urnStr == nullptr  &&  crsStr == nullptr)
      return;


    if (crsStr  &&  strcasecmp(crsStr,"crop") == 0)
    {
      if (originalCrsStr == nullptr)
        return;

      crsStr = originalCrsStr;
    }

    if (!resolveGeometryDefinition(*this,attributeList,geometryIdStr,geometryStringStr,flipped,latLonCoordinates,width,height))
      return;

    bool targetIsLatlon = false;
    bool countSize = isCountSize(attr);

    if ((urnStr  || crsStr )  &&  (bboxStr || llboxStr)  &&  ((attr.gridWidthStr &&  attr.gridHeightStr) ||  (attr.gridCellWidthStr  &&  attr.gridCellHeightStr)))
      createProjectedGrid(attributeList,attr,urnStr,proj4Str,crsStr,true,bboxStr,llboxStr,countSize,targetIsLatlon,width,height,latLonCoordinates,&coordinates);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Resolves grid latlon coordinates from the given geometry attributes. */

void GridDef::getGridLatLonCoordinatesByGeometry(T::AttributeList& attributeList,T::Coordinate_svec& latLonCoordinates,uint& width,uint& height)
{
  FUNCTION_TRACE
  try
  {
    const char *crsStr = attributeList.getAttributeValue("grid.crs");
    const char *proj4Str = attributeList.getAttributeValue("grid.proj4Str");
    const char *originalCrsStr = attributeList.getAttributeValue("grid.original.crs");
    const char *urnStr = attributeList.getAttributeValue("grid.urn");
    const char *bboxStr = attributeList.getAttributeValue("grid.bbox");
    const char *crop_bboxStr = attributeList.getAttributeValue("grid.crop.bbox");
    const char *llboxStr = attributeList.getAttributeValue("grid.llbox");
    const char *crop_llboxStr = attributeList.getAttributeValue("grid.crop.llbox");
    const char *geometryIdStr = attributeList.getAttributeValue("grid.geometryId");
    const char *geometryStringStr = attributeList.getAttributeValue("grid.geometryString");
    GridSizeAttributes attr(attributeList);
    const char *flipped = attributeList.getAttributeValue("grid.flipped");

    if (geometryIdStr == nullptr  &&  geometryStringStr == nullptr  &&  urnStr == nullptr  &&  crsStr == nullptr)
      return;

    if (crsStr  &&  strcasecmp(crsStr,"crop") == 0)
    {
      if (originalCrsStr == nullptr)
        return;

      if (crop_bboxStr)
        bboxStr = crop_bboxStr;

      if (crop_llboxStr)
        llboxStr = crop_llboxStr;


      crsStr = originalCrsStr;
    }

    if (!resolveGeometryDefinition(*this,attributeList,geometryIdStr,geometryStringStr,flipped,latLonCoordinates,width,height))
      return;

    bool targetIsLatlon = false;
    bool countSize = isCountSize(attr);

    if ((urnStr || crsStr || proj4Str)  &&  (bboxStr ||  llboxStr) && ((attr.gridWidthStr  &&  attr.gridHeightStr) ||  (attr.gridCellWidthStr  &&  attr.gridCellHeightStr)))
      createProjectedGrid(attributeList,attr,urnStr,proj4Str,crsStr,false,bboxStr,llboxStr,countSize,targetIsLatlon,width,height,latLonCoordinates,nullptr);

    if (latLonCoordinates && !latLonCoordinates->empty())
      setLatLonBoxAttributes(attributeList,latLonCoordinates,flipped,targetIsLatlon);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the GRIB1 grid definition for the given geometry id. */

GRIB1::GridDef_sptr GridDef::getGrib1DefinitionByGeometryId(int geometryId)
{
  FUNCTION_TRACE
  try
  {
    for (auto& it : mGridDefinitions1)
    {
      if (it.second->getGridGeometryId() == geometryId)
        return it.second;
    }

    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the GRIB1 grid definition matching the given GRIB1 message. */

GRIB1::GridDef_sptr GridDef::getGrib1Definition(const GRIB1::Message& message)
{
  FUNCTION_TRACE
  try
  {
    std::string geometryStr = message.getGridGeometryString();

    auto it = mGridDefinitions1.find(geometryStr);
    if (it != mGridDefinitions1.end())
      return it->second;

    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the GRIB1 grid definition matching the given geometry string (C string). */

GRIB1::GridDef_sptr GridDef::getGrib1DefinitionByGeometryString(const char *geometryStr)
{
  FUNCTION_TRACE
  try
  {
    auto it = mGridDefinitions1.find(geometryStr);
    if (it != mGridDefinitions1.end())
      return it->second;

    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the GRIB1 grid definition matching the given geometry string. */

GRIB1::GridDef_sptr GridDef::getGrib1DefinitionByGeometryString(const std::string& geometryStr)
{
  FUNCTION_TRACE
  try
  {
    auto it = mGridDefinitions1.find(geometryStr);
    if (it != mGridDefinitions1.end())
      return it->second;

    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the GRIB2 grid definition matching the given geometry string (C string). */

GRIB2::GridDef_sptr GridDef::getGrib2DefinitionByGeometryString(const char *geometryStr)
{
  FUNCTION_TRACE
  try
  {
    auto it = mGridDefinitions2.find(geometryStr);
    if (it != mGridDefinitions2.end())
      return it->second;

    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the GRIB2 grid definition matching the given geometry string. */

GRIB2::GridDef_sptr GridDef::getGrib2DefinitionByGeometryString(const std::string& geometryStr)
{
  FUNCTION_TRACE
  try
  {
    auto it = mGridDefinitions2.find(geometryStr);
    if (it != mGridDefinitions2.end())
      return it->second;

    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the GRIB2 grid definition matching the given GRIB2 message. */

GRIB2::GridDef_sptr GridDef::getGrib2Definition(const GRIB2::Message& message)
{
  FUNCTION_TRACE
  try
  {
    std::string geometryStr = message.getGridGeometryString();

    auto it = mGridDefinitions2.find(geometryStr);
    if (it != mGridDefinitions2.end())
      return it->second;

    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the GRIB2 grid definition for the given geometry id. */

GRIB2::GridDef_sptr GridDef::getGrib2DefinitionByGeometryId(int geometryId)
{
  FUNCTION_TRACE
  try
  {
    for (auto& it : mGridDefinitions2)
    {
      if (it.second->getGridGeometryId() == geometryId)
        return it.second;
    }
    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Returns the geometry id for the grid in the given GRIB1 message. */

int GridDef::getGrib1GeometryId(const GRIB1::Message& message)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    auto def = getGrib1Definition(message);
    if (!def)
      return 0;

    return def->getGridGeometryId();
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the geometry id for the grid in the given GRIB2 message. */

int GridDef::getGrib2GeometryId(const GRIB2::Message& message)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    auto def = getGrib2Definition(message);
    if (!def)
      return 0;

    return def->getGridGeometryId();
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the geometry name for the given geometry id. */

bool GridDef::getGeometryNameById(T::GeometryId geometryId,std::string& name)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    auto res = mGeometryNames.find(geometryId);
    if (res == mGeometryNames.end())
      return false;

    name = res->second;
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the X and Y scan direction flags for the given geometry. */

bool GridDef::getGridDirectionsByGeometryId(T::GeometryId  geometryId,bool& reverseXDirection,bool& reverseYDirection)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    auto def2 = getGrib2DefinitionByGeometryId(geometryId);
    if (def2)
    {
      reverseXDirection = def2->reverseXDirection();
      reverseYDirection = def2->reverseYDirection();
      return true;
    }

    auto def1 = getGrib1DefinitionByGeometryId(geometryId);
    if (def1)
    {
      reverseXDirection = def1->reverseXDirection();
      reverseYDirection = def1->reverseYDirection();
      return true;
    }

    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the grid points lying on a sparse latlon line grid for the given geometry. */

T::Coordinate_svec GridDef::getGridLatLonCoordinateLinePointsByGeometryId(T::GeometryId  geometryId)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    T::Coordinate_svec coordinates(new T::Coordinate_vec());
    T::Coordinate_vec latlon;
    for (int lat=-90; lat < 90; lat = lat + 10)
    {
      for (int lon=-1800; lon < 1800; lon++)
      {
        latlon.emplace_back(C_DOUBLE(lon)/10,C_DOUBLE(lat));
      }
    }

    for (int lon=-180; lon < 180; lon=lon+10)
    {
      for (int lat=-900; lat < 900; lat++)
      {
        latlon.emplace_back(C_DOUBLE(lon),C_DOUBLE(lat)/10);
      }
    }

    auto def2 = getGrib2DefinitionByGeometryId(geometryId);
    if (def2)
    {
      def2->getGridPointListByLatLonCoordinates(latlon,*coordinates);
      return coordinates;
    }

    auto def1 = getGrib1DefinitionByGeometryId(geometryId);
    if (def1)
    {
      def1->getGridPointListByLatLonCoordinates(latlon,*coordinates);
      return coordinates;
    }

    return coordinates;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the column and row counts for the given grid geometry. */

bool GridDef::getGridDimensionsByGeometryId(T::GeometryId  geometryId,uint& cols,uint& rows)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    auto def2 = getGrib2DefinitionByGeometryId(geometryId);
    if (def2)
    {
      T::Dimensions d = def2->getGridDimensions();
      if (d.getDimensions() == 2)
      {
        cols = d.nx();
        rows = d.ny();
        return true;
      }
    }

    auto def1 = getGrib1DefinitionByGeometryId(geometryId);
    if (def1)
    {
      T::Dimensions d = def1->getGridDimensions();
      if (d.getDimensions() == 2)
      {
        cols = d.nx();
        rows = d.ny();
        return true;
      }
    }

    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Converts latlon coordinates to grid coordinates for the given geometry. */

bool GridDef::getGridPointByGeometryIdAndLatLonCoordinates(T::GeometryId  geometryId,double lat,double lon,double& grid_i,double& grid_j)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    auto def2 = getGrib2DefinitionByGeometryId(geometryId);
    if (def2)
      return def2->getGridPointByLatLonCoordinates(lat,lon,grid_i,grid_j);

    auto def1 = getGrib1DefinitionByGeometryId(geometryId);
    if (def1)
      return def1->getGridPointByLatLonCoordinates(lat,lon,grid_i,grid_j);

    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the latlon coordinates for the given geometry (output via shared vector). */

bool GridDef::getGridLatLonCoordinatesByGeometryId(T::GeometryId  geometryId,T::Coordinate_svec& coordinates)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    auto def2 = getGrib2DefinitionByGeometryId(geometryId);
    if (def2)
    {
      coordinates = def2->getGridLatLonCoordinates();
      return true;
    }

    auto def1 = getGrib1DefinitionByGeometryId(geometryId);
    if (def1)
    {
      coordinates = def1->getGridLatLonCoordinates();
      return true;
    }

    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the set of all known geometry ids. */

void GridDef::getGeometryIdList(std::set<T::GeometryId>& geometryIdList)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    for (auto& it : mGridDefinitions2)
    {
      T::GeometryId geometryId = it.second->getGridGeometryId();
      geometryIdList.insert(geometryId);
    }

    for (auto& it : mGridDefinitions1)
    {
      T::GeometryId geometryId = it.second->getGridGeometryId();
      geometryIdList.insert(geometryId);
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the geometry ids whose grid covers the given latlon point. */

void GridDef::getGeometryIdListByLatLon(double lat,double lon,std::set<T::GeometryId>& geometryIdList)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    for (auto& it : mGridDefinitions2)
    {
      double grid_i = 0;
      double grid_j = 0;

      if (it.second->getGridPointByLatLonCoordinates(lat,lon,grid_i,grid_j))
      {
        T::GeometryId geometryId = it.second->getGridGeometryId();
        geometryIdList.insert(geometryId);
      }
    }

    for (auto& it : mGridDefinitions1)
    {
      double grid_i = 0;
      double grid_j = 0;

      if (it.second->getGridPointByLatLonCoordinates(lat,lon,grid_i,grid_j))
      {
        T::GeometryId geometryId = it.second->getGridGeometryId();
        geometryIdList.insert(geometryId);
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Loads geometry definitions from the given file. */

void GridDef::loadGeometryDefinitions(const char *filename)
{
  FUNCTION_TRACE
  try
  {
    FILE *file = fopen(filename,"re");
    if (file == nullptr)
    {
      Fmi::Exception exception(BCP,"Cannot open file!");
      exception.addParameter("Filename",std::string(filename));
      throw exception;
    }

    char st[1000];

    uint cnt = 0;
    while (fgets(st,1000,file) != nullptr)
    {
      if (st[0] != '#')
      {
        cnt++;
        GRIB1::GridDefinition *def1 = createGrib1GridDefinition(st);
        if (def1)
        {
          std::string gstr = def1->getGridGeometryString();
          if (mGridDefinitions1.find(gstr) == mGridDefinitions1.end())
            mGridDefinitions1.insert(std::pair<std::string,GRIB1::GridDefinition_sptr>(gstr,GRIB1::GridDefinition_sptr(def1)));
          else
            mGridDefinitions1.insert(std::pair<std::string,GRIB1::GridDefinition_sptr>(gstr+Fmi::to_string(cnt),GRIB1::GridDefinition_sptr(def1)));
        }

        GRIB2::GridDefinition *def2 = createGrib2GridDefinition(st);
        if (def2)
        {
          std::string gstr = def2->getGridGeometryString();
          if (mGridDefinitions2.find(gstr) == mGridDefinitions2.end())
            mGridDefinitions2.insert(std::pair<std::string,GRIB2::GridDefinition_sptr>(gstr,GRIB2::GridDefinition_sptr(def2)));
          else
            mGridDefinitions2.insert(std::pair<std::string,GRIB2::GridDefinition_sptr>(gstr+Fmi::to_string(cnt),GRIB2::GridDefinition_sptr(def2)));
        }
      }
    }
    (void)fclose(file);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





namespace
{
/*! \brief Initializes the spatial reference of a new grid definition. The spatial reference is
    added into the shared cache before it is ready, so when the initialization fails the
    unfinished one is removed from the cache: the next definition of the same grid must not get
    it. The grid definition is deleted, because the caller does not get it.
*/

template <typename GridDefinitionType>
void initSpatialReference(GridDefinitionType *def)
{
  try
  {
    def->initSpatialReference();
  }
  catch (...)
  {
    def->removeSpatialReference();
    delete def;
    throw;
  }
}





/*! \brief Creates the GRIB1 LatLon grid definition from the CSV fields. */

GRIB1::GridDefinition* createGrib1LatLon(char *field[],uint c,GeometryNames& geometryNames)
{
  if (c < 10)
    return nullptr;

  uint geometryId = toInt32(field[1]);
  char *geometryName = field[2];
  int ni = toInt32(field[3]);
  int nj = toInt32(field[4]);
  int longitude = C_INT(round(toDouble(field[5])*1000));
  int latitude = C_INT(round(toDouble(field[6])*1000));
  int lastLongitude = 0;
  int lastLatitude = 0;
  int iInc = C_INT(round(toDouble(field[7]) * 1000));
  int jInc = C_INT(round(toDouble(field[8]) * 1000));
  // The last grid point from the exact increments: GRIB1 increments are whole
  // millidegrees, and n times a rounded increment can overshoot a whole cell
  int iSpan = C_INT(round((ni-1) * toDouble(field[7]) * 1000));
  int jSpan = C_INT(round((nj-1) * toDouble(field[8]) * 1000));
  char *scanningMode = field[9];
  double earthSemiMajor = toDouble(field[10]);
  double earthSemiMinor = toDouble(field[11]);

  auto *def1 = new GRIB1::LatLonImpl();
  GRIB1::GridAreaSettings gridArea;
  GRIB1::ScanningModeSettings scanningMode1;
  if (strcasecmp(scanningMode,"+x+y") == 0)
  {
    lastLongitude = longitude + iSpan;
    lastLatitude = latitude + jSpan;
    scanningMode1.setScanningMode(0x40);
  }
  else if (strcasecmp(scanningMode,"-x+y") == 0)
  {
    lastLongitude = longitude - iSpan;
    lastLatitude = latitude + jSpan;
    scanningMode1.setScanningMode(0x80+0x40);
  }
  else if (strcasecmp(scanningMode,"+x-y") == 0)
  {
    lastLongitude = longitude + iSpan;
    lastLatitude = latitude - jSpan;
    scanningMode1.setScanningMode(0);
  }
  else if (strcasecmp(scanningMode,"-x-y") == 0)
  {
    lastLongitude = longitude - iSpan;
    lastLatitude = latitude - jSpan;
    scanningMode1.setScanningMode(0x80);
  }

  if (lastLongitude > 360000)
    lastLongitude -= 360000;

  if (lastLatitude > 90000)
    lastLatitude = 180000 - lastLatitude;

  def1->setScanningMode(scanningMode1);

  GRIB1::ResolutionFlagsSettings resolutionFlags;
  resolutionFlags.setResolutionAndComponentFlags(128);
  gridArea.setResolutionFlags(resolutionFlags);

  gridArea.setLatitudeOfFirstGridPoint(latitude);
  gridArea.setLongitudeOfFirstGridPoint(longitude);
  gridArea.setLatitudeOfLastGridPoint(lastLatitude);
  gridArea.setLongitudeOfLastGridPoint(lastLongitude);
  def1->setGridArea(gridArea);

  def1->setNi(ni);
  def1->setNj(nj);
  def1->setIDirectionIncrement(iInc);
  def1->setJDirectionIncrement(jInc);

  def1->setGridGeometryId(geometryId);
  geometryNames.insert(std::pair<uint,std::string>(geometryId,geometryName));
  def1->setEarthSemiMajor(earthSemiMajor);
  def1->setEarthSemiMinor(earthSemiMinor);
  initSpatialReference(def1);
  def1->countHash();

  return def1;
}





/*! \brief Creates the GRIB1 RotatedLatLon grid definition from the CSV fields. */

GRIB1::GridDefinition* createGrib1RotatedLatLon(char *field[],uint c,GeometryNames& geometryNames)
{
  if (c < 13)
    return nullptr;

  uint geometryId = toInt32(field[1]);
  char *geometryName = field[2];
  int ni = toInt32(field[3]);
  int nj = toInt32(field[4]);
  int longitude = C_INT(round(toDouble(field[5])*1000));
  int latitude = C_INT(round(toDouble(field[6])*1000));
  int lastLongitude = 0;
  int lastLatitude = 0;
  int iInc = C_INT(round(toDouble(field[7]) * 1000));
  int jInc = C_INT(round(toDouble(field[8]) * 1000));
  // The last grid point from the exact increments: GRIB1 increments are whole
  // millidegrees, and n times a rounded increment can overshoot a whole cell
  int iSpan = C_INT(round((ni-1) * toDouble(field[7]) * 1000));
  int jSpan = C_INT(round((nj-1) * toDouble(field[8]) * 1000));
  char *scanningMode = field[9];
  int longitudeOfSouthernPole = C_INT(round(toDouble(field[10])*1000));
  int latitudeOfSouthernPole = C_INT(round(toDouble(field[11])*1000));
  int angle = round(toDouble(field[12]));
  double earthSemiMajor = toDouble(field[13]);
  double earthSemiMinor = toDouble(field[14]);
  //std::uint8_t resolutionAndComponentFlags = 48;

  auto *def1 = new GRIB1::RotatedLatLonImpl();
  GRIB1::GridAreaSettings gridArea;
  GRIB1::RotationSettings rotation1;
  GRIB1::ScanningModeSettings scanningMode1;

  if (strcasecmp(scanningMode,"+x+y") == 0)
  {
    lastLongitude = longitude + iSpan;
    lastLatitude = latitude + jSpan;
    scanningMode1.setScanningMode(0x40);
  }
  else if (strcasecmp(scanningMode,"-x+y") == 0)
  {
    lastLongitude = longitude - iSpan;
    lastLatitude = latitude + jSpan;
    scanningMode1.setScanningMode(0x80+0x40);
  }
  else if (strcasecmp(scanningMode,"+x-y") == 0)
  {
    lastLongitude = longitude + iSpan;
    lastLatitude = latitude - jSpan;
    scanningMode1.setScanningMode(0);
  }
  else if (strcasecmp(scanningMode,"-x-y") == 0)
  {
    lastLongitude = longitude - iSpan;
    lastLatitude = latitude - jSpan;
    scanningMode1.setScanningMode(0x80);
  }

  if (lastLongitude > 360000)
    lastLongitude -= 360000;

  if (lastLatitude > 90000)
    lastLatitude = 180000 - lastLatitude;

  def1->setScanningMode(scanningMode1);

  gridArea.setLatitudeOfFirstGridPoint(latitude);
  gridArea.setLongitudeOfFirstGridPoint(longitude);
  gridArea.setLatitudeOfLastGridPoint(lastLatitude);
  gridArea.setLongitudeOfLastGridPoint(lastLongitude);

  rotation1.setLatitudeOfSouthernPole(latitudeOfSouthernPole);
  rotation1.setLongitudeOfSouthernPole(longitudeOfSouthernPole);
  rotation1.setGeography_angleOfRotationInDegrees(angle);
  def1->setRotation(rotation1);

  def1->setNi(ni);
  def1->setNj(nj);
  def1->setGridArea(gridArea);
  def1->setIDirectionIncrement(iInc);
  def1->setJDirectionIncrement(jInc);

  def1->setGridGeometryId(geometryId);
  geometryNames.insert(std::pair<uint,std::string>(geometryId,geometryName));
  def1->setEarthSemiMajor(earthSemiMajor);
  def1->setEarthSemiMinor(earthSemiMinor);
  initSpatialReference(def1);
  def1->countHash();

  return def1;
}





/*! \brief Creates the GRIB1 Mercator grid definition from the CSV fields. */

[[maybe_unused]] GRIB1::GridDefinition* createGrib1Mercator(char *field[],uint c,GeometryNames& geometryNames)
{
  if (c < 12)
    return nullptr;

  uint geometryId = toInt32(field[1]);
  char *geometryName = field[2];
  int ni = toInt32(field[3]);
  int nj = toInt32(field[4]);
  int longitude = C_INT(round(toDouble(field[5])*1000));
  int latitude = C_INT(round(toDouble(field[6])*1000));
  int lastLongitude = 0;
  int lastLatitude = 0;
  int iInc = C_INT(round(toDouble(field[7])));
  int jInc = C_INT(round(toDouble(field[8])));
  char *scanningMode = field[9];
  int latin = C_INT(round(toDouble(field[10])*1000));

  auto *def1 = new GRIB1::MercatorImpl();
  GRIB1::ScanningModeSettings scanningMode1;

  if (strcasecmp(scanningMode,"+x+y") == 0)
  {
    lastLongitude = longitude + ni*iInc - iInc;
    lastLatitude = latitude + nj*jInc - jInc;
    scanningMode1.setScanningMode(0x40);
  }
  else if (strcasecmp(scanningMode,"-x+y") == 0)
  {
    lastLongitude = longitude - ni*iInc + iInc;
    lastLatitude = latitude + nj*jInc - jInc;
    scanningMode1.setScanningMode(0x80+0x40);
  }
  else if (strcasecmp(scanningMode,"+x-y") == 0)
  {
    lastLongitude = longitude + ni*iInc - iInc;
    lastLatitude = latitude - nj*jInc + jInc;
    scanningMode1.setScanningMode(0);
  }
  else if (strcasecmp(scanningMode,"-x-y") == 0)
  {
    lastLongitude = longitude - ni*iInc + iInc;
    lastLatitude = latitude - nj*jInc + jInc;
    scanningMode1.setScanningMode(0x80);
  }

  if (lastLongitude > 360000)
    lastLongitude -= 360000;

  if (lastLatitude > 90000)
    lastLatitude = 180000 - lastLatitude;

  def1->setScanningMode(scanningMode1);

  def1->setNi(std::uint16_t(ni));
  def1->setNj(std::uint16_t(nj));

  GRIB1::GridAreaSettings gridArea;
  gridArea.setLatitudeOfFirstGridPoint(latitude);
  gridArea.setLongitudeOfFirstGridPoint(longitude);
  gridArea.setLatitudeOfLastGridPoint(lastLatitude);
  gridArea.setLongitudeOfLastGridPoint(lastLongitude);
  def1->setGridArea(gridArea);
  def1->setDiInMetres(iInc);
  def1->setDjInMetres(jInc);
  def1->setLatin((SmartMet::int24_t)latin);

  def1->setGridGeometryId(geometryId);
  geometryNames.insert(std::pair<uint,std::string>(geometryId,geometryName));
  //def1->setEarthSemiMajor(earthSemiMajor);
  //def1->setEarthSemiMinor(earthSemiMinor);
  initSpatialReference(def1);
  def1->countHash();

  return def1;
}





/*! \brief Creates the GRIB1 PolarStereographic grid definition from the CSV fields. */

GRIB1::GridDefinition* createGrib1PolarStereographic(char *field[],uint c,GeometryNames& geometryNames)
{
  if (c < 12)
    return nullptr;

  uint geometryId = toInt32(field[1]);
  char *geometryName = field[2];
  int ni = toInt32(field[3]);
  int nj = toInt32(field[4]);
  int longitude = C_INT(round(toDouble(field[5])*1000));
  int latitude = C_INT(round(toDouble(field[6])*1000));
  int iInc = C_INT(round(toDouble(field[7])));
  int jInc = C_INT(round(toDouble(field[8])));
  char *scanningMode = field[9];
  int orientation = C_INT(round(toDouble(field[10])*1000));
  //int laD = C_INT(round(toDouble(field[11]) * 1000000));
  double earthSemiMajor = toDouble(field[12]);
  double earthSemiMinor = toDouble(field[13]);

  auto *def1 = new GRIB1::PolarStereographicImpl();
  GRIB1::ScanningModeSettings scanningMode1;

  if (strcasecmp(scanningMode,"+x+y") == 0)
    scanningMode1.setScanningMode(0x40);
  else if (strcasecmp(scanningMode,"-x+y") == 0)
    scanningMode1.setScanningMode(0x80+0x40);
  else if (strcasecmp(scanningMode,"+x-y") == 0)
    scanningMode1.setScanningMode(0);
  else if (strcasecmp(scanningMode,"-x-y") == 0)
    scanningMode1.setScanningMode(0x80);

  def1->setScanningMode(scanningMode1);

  def1->setNx(std::uint16_t(ni));
  def1->setNy(std::uint16_t(nj));
  def1->setLatitudeOfFirstGridPoint(latitude);
  def1->setLongitudeOfFirstGridPoint(longitude);
  //def1->setResolutionFlags(ResolutionFlagsSettings resolutionFlags);
  //def1->setLoV(orientation/1000);
  def1->setOrientationOfTheGrid(orientation);
  def1->setDxInMetres(iInc);
  def1->setDyInMetres(jInc);
  //def1->setProjectionCentreFlag(std::uint8_t projectionCentreFlag);
  //def1->setLatin1((SmartMet::int24_t)latin1/1000);
  //def1->setLatin2((SmartMet::int24_t)latin2/1000);
  //def1->setLatitudeOfSouthernPole((SmartMet::int24_t)latitudeOfSouthernPole/1000);
  //def1->setLongitudeOfSouthernPole((SmartMet::int24_t)longitudeOfSouthernPole/1000);

  def1->setGridGeometryId(geometryId);
  geometryNames.insert(std::pair<uint,std::string>(geometryId,geometryName));
  def1->setEarthSemiMajor(earthSemiMajor);
  def1->setEarthSemiMinor(earthSemiMinor);
  initSpatialReference(def1);
  def1->countHash();

  return def1;
}





/*! \brief Creates the GRIB1 LambertConformal grid definition from the CSV fields. */

GRIB1::GridDefinition* createGrib1LambertConformal(char *field[],uint c,GeometryNames& geometryNames)
{
  if (c < 15)
    return nullptr;

  uint geometryId = toInt32(field[1]);
  char *geometryName = field[2];
  int ni = toInt32(field[3]);
  int nj = toInt32(field[4]);
  int longitude = C_INT(round(toDouble(field[5])*1000));
  int latitude = C_INT(round(toDouble(field[6])*1000));
  int iInc = toInt32(field[7]);
  int jInc = toInt32(field[8]);
  char *scanningMode = field[9];
  int orientation = C_INT(round(toDouble(field[10])*1000));
  int latin1 = C_INT(round(toDouble(field[11])*1000));
  int latin2 = C_INT(round(toDouble(field[12])*1000));
  int longitudeOfSouthernPole = C_INT(round(toDouble(field[13])*1000));
  int latitudeOfSouthernPole = C_INT(round(toDouble(field[14])*1000));
  //double laD = toDouble(field[15]);
  double earthSemiMajor = toDouble(field[16]);
  double earthSemiMinor = toDouble(field[17]);

  auto *def1 = new GRIB1::LambertConformalImpl();
  GRIB1::ScanningModeSettings scanningMode1;

  if (strcasecmp(scanningMode,"+x+y") == 0)
     scanningMode1.setScanningMode(0x40);
  else if (strcasecmp(scanningMode,"-x+y") == 0)
    scanningMode1.setScanningMode(0x80+0x40);
  else if (strcasecmp(scanningMode,"+x-y") == 0)
    scanningMode1.setScanningMode(0);
  else if (strcasecmp(scanningMode,"-x-y") == 0)
    scanningMode1.setScanningMode(0x80);

  def1->setScanningMode(scanningMode1);

  def1->setNx(std::uint16_t(ni));
  def1->setNy(std::uint16_t(nj));
  def1->setLatitudeOfFirstGridPoint(latitude);
  def1->setLongitudeOfFirstGridPoint(longitude);
  //def1->setResolutionFlags(ResolutionFlagsSettings resolutionFlags);
  def1->setLoV(orientation);
  def1->setDxInMetres(iInc);
  def1->setDyInMetres(jInc);
  //def1->setProjectionCentreFlag(std::uint8_t projectionCentreFlag);
  def1->setLatin1(latin1);
  def1->setLatin2(latin2);
  def1->setLatitudeOfSouthernPole(latitudeOfSouthernPole);
  def1->setLongitudeOfSouthernPole(longitudeOfSouthernPole);

  def1->setGridGeometryId(geometryId);
  geometryNames.insert(std::pair<uint,std::string>(geometryId,geometryName));
  def1->setEarthSemiMajor(earthSemiMajor);
  def1->setEarthSemiMinor(earthSemiMinor);
  initSpatialReference(def1);
  def1->countHash();

  return def1;
}





}  // namespace





/*! \brief Parses a GRIB1 grid definition from the given configuration line. */

GRIB1::GridDefinition* GridDef::createGrib1GridDefinition(const char *str)
{
  FUNCTION_TRACE
  try
  {
    if (str[0] == '#')
      return nullptr;

    // The string may be of any length (it can come from a request attribute)
    std::vector<char> buffer(str,str + strlen(str) + 1);
    char *st = buffer.data();

    const char *empty = "";
    char *field[100] = {(char*)empty};
    uint c = splitCsvFields(st,field);

    if (c > 1)
    {
      ushort gridProjection = toUInt16(field[0]);
      switch (gridProjection)
      {
        case T::GridProjectionValue::Unknown:
          break;

        case T::GridProjectionValue::LatLon:
          return createGrib1LatLon(field,c,mGeometryNames);

        case T::GridProjectionValue::RotatedLatLon:
          return createGrib1RotatedLatLon(field,c,mGeometryNames);

        case T::GridProjectionValue::StretchedLatLon:
          break;

        case T::GridProjectionValue::StretchedRotatedLatLon:
          break;

        case T::GridProjectionValue::VariableResolutionLatLon:
          break;

        case T::GridProjectionValue::VariableResolutionRotatedLatLon:
          break;

        case T::GridProjectionValue::Mercator:
          return nullptr;
          // ************* IMPLEMENTATION NOT TESTED *************
          // return createGrib1Mercator(field,c,mGeometryNames);

        case T::GridProjectionValue::TransverseMercator:
          break;

        case T::GridProjectionValue::PolarStereographic:
          return createGrib1PolarStereographic(field,c,mGeometryNames);

        case T::GridProjectionValue::LambertConformal:
          return createGrib1LambertConformal(field,c,mGeometryNames);

        case T::GridProjectionValue::ObliqueLambertConformal:
          break;

        case T::GridProjectionValue::Albers:
          break;

        case T::GridProjectionValue::Gaussian:
          break;

        case T::GridProjectionValue::RotatedGaussian:
          break;

        case T::GridProjectionValue::StretchedGaussian:
          break;

        case T::GridProjectionValue::StretchedRotatedGaussian:
          break;

        case T::GridProjectionValue::SphericalHarmonic:
          break;

        case T::GridProjectionValue::RotatedSphericalHarmonic:
          break;

        case T::GridProjectionValue::StretchedSphericalHarmonic:
          break;

        case T::GridProjectionValue::StretchedRotatedSphericalHarmonic:
          break;

        case T::GridProjectionValue::SpaceView:
          break;

        case T::GridProjectionValue::Triangular:
          break;

        case T::GridProjectionValue::Unstructured:
          break;

        case T::GridProjectionValue::EquatorialAzimuthalEquidistant:
          break;

        case T::GridProjectionValue::AzimuthRange:
          break;

        case T::GridProjectionValue::IrregularLatLon:
          break;

        case T::GridProjectionValue::LambertAzimuthalEqualArea:
          break;

        case T::GridProjectionValue::CrossSection:
          break;

        case T::GridProjectionValue::Hovmoller:
          break;

        case T::GridProjectionValue::TimeSection:
          break;

        case T::GridProjectionValue::GnomonicProjection:
          break;

        case T::GridProjectionValue::SimplePolyconicProjection:
          break;

        case T::GridProjectionValue::MillersCylindricalProjection:
          break;
        default:
          break;
      }
    }
    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





namespace
{
/*! \brief Creates the GRIB2 LatLon grid definition from the CSV fields. */

GRIB2::GridDefinition* createGrib2LatLon(char *field[],uint c,GeometryNames& geometryNames)
{
  if (c < 10)
    return nullptr;

  uint geometryId = toInt32(field[1]);
  char *geometryName = field[2];
  int ni = toInt32(field[3]);
  int nj = toInt32(field[4]);
  int longitude = C_INT(round(toDouble(field[5])*1000000));
  int latitude = C_INT(round(toDouble(field[6])*1000000));
  int iInc = C_INT(round(toDouble(field[7]) * 1000000));
  int jInc = C_INT(round(toDouble(field[8]) * 1000000));
  char *scanningMode = field[9];
  double earthSemiMajor = toDouble(field[10]);
  double earthSemiMinor = toDouble(field[11]);
  int lastLongitude = 0;
  int lastLatitude = 0;

  auto *def2 = new GRIB2::LatLonImpl();
  GRIB2::LatLonSettings latLon;
  GRIB2::ScanningModeSettings scanningMode2;
  GRIB2::GridSettings grid;

  GRIB2::ResolutionSettings resolution;
  resolution.setResolutionAndComponentFlags(48);
  grid.setResolution(resolution);

  if (strcasecmp(scanningMode,"+x+y") == 0)
  {
    lastLongitude = longitude + ni*iInc - iInc;
    lastLatitude = latitude + nj*jInc - jInc;
    scanningMode2.setScanningMode(0x40);
  }
  else if (strcasecmp(scanningMode,"-x+y") == 0)
  {
    lastLongitude = longitude - (ni*iInc - iInc);
    lastLatitude = latitude + nj*jInc - jInc;
    scanningMode2.setScanningMode(0x80+0x40);
  }
  else if (strcasecmp(scanningMode,"+x-y") == 0)
  {
    lastLongitude = longitude + ni*iInc - iInc;
    lastLatitude = latitude - (nj*jInc - jInc);
    scanningMode2.setScanningMode(0);
  }
  else if (strcasecmp(scanningMode,"-x-y") == 0)
  {
    lastLongitude = longitude - (ni*iInc - iInc);
    lastLatitude = latitude - (nj*jInc - jInc);
    scanningMode2.setScanningMode(0x80);
  }

  if (lastLongitude > 360000000)
    lastLongitude -= 360000000;

  if (lastLatitude > 90000000)
    lastLatitude = 180000000 - lastLatitude;

  latLon.setScanningMode(scanningMode2);

  grid.setNi(T::UInt32_opt(ni));
  grid.setNj(T::UInt32_opt(nj));
  grid.setLongitudeOfFirstGridPoint(T::Int32_opt(longitude));
  grid.setLatitudeOfFirstGridPoint(T::Int32_opt(latitude));
  grid.setLongitudeOfLastGridPoint(T::Int32_opt(lastLongitude));
  grid.setLatitudeOfLastGridPoint(T::Int32_opt(lastLatitude));
  latLon.setGrid(grid);

  latLon.setIDirectionIncrement(T::UInt32_opt(iInc));
  latLon.setJDirectionIncrement(T::UInt32_opt(jInc));

  def2->setLatLon(latLon);

  def2->setGridGeometryId(geometryId);
  geometryNames.insert(std::pair<uint,std::string>(geometryId,geometryName));
  def2->setEarthSemiMajor(earthSemiMajor);
  def2->setEarthSemiMinor(earthSemiMinor);
  initSpatialReference(def2);
  def2->countHash();

  return def2;
}





/*! \brief Creates the GRIB2 RotatedLatLon grid definition from the CSV fields. */

GRIB2::GridDefinition* createGrib2RotatedLatLon(char *field[],uint c,GeometryNames& geometryNames)
{
  if (c < 13)
    return nullptr;

  uint geometryId = toInt32(field[1]);
  char *geometryName = field[2];
  int ni = toInt32(field[3]);
  int nj = toInt32(field[4]);
  int longitude = C_INT(round(toDouble(field[5])*1000000));
  int latitude = C_INT(round(toDouble(field[6])*1000000));
  int iInc = C_INT(round(toDouble(field[7]) * 1000000));
  int jInc = C_INT(round(toDouble(field[8]) * 1000000));
  char *scanningMode = field[9];
  int longitudeOfSouthernPole = C_INT(round(toDouble(field[10])*1000000));
  int latitudeOfSouthernPole = C_INT(round(toDouble(field[11])*1000000));
  int lastLongitude = longitude + ni*iInc - iInc;
  int lastLatitude = latitude + nj*jInc - jInc;
  //int lastLongitude = 0;
  //int lastLatitude = 0;
  int angle = round(toDouble(field[12]));
  double earthSemiMajor = toDouble(field[13]);
  double earthSemiMinor = toDouble(field[14]);
  //std::uint8_t resolutionAndComponentFlags = 48;

  auto *def2 = new GRIB2::RotatedLatLonImpl();
  GRIB2::LatLonSettings latLon;
  GRIB2::ScanningModeSettings scanningMode2;
  GRIB2::GridSettings grid;
  GRIB2::RotationSettings rotation2;

  if (strcasecmp(scanningMode,"+x+y") == 0)
  {
    scanningMode2.setScanningMode(0x40);
  }
  else if (strcasecmp(scanningMode,"-x+y") == 0)
  {
    scanningMode2.setScanningMode(0x80+0x40);
  }
  else if (strcasecmp(scanningMode,"+x-y") == 0)
  {
    scanningMode2.setScanningMode(0);
  }
  else if (strcasecmp(scanningMode,"-x-y") == 0)
  {
    scanningMode2.setScanningMode(0x80);
  }

  if (lastLongitude > 360000000)
    lastLongitude -= 360000000;

  if (lastLatitude > 90000000)
    lastLatitude = 180000000 - lastLatitude;

  latLon.setScanningMode(scanningMode2);

  grid.setNi(T::UInt32_opt(ni));
  grid.setNj(T::UInt32_opt(nj));
  grid.setLongitudeOfFirstGridPoint(T::Int32_opt(longitude));
  grid.setLatitudeOfFirstGridPoint(T::Int32_opt(latitude));
  grid.setLongitudeOfLastGridPoint(T::Int32_opt(lastLongitude));
  grid.setLatitudeOfLastGridPoint(T::Int32_opt(lastLatitude));
  latLon.setGrid(grid);

  latLon.setIDirectionIncrement(T::UInt32_opt(iInc));
  latLon.setJDirectionIncrement(T::UInt32_opt(jInc));

  def2->setLatLon(latLon);

  if (longitudeOfSouthernPole < 0)
    longitudeOfSouthernPole = longitudeOfSouthernPole + 360000000;

  rotation2.setLongitudeOfSouthernPole(T::UInt32_opt(longitudeOfSouthernPole));

  rotation2.setLatitudeOfSouthernPole(T::Int32_opt(latitudeOfSouthernPole));
  rotation2.setAngleOfRotation(angle);
  def2->setRotation(rotation2);

  def2->setGridGeometryId(geometryId);
  geometryNames.insert(std::pair<uint,std::string>(geometryId,geometryName));
  def2->setEarthSemiMajor(earthSemiMajor);
  def2->setEarthSemiMinor(earthSemiMinor);
  initSpatialReference(def2);
  def2->countHash();
  //printf("%s\n",str);
  //std::string s = def2->getGridGeometryString();
  //printf("GEOM [%s]\n",s.c_str());

  return def2;
}





/*! \brief Creates the GRIB2 TransverseMercator grid definition from the CSV fields. */

GRIB2::GridDefinition* createGrib2TransverseMercator(char *field[],uint c,GeometryNames& geometryNames)
{
  if (c < 16)
    return nullptr;

  uint geometryId = toInt32(field[1]);
  char *geometryName = field[2];
  int ni = toInt32(field[3]);
  int nj = toInt32(field[4]);
  double longitude = toDouble(field[5]);
  double latitude = toDouble(field[6]);
  int iInc = C_INT(round(toDouble(field[7]) * 100));
  int jInc = C_INT(round(toDouble(field[8]) * 100));

  char *scanningMode = field[9];
  int rx = C_INT(round(toDouble(field[10])*1000000));
  int ry = C_INT(round(toDouble(field[11])*1000000));
  int false_eastening = C_INT(round(toDouble(field[12]) * 100));
  int false_northing = C_INT(round(toDouble(field[13]) * 100));
  double earthSemiMajor = toDouble(field[14]);
  double earthSemiMinor = toDouble(field[15]);


  auto *def2 = new GRIB2::TransverseMercatorImpl();
  GRIB2::ScanningModeSettings scanningMode2;

  if (strcasecmp(scanningMode,"+x+y") == 0)
    scanningMode2.setScanningMode(0x40);
  else if (strcasecmp(scanningMode,"-x+y") == 0)
    scanningMode2.setScanningMode(0x80+0x40);
  else if (strcasecmp(scanningMode,"+x-y") == 0)
    scanningMode2.setScanningMode(0);
  else if (strcasecmp(scanningMode,"-x-y") == 0)
    scanningMode2.setScanningMode(0x80);

  def2->setScanningMode(scanningMode2);
  // The line format has no scale factor: KKJ zone 3 (false easting 3500000 m) has k = 1,
  // other transverse Mercator geometries are UTM grids with k = 0.9996

  if (false_eastening == 350000000)
    def2->setScaleFactorAtReferencePoint(1.0);
  else
    def2->setScaleFactorAtReferencePoint(0.9996);

  def2->setNi(T::UInt32_opt(ni));
  def2->setNj(T::UInt32_opt(nj));

  def2->setLatitudeOfReferencePoint(T::Int32_opt(ry));

  if (rx < 0)
    rx = rx + 360000000;

  def2->setLongitudeOfReferencePoint(T::UInt32_opt(rx));

  def2->setDi(T::UInt32_opt(iInc));
  def2->setDj(T::UInt32_opt(jInc));
  def2->setYR(T::Int32_opt(false_northing));
  //def2->setXR(T::Int32_opt(50000000));
  def2->setXR(T::Int32_opt(false_eastening));

  def2->setGridGeometryId(geometryId);
  geometryNames.insert(std::pair<uint,std::string>(geometryId,geometryName));
  def2->setEarthSemiMajor(earthSemiMajor);
  def2->setEarthSemiMinor(earthSemiMinor);
  initSpatialReference(def2);
  def2->countHash();

  double xx = 0;
  double yy = 0;
  def2->getGridOriginalCoordinatesByLatLonCoordinates(latitude,longitude,xx,yy);

  int x1 = C_INT(round(xx))*100;
  int y1 = C_INT(round(yy))*100;

  def2->setX1(T::Int32_opt(x1));
  def2->setY1(T::Int32_opt(y1));
  def2->setX2(T::Int32_opt(x1 + (ni-1)*iInc));
  def2->setY2(T::Int32_opt(y1 + (nj-1)*jInc));

  def2->mLongitude = longitude;
  def2->mLatitude = latitude;

  // def2->print(std::cout,0,0);
  // std::string gs = def2->getGridGeometryString();
  // printf("GS [%s]\n",gs.c_str());

  return def2;
}





/*! \brief Creates the GRIB2 PolarStereographic grid definition from the CSV fields. */

GRIB2::GridDefinition* createGrib2PolarStereographic(char *field[],uint c,GeometryNames& geometryNames)
{
  if (c < 12)
    return nullptr;

  uint geometryId = toInt32(field[1]);
  char *geometryName = field[2];
  int ni = toInt32(field[3]);
  int nj = toInt32(field[4]);
  int longitude = C_INT(round(toDouble(field[5])*1000000));
  int latitude = C_INT(round(toDouble(field[6])*1000000));
  int iInc = C_INT(round(toDouble(field[7]) * 1000));
  int jInc = C_INT(round(toDouble(field[8]) * 1000));
  char *scanningMode = field[9];
  int orientation = C_INT(round(toDouble(field[10])*1000000));
  int laD = C_INT(round(toDouble(field[11]) * 1000000));
  double earthSemiMajor = toDouble(field[12]);
  double earthSemiMinor = toDouble(field[13]);

  auto *def2 = new GRIB2::PolarStereographicImpl();
  GRIB2::ScanningModeSettings scanningMode2;

  if (strcasecmp(scanningMode,"+x+y") == 0)
    scanningMode2.setScanningMode(0x40);
  else if (strcasecmp(scanningMode,"-x+y") == 0)
    scanningMode2.setScanningMode(0x80+0x40);
  else if (strcasecmp(scanningMode,"+x-y") == 0)
    scanningMode2.setScanningMode(0);
  else if (strcasecmp(scanningMode,"-x-y") == 0)
    scanningMode2.setScanningMode(0x80);

  def2->setScanningMode(scanningMode2);

  def2->setNx(T::UInt32_opt(ni));
  def2->setNy(T::UInt32_opt(nj));
  def2->setLatitudeOfFirstGridPoint(T::Int32_opt(latitude));

  if (longitude < 0)
    longitude = longitude + 360000000;

  def2->setLongitudeOfFirstGridPoint(T::UInt32_opt(longitude));

  def2->setLaD(laD);
  def2->setOrientationOfTheGrid(orientation);
  def2->setDx(T::UInt32_opt(iInc));
  def2->setDy(T::UInt32_opt(jInc));
  //def2->setProjectionCentreFlag(std::uint8_t projectionCentreFlag);
  //def2->setLatin1(T::Int32_opt(latin1));
  //def2->setLatin2(T::Int32_opt(latin2));
  ////def2->setLatitudeOfSouthernPole(T::Int32_opt(latitudeOfSouthernPole));
  //def2->setLongitudeOfSouthernPole(T::UInt32_opt(longitudeOfSouthernPole));

  def2->setResolutionAndComponentFlags(0x30);

  def2->setGridGeometryId(geometryId);
  geometryNames.insert(std::pair<uint,std::string>(geometryId,geometryName));
  def2->setEarthSemiMajor(earthSemiMajor);
  def2->setEarthSemiMinor(earthSemiMinor);
  initSpatialReference(def2);
  def2->countHash();
  return def2;
}





/*! \brief Creates the GRIB2 LambertConformal grid definition from the CSV fields. */

GRIB2::GridDefinition* createGrib2LambertConformal(char *field[],uint c,GeometryNames& geometryNames)
{
  if (c < 15)
    return nullptr;

  uint geometryId = toInt32(field[1]);
  char *geometryName = field[2];
  int ni = toInt32(field[3]);
  int nj = toInt32(field[4]);
  int longitude = C_INT(round(toDouble(field[5])*1000000));
  int latitude = C_INT(round(toDouble(field[6])*1000000));
  int iInc = toInt32(field[7]);
  int jInc = toInt32(field[8]);
  char *scanningMode = field[9];
  int orientation = C_INT(round(toDouble(field[10])*1000000));
  int latin1 = C_INT(round(toDouble(field[11])*1000000));
  int latin2 = C_INT(round(toDouble(field[12])*1000000));
  int longitudeOfSouthernPole = C_INT(round(toDouble(field[13])*1000000));
  int latitudeOfSouthernPole = C_INT(round(toDouble(field[14])*1000000));
  int laD = 60000000;
  if (c >= 15)
    laD = C_INT(round(toDouble(field[15])*1000000));

  double earthSemiMajor = toDouble(field[16]);
  double earthSemiMinor = toDouble(field[17]);

  auto *def2 = new GRIB2::LambertConformalImpl();
  GRIB2::ScanningModeSettings scanningMode2;

  if (strcasecmp(scanningMode,"+x+y") == 0)
    scanningMode2.setScanningMode(0x40);
  else if (strcasecmp(scanningMode,"-x+y") == 0)
    scanningMode2.setScanningMode(0x80+0x40);
  else if (strcasecmp(scanningMode,"+x-y") == 0)
    scanningMode2.setScanningMode(0);
  else if (strcasecmp(scanningMode,"-x-y") == 0)
    scanningMode2.setScanningMode(0x80);

  def2->setScanningMode(scanningMode2);

  def2->setNx(T::UInt32_opt(ni));
  def2->setNy(T::UInt32_opt(nj));
  def2->setLatitudeOfFirstGridPoint(T::Int32_opt(latitude));

  if (longitude < 0)
    longitude = longitude + 360000000;

  def2->setLongitudeOfFirstGridPoint(T::UInt32_opt(longitude));

  def2->setLaD(laD);
  def2->setLoV(orientation);
  def2->setDx(T::UInt32_opt(iInc*1000));
  def2->setDy(T::UInt32_opt(jInc*1000));
  //def2->setProjectionCentreFlag(std::uint8_t projectionCentreFlag);
  def2->setLatin1(T::Int32_opt(latin1));
  def2->setLatin2(T::Int32_opt(latin2));
  def2->setLatitudeOfSouthernPole(T::Int32_opt(latitudeOfSouthernPole));

  if (longitudeOfSouthernPole < 0)
    longitudeOfSouthernPole = longitudeOfSouthernPole + 360000000;

  def2->setLongitudeOfSouthernPole(T::UInt32_opt(longitudeOfSouthernPole));

  GRIB2::ResolutionSettings resolution;
  resolution.setResolutionAndComponentFlags(0x30);
  def2->setResolution(resolution);

  def2->setGridGeometryId(geometryId);
  geometryNames.insert(std::pair<uint,std::string>(geometryId,geometryName));
  def2->setEarthSemiMajor(earthSemiMajor);
  def2->setEarthSemiMinor(earthSemiMinor);
  initSpatialReference(def2);
  def2->countHash();

  return def2;
}





/*! \brief Creates the GRIB2 LambertAzimuthalEqualArea grid definition from the CSV fields. */

GRIB2::GridDefinition* createGrib2LambertAzimuthalEqualArea(char *field[],uint c,GeometryNames& geometryNames)
{
  if (c < 12)
    return nullptr;

  uint geometryId = toInt32(field[1]);
  char *geometryName = field[2];
  int ni = toInt32(field[3]);
  int nj = toInt32(field[4]);
  int longitude = C_INT(round(toDouble(field[5])*1000000));
  int latitude = C_INT(round(toDouble(field[6])*1000000));
  int iInc = toInt32(field[7]);
  int jInc = toInt32(field[8]);
  char *scanningMode = field[9];
  int standardParallel = C_INT(round(toDouble(field[10])*1000000));
  int centralLongitude = C_INT(round(toDouble(field[11])*1000000));
  double earthSemiMajor = toDouble(field[12]);
  double earthSemiMinor = toDouble(field[13]);

  auto *def2 = new GRIB2::LambertAzimuthalEqualAreaImpl();
  GRIB2::ScanningModeSettings scanningMode2;

  if (strcasecmp(scanningMode,"+x+y") == 0)
    scanningMode2.setScanningMode(0x40);
  else if (strcasecmp(scanningMode,"-x+y") == 0)
    scanningMode2.setScanningMode(0x80+0x40);
  else if (strcasecmp(scanningMode,"+x-y") == 0)
    scanningMode2.setScanningMode(0);
  else if (strcasecmp(scanningMode,"-x-y") == 0)
    scanningMode2.setScanningMode(0x80);

  def2->setScanningMode(scanningMode2);

  def2->setNumberOfPointsAlongXAxis(T::UInt32_opt(ni));
  def2->setNumberOfPointsAlongYAxis(T::UInt32_opt(nj));
  def2->setLatitudeOfFirstGridPoint(T::Int32_opt(latitude));
  def2->setLongitudeOfFirstGridPoint(T::Int32_opt(longitude));

  def2->setStandardParallelInMicrodegrees(T::Int32_opt(standardParallel));
  def2->setCentralLongitudeInMicrodegrees(T::Int32_opt(centralLongitude));
  def2->setXDirectionGridLengthInMillimetres(T::UInt32_opt(iInc*1000));
  def2->setYDirectionGridLengthInMillimetres(T::UInt32_opt(jInc*1000));

  def2->setResolutionAndComponentFlags(0x30);
  def2->setGridGeometryId(geometryId);
  geometryNames.insert(std::pair<uint,std::string>(geometryId,geometryName));
  def2->setEarthSemiMajor(earthSemiMajor);
  def2->setEarthSemiMinor(earthSemiMinor);
  initSpatialReference(def2);
  def2->countHash();

  //std::string s = def2->getGridGeometryString();
  //printf("GEOM [%s]\n",s.c_str());

  return def2;
}





}  // namespace





/*! \brief Parses a GRIB2 grid definition from the given configuration line. */

GRIB2::GridDefinition* GridDef::createGrib2GridDefinition(const char *str)
{
  FUNCTION_TRACE
  try
  {
    if (str[0] == '#')
      return nullptr;

    // The string may be of any length (it can come from a request attribute)
    std::vector<char> buffer(str,str + strlen(str) + 1);
    char *st = buffer.data();

    const char *empty = "";
    char *field[100] = {(char*)empty};
    uint c = splitCsvFields(st,field);

    if (c > 1)
    {
      ushort gridProjection = toUInt16(field[0]);
      switch (gridProjection)
      {
        case T::GridProjectionValue::Unknown:
          break;

        case T::GridProjectionValue::LatLon:
          return createGrib2LatLon(field,c,mGeometryNames);

        case T::GridProjectionValue::RotatedLatLon:
          return createGrib2RotatedLatLon(field,c,mGeometryNames);

        case T::GridProjectionValue::StretchedLatLon:
          break;

        case T::GridProjectionValue::StretchedRotatedLatLon:
          break;

        case T::GridProjectionValue::VariableResolutionLatLon:
          break;

        case T::GridProjectionValue::VariableResolutionRotatedLatLon:
          break;

        case T::GridProjectionValue::Mercator:
          break;

        case T::GridProjectionValue::TransverseMercator:
          return createGrib2TransverseMercator(field,c,mGeometryNames);

        case T::GridProjectionValue::PolarStereographic:
          return createGrib2PolarStereographic(field,c,mGeometryNames);

        case T::GridProjectionValue::LambertConformal:
          return createGrib2LambertConformal(field,c,mGeometryNames);

        case T::GridProjectionValue::ObliqueLambertConformal:
          break;

        case T::GridProjectionValue::Albers:
          break;

        case T::GridProjectionValue::Gaussian:
          break;

        case T::GridProjectionValue::RotatedGaussian:
          break;

        case T::GridProjectionValue::StretchedGaussian:
          break;

        case T::GridProjectionValue::StretchedRotatedGaussian:
          break;

        case T::GridProjectionValue::SphericalHarmonic:
          break;

        case T::GridProjectionValue::RotatedSphericalHarmonic:
          break;

        case T::GridProjectionValue::StretchedSphericalHarmonic:
          break;

        case T::GridProjectionValue::StretchedRotatedSphericalHarmonic:
          break;

        case T::GridProjectionValue::SpaceView:
          break;

        case T::GridProjectionValue::Triangular:
          break;

        case T::GridProjectionValue::Unstructured:
          break;

        case T::GridProjectionValue::EquatorialAzimuthalEquidistant:
          break;

        case T::GridProjectionValue::AzimuthRange:
          break;

        case T::GridProjectionValue::IrregularLatLon:
          break;

        case T::GridProjectionValue::LambertAzimuthalEqualArea:
          return createGrib2LambertAzimuthalEqualArea(field,c,mGeometryNames);

        case T::GridProjectionValue::CrossSection:
          break;

        case T::GridProjectionValue::Hovmoller:
          break;

        case T::GridProjectionValue::TimeSection:
          break;

        case T::GridProjectionValue::GnomonicProjection:
          break;

        case T::GridProjectionValue::SimplePolyconicProjection:
          break;

        case T::GridProjectionValue::MillersCylindricalProjection:
          break;
        default:
          break;
      }
    }
    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns a pointer to the GRIB parameter mapping for the given FMI parameter id. */

FmiParamId_grib_cptr GridDef::getGribParameterMappingByFmiId(T::FmiParamId fmiParamId)
{
  FUNCTION_TRACE
  try
  {
    auto it = mFmi_parametersFromGrib_records.find(fmiParamId);
    if (it != mFmi_parametersFromGrib_records.end())
      return &(it->second);

    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the GRIB parameter id for the given GRIB1 message. */

T::GribParamId GridDef::getGribParameterId(const GRIB1::Message& message)
{
  FUNCTION_TRACE
  try
  {
    return findGribParameterId(message,mGrib1_parameterDef_records,mGrib1_parameterDef_cache,mGrib1_parameterDef_cacheCompetitors);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the GRIB parameter id for the given GRIB2 message. */

T::GribParamId GridDef::getGribParameterId(const GRIB2::Message& message)
{
  FUNCTION_TRACE
  try
  {
    return findGribParameterId(message,mGrib2_parameterDef_records,mGrib2_parameterDef_cache,mGrib2_parameterDef_cacheCompetitors);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the GRIB1 level mapping for the given FMI level id. */

bool GridDef::getGrib1LevelDef(uint fmiLevelId,FmiLevelId_grib& def)
{
  FUNCTION_TRACE
  try
  {
    for (auto& mFmi_levelsFromGrib1_record : mFmi_levelsFromGrib1_records)
    {
      if (mFmi_levelsFromGrib1_record.mFmiLevelId == fmiLevelId)
      {
        def = mFmi_levelsFromGrib1_record;
        return true;
      }
    }
    return false;

  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the GRIB2 level mapping for the given FMI level id. */

bool GridDef::getGrib2LevelDef(uint fmiLevelId,FmiLevelId_grib& def)
{
  FUNCTION_TRACE
  try
  {
    for (auto& mFmi_levelsFromGrib2_record : mFmi_levelsFromGrib2_records)
    {
      if (mFmi_levelsFromGrib2_record.mFmiLevelId == fmiLevelId)
      {
        def = mFmi_levelsFromGrib2_record;
        return true;
      }
    }
    return false;

  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the GRIB parameter name for the given GRIB1 message. */

std::string GridDef::getGribParameterName(const GRIB1::Message& message)
{
  FUNCTION_TRACE
  try
  {
    auto gribId = message.getGribParameterId();
    if (gribId == 0)
      return std::string("");

    const auto *p = getGribParameterDefById(gribId);
    if (p)
      return p->mParameterName;

    return std::string("");
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the GRIB parameter name for the given GRIB2 message. */

std::string GridDef::getGribParameterName(const GRIB2::Message& message)
{
  FUNCTION_TRACE
  try
  {
    auto gribId = message.getGribParameterId();
    if (gribId == 0)
      return std::string("");

    const auto *p = getGribParameterDefById(gribId);
    if (p)
      return p->mParameterName;

    return std::string("");
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the FMI parameter id for the given GRIB1 message. */

T::FmiParamId GridDef::getFmiParameterId(const GRIB1::Message& message)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    auto gribId = message.getGribParameterId();
    if (gribId == 0)
      return 0;

    gribId = getGribParameterId(message);
    if (gribId == 0)
      return 0;

    const auto *r =  getFmiParameterMappingByGribId(gribId);
    if (r)
      return r->mFmiParameterId;

    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the FMI parameter id for the given GRIB2 message. */

T::FmiParamId GridDef::getFmiParameterId(const GRIB2::Message& message)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    auto gribId = message.getGribParameterId();
    if (gribId == 0)
      return 0;

    gribId = getGribParameterId(message);
    if (gribId == 0)
      return 0;

    const auto *r =  getFmiParameterMappingByGribId(gribId);
    if (r)
      return r->mFmiParameterId;

    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Returns the FMI level id for the given GRIB1 message. */

T::ParamLevelId GridDef::getFmiLevelId(const GRIB1::Message& message)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    int maxMatches = 0;
    FmiLevelId_grib def;

    for (auto& mFmi_levelsFromGrib1_record : mFmi_levelsFromGrib1_records)
    {
      int matchesRequired = mFmi_levelsFromGrib1_record.mParameterList.size();
      int matchCount = 0;
      for (auto itm = mFmi_levelsFromGrib1_record.mParameterList.begin();itm != mFmi_levelsFromGrib1_record.mParameterList.end(); ++itm)
      {
        if (message.hasAttributeValue(stringFactory[itm->first],itm->second.c_str()))
          matchCount++;
      }

      if (matchCount == matchesRequired  &&  matchCount > maxMatches)
      {
        maxMatches = matchCount;
        def = mFmi_levelsFromGrib1_record;
      }
    }

    return def.mFmiLevelId;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the FMI level id for the given GRIB2 message. */

T::ParamLevelId GridDef::getFmiLevelId(const GRIB2::Message& message)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    int maxMatches = 0;
    FmiLevelId_grib def;

    for (auto& mFmi_levelsFromGrib2_record : mFmi_levelsFromGrib2_records)
    {
      int matchesRequired = mFmi_levelsFromGrib2_record.mParameterList.size();
      int matchCount = 0;
      for (auto itm = mFmi_levelsFromGrib2_record.mParameterList.begin();itm != mFmi_levelsFromGrib2_record.mParameterList.end(); ++itm)
      {
        if (message.hasAttributeValue(stringFactory[itm->first],itm->second.c_str()))
          matchCount++;
      }

      if (matchCount == matchesRequired  &&  matchCount > maxMatches)
      {
        maxMatches = matchCount;
        def = mFmi_levelsFromGrib2_record;
      }
    }

    return def.mFmiLevelId;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the FMI parameter id for the given FMI parameter name. */

T::FmiParamId GridDef::getFmiParameterIdByFmiName(const std::string& fmiParamName)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    const auto *p = getFmiParameterDefByName(fmiParamName);
    if (p)
      return p->mFmiParameterId;

    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the FMI parameter id for the given newbase parameter name. */

T::FmiParamId GridDef::getFmiParameterIdByNewbaseName(const std::string& newbaseParamName)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    std::string key = toUpperString(newbaseParamName);

    auto p = mNewbaseNameToId.find(key);
    if (p != mNewbaseNameToId.end())
    {
      auto pp = mNewbaseIdToFmiId.find(p->second);
      if (pp != mNewbaseIdToFmiId.end())
        return pp->second;
    }
    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the FMI parameter id for the given NetCDF parameter name. */

T::FmiParamId GridDef::getFmiParameterIdByNetCdfName(const std::string& netCdfParamName)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    std::string key = toUpperString(netCdfParamName);
    auto p = mNetCdfNameToFmiId.find(key);
    if (p != mNetCdfNameToFmiId.end())
      return p->second;

    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the FMI parameter id for the given newbase parameter id. */

T::FmiParamId GridDef::getFmiParameterIdByNewbaseId(T::NewbaseParamId newbaseParamId)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    auto p = mNewbaseIdToFmiId.find(newbaseParamId);
    if (p != mNewbaseIdToFmiId.end())
      return p->second;

    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the FMI parameter id for the given GRIB parameter id. */

T::FmiParamId GridDef::getFmiParameterIdByGribId(T::GribParamId gribParamId)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    auto p = mGribIdToFmiId.find(gribParamId);
    if (p != mGribIdToFmiId.end())
      return p->second;

    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Returns a pointer to the FMI aggregation definition for the given aggregation id. */

AggregationDef_cptr GridDef::getFmiAggregationDef(int aggregationId)
{
  FUNCTION_TRACE
  try
  {
    for (auto& mFmi_aggregationDef_record : mFmi_aggregationDef_records)
    {
      if (mFmi_aggregationDef_record.mAggregationId == aggregationId)
        return &mFmi_aggregationDef_record;
    }
    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Returns a pointer to the FMI parameter definition for the given FMI parameter id. */

FmiParamDef_cptr GridDef::getFmiParameterDefById(T::FmiParamId fmiParamId)
{
  FUNCTION_TRACE
  try
  {
    auto it = mFmi_parameterDef_records.find(fmiParamId);
    if (it != mFmi_parameterDef_records.end())
      return &(it->second);

    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}






/*! \brief Returns a pointer to the FMI parameter mapping for the given newbase parameter id. */

FmiParamId_newbase_cptr GridDef::getFmiParameterMappingByNewbaseId(T::NewbaseParamId newbaseParamId)
{
  FUNCTION_TRACE
  try
  {
    auto it = mNewbaseIdToFmiId.find(newbaseParamId);
    if (it != mNewbaseIdToFmiId.end())
      return getNewbaseParameterMappingByFmiId(it->second);

    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns a pointer to the FMI parameter mapping for the given NetCDF parameter name. */

FmiParamId_netCdf_cptr GridDef::getFmiParameterMappingByNetCdfName(const std::string& netCdfParamName)
{
  FUNCTION_TRACE
  try
  {
    std::string key = toUpperString(netCdfParamName);
    auto it = mNetCdfNameToFmiId.find(key);
    if (it != mNetCdfNameToFmiId.end())
      return getNetCdfParameterMappingByFmiId(it->second);

    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns a pointer to the FMI parameter mapping for the given GRIB parameter id. */

FmiParamId_grib_cptr GridDef::getFmiParameterMappingByGribId(T::GribParamId gribParamId)
{
  FUNCTION_TRACE
  try
  {
    auto it = mGribIdToFmiId.find(gribParamId);
    if (it != mGribIdToFmiId.end())
      return getGribParameterMappingByFmiId(it->second);

    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns a pointer to the newbase parameter mapping for the given FMI parameter id. */

FmiParamId_newbase_cptr GridDef::getNewbaseParameterMappingByFmiId(T::FmiParamId fmiParamId)
{
  FUNCTION_TRACE
  try
  {
    auto it = mFmi_parametersFromNewbase_records.find(fmiParamId);
    if (it != mFmi_parametersFromNewbase_records.end())
      return &(it->second);

    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns a pointer to the NetCDF parameter mapping for the given FMI parameter id. */

FmiParamId_netCdf_cptr GridDef::getNetCdfParameterMappingByFmiId(T::FmiParamId fmiParamId)
{
  FUNCTION_TRACE
  try
  {
    auto it = mFmi_parametersFromNetCdf_records.find(fmiParamId);
    if (it != mFmi_parametersFromNetCdf_records.end())
      return &(it->second);

    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Fetches a newbase parameter definition by FMI parameter id (copy out). */

bool GridDef::getNewbaseParameterDefByFmiId(T::FmiParamId fmiParamId,NewbaseParameterDef& paramDef)
{
  FUNCTION_TRACE
  try
  {
    const auto *p = getNewbaseParameterMappingByFmiId(fmiParamId);
    if (p == nullptr)
      return false;

    const auto *n = getNewbaseParameterDefById(p->mNewbaseParameterId);
    if (n == nullptr)
      return false;

    paramDef = *n;
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Fetches a NetCDF parameter definition by FMI parameter id (copy out). */

bool GridDef::getNetCdfParameterDefByFmiId(T::FmiParamId fmiParamId,NetCdfParameterDef& paramDef)
{
  FUNCTION_TRACE
  try
  {
    const auto *p = getNetCdfParameterMappingByFmiId(fmiParamId);
    if (p == nullptr)
      return false;

    const auto *n = getNetCdfParameterDefByName(p->mNetCdfParameterName);
    if (n == nullptr)
      return false;

    paramDef = *n;
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Fetches a newbase parameter definition by newbase parameter name (copy out). */

bool GridDef::getNewbaseParameterDefByName(const std::string& newbaseParamName,NewbaseParameterDef& paramDef)
{
  FUNCTION_TRACE
  try
  {
    const auto *p = GridDef::getNewbaseParameterDefByName(newbaseParamName);
    if (p == nullptr)
      return false;

    paramDef = *p;
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Fetches a NetCDF parameter definition by NetCDF parameter name (copy out). */

bool GridDef::getNetCdfParameterDefByName(const std::string& netCdfParamName,NetCdfParameterDef& paramDef)
{
  FUNCTION_TRACE
  try
  {
    const auto *p = GridDef::getNetCdfParameterDefByName(netCdfParamName);
    if (p == nullptr)
      return false;

    paramDef = *p;
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Fetches the newbase parameter mapping for the given FMI parameter id (copy out). */

bool GridDef::getNewbaseParameterMappingByFmiId(T::FmiParamId fmiParamId,FmiParameterId_newbase& paramMapping)
{
  try
  {
    FmiParamId_newbase_cptr p = getNewbaseParameterMappingByFmiId(fmiParamId);
    if (p)
    {
      paramMapping = *p;
      return true;
    }
    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Fetches the NetCDF parameter mapping for the given FMI parameter id (copy out). */

bool GridDef::getNetCdfParameterMappingByFmiId(T::FmiParamId fmiParamId,FmiParameterId_netCdf& paramMapping)
{
  try
  {
    FmiParamId_netCdf_cptr p = getNetCdfParameterMappingByFmiId(fmiParamId);
    if (p)
    {
      paramMapping = *p;
      return true;
    }
    return false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Fetches a newbase parameter definition by newbase parameter id (copy out). */

bool GridDef::getNewbaseParameterDefById(T::NewbaseParamId newbaseParamId,NewbaseParameterDef& paramDef)
{
  FUNCTION_TRACE
  try
  {
    const auto *n = getNewbaseParameterDefById(newbaseParamId);
    if (n == nullptr)
      return false;

    paramDef = *n;
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns a pointer to the FMI parameter definition for the given newbase parameter id. */

FmiParamDef_cptr GridDef::getFmiParameterDefByNewbaseId(T::NewbaseParamId newbaseParamId)
{
  FUNCTION_TRACE
  try
  {
    auto f = mNewbaseIdToFmiId.find(newbaseParamId);
    if (f != mNewbaseIdToFmiId.end())
      return getFmiParameterDefById(f->second);

    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns a pointer to the FMI parameter definition for the given NetCDF parameter name. */

FmiParamDef_cptr GridDef::getFmiParameterDefByNetCdfName(const std::string& netCdfParamName)
{
  FUNCTION_TRACE
  try
  {
    const auto *p = getFmiParameterMappingByNetCdfName(netCdfParamName);
    if (p)
      return getFmiParameterDefById(p->mFmiParameterId);

    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns a pointer to the FMI parameter definition for the given GRIB parameter id. */

FmiParamDef_cptr GridDef::getFmiParameterDefByGribId(T::GribParamId gribParamId)
{
  FUNCTION_TRACE
  try
  {
    const auto *p = getFmiParameterMappingByGribId(gribParamId);
    if (p)
      return getFmiParameterDefById(p->mFmiParameterId);

    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns a pointer to the FMI parameter definition for the given FMI parameter name. */

FmiParamDef_cptr GridDef::getFmiParameterDefByName(const std::string& fmiParamName)
{
  FUNCTION_TRACE
  try
  {
    std::string key = toUpperString(fmiParamName);
    auto it = mFmiNameToId.find(key);
    if (it != mFmiNameToId.end())
      return getFmiParameterDefById(it->second);

    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Fetches an FMI parameter definition by FMI parameter id (copy out). */

bool GridDef::getFmiParameterDefById(T::FmiParamId fmiParamId,FmiParameterDef& paramDef)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    const auto *def = getFmiParameterDefById(fmiParamId);
    if (def == nullptr)
      return false;

    paramDef = *def;
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Fetches an FMI parameter definition by newbase parameter id (copy out). */

bool GridDef::getFmiParameterDefByNewbaseId(T::NewbaseParamId newbaseParamId,FmiParameterDef& paramDef)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    const auto *def = getFmiParameterDefByNewbaseId(newbaseParamId);
    if (def == nullptr)
      return false;

    paramDef = *def;
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Fetches an FMI parameter definition by NetCDF parameter name (copy out). */

bool GridDef::getFmiParameterDefByNetCdfName(const std::string& netCdfParamName,FmiParameterDef& paramDef)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    const auto *def = getFmiParameterDefByNetCdfName(netCdfParamName);
    if (def == nullptr)
      return false;

    paramDef = *def;
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Fetches an FMI parameter definition by GRIB parameter id (copy out). */

bool GridDef::getFmiParameterDefByGribId(T::GribParamId gribParamId,FmiParameterDef& paramDef)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    const auto *def = getFmiParameterDefByGribId(gribParamId);
    if (def == nullptr)
      return false;

    paramDef = *def;
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Fetches an FMI parameter definition by FMI parameter name (copy out). */

bool GridDef::getFmiParameterDefByName(const std::string& fmiParamName,FmiParameterDef& paramDef)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    const auto *def = getFmiParameterDefByName(fmiParamName);
    if (def == nullptr)
      return false;

    paramDef = *def;
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the FMI parameter name for the given GRIB1 message. */

std::string GridDef::getFmiParameterName(const GRIB1::Message& message)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    auto fmiId = message.getFmiParameterId();
    if (fmiId == 0)
      return std::string("");

    const auto *p = getFmiParameterDefById(fmiId);
    if (p == nullptr)
      return std::string("");

    return p->mParameterName;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the FMI parameter name for the given GRIB2 message. */

std::string GridDef::getFmiParameterName(const GRIB2::Message& message)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    auto fmiId = message.getFmiParameterId();
    if (fmiId == 0)
      return std::string("");

    const auto *p = getFmiParameterDefById(fmiId);
    if (p == nullptr)
      return std::string("");

    return p->mParameterName;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the FMI parameter description for the given GRIB1 message. */

std::string GridDef::getFmiParameterDescription(const GRIB1::Message& message)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    auto fmiId = message.getFmiParameterId();
    if (fmiId == 0)
      return std::string("");

    const auto *p = getFmiParameterDefById(fmiId);
    if (p == nullptr)
      return std::string("");

    return p->mParameterDescription;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the FMI parameter description for the given GRIB2 message. */

std::string GridDef::getFmiParameterDescription(const GRIB2::Message& message)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    auto fmiId = message.getFmiParameterId();
    if (fmiId == 0)
      return std::string("");

    const auto *p = getFmiParameterDefById(fmiId);
    if (p == nullptr)
      return std::string("");

    return p->mParameterDescription;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the FMI parameter units for the given GRIB1 message. */

std::string GridDef::getFmiParameterUnits(const GRIB1::Message& message)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    auto fmiId = message.getFmiParameterId();
    if (fmiId == 0)
      return std::string("");

    const auto *p = getFmiParameterDefById(fmiId);
    if (p == nullptr)
      return std::string("");

    return p->mParameterUnits;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the FMI parameter units for the given GRIB2 message. */

std::string GridDef::getFmiParameterUnits(const GRIB2::Message& message)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    auto fmiId = message.getFmiParameterId();
    if (fmiId == 0)
      return std::string("");

    const auto *p = getFmiParameterDefById(fmiId);
    if (p == nullptr)
      return std::string("");

    return p->mParameterUnits;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the FMI area interpolation method for the given GRIB1 message. */

short GridDef::getFmiParameterInterpolationMethod(const GRIB1::Message& message)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    auto fmiId = message.getFmiParameterId();
    if (fmiId == 0)
      return T::AreaInterpolationMethod::None;

    const auto *p = getFmiParameterDefById(fmiId);
    if (p == nullptr)
      return T::AreaInterpolationMethod::None;

    return p->mAreaInterpolationMethod;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the FMI area interpolation method for the given GRIB2 message. */

short GridDef::getFmiParameterInterpolationMethod(const GRIB2::Message& message)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    auto fmiId = message.getFmiParameterId();
    if (fmiId == 0)
      return T::AreaInterpolationMethod::None;

    const auto *p = getFmiParameterDefById(fmiId);
    if (p == nullptr)
      return T::AreaInterpolationMethod::None;

    return p->mAreaInterpolationMethod;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns a pointer to the newbase parameter definition for the given newbase parameter id. */

NewbaseParamDef_cptr GridDef::getNewbaseParameterDefById(T::NewbaseParamId newbaseParamId)
{
  FUNCTION_TRACE
  try
  {
    if (newbaseParamId == 0)
      return nullptr;

    auto it = mNewbase_parameterDef_records.find(newbaseParamId);
    if (it != mNewbase_parameterDef_records.end())
      return &(it->second);

    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns a pointer to the newbase parameter definition for the given newbase parameter name. */

NewbaseParamDef_cptr GridDef::getNewbaseParameterDefByName(const std::string& newbaseParamName)
{
  FUNCTION_TRACE
  try
  {
    std::string key = toUpperString(newbaseParamName);
    auto f = mNewbaseNameToId.find(key);
    if (f != mNewbaseNameToId.end())
      return getNewbaseParameterDefById(f->second);

    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns a pointer to the NetCDF parameter definition for the given NetCDF parameter name. */

NetCdfParamDef_cptr GridDef::getNetCdfParameterDefByName(const std::string& netCdfParamName)
{
  FUNCTION_TRACE
  try
  {
    std::string key = toUpperString(netCdfParamName);
    auto it = mNetCdf_parameterDef_records.find(key);
    if (it != mNetCdf_parameterDef_records.end())
      return &(it->second);

    return nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the newbase parameter id for the given GRIB1 message. */

T::NewbaseParamId GridDef::getNewbaseParameterId(const GRIB1::Message& message)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    auto fmiId = message.getFmiParameterId();
    if (fmiId == 0)
      return 0;

    auto f = mFmiIdToNewbaseId.find(fmiId);
    if (f != mFmiIdToNewbaseId.end())
      return f->second;

    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the newbase parameter id for the given GRIB2 message. */

T::NewbaseParamId GridDef::getNewbaseParameterId(const GRIB2::Message& message)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    auto fmiId = message.getFmiParameterId();
    if (fmiId == 0)
      return 0;

    auto f = mFmiIdToNewbaseId.find(fmiId);
    if (f != mFmiIdToNewbaseId.end())
      return f->second;

    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the newbase parameter name for the given GRIB1 message. */

std::string GridDef::getNewbaseParameterName(const GRIB1::Message& message)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    T::NewbaseParamId id = getNewbaseParameterId(message);
    if (id == 0)
      return std::string("");

    const auto *n = getNewbaseParameterDefById(id);
    if (n == nullptr)
      return std::string("");

    return n->mParameterName;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the newbase parameter name for the given GRIB2 message. */

std::string GridDef::getNewbaseParameterName(const GRIB2::Message& message)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    T::NewbaseParamId id = getNewbaseParameterId(message);
    if (id == 0)
      return std::string("");

    const auto *n = getNewbaseParameterDefById(id);
    if (n == nullptr)
      return std::string("");

    return n->mParameterName;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the NetCDF parameter name for the given GRIB1 message. */

std::string GridDef::getNetCdfParameterName(const GRIB1::Message& message)
{
  FUNCTION_TRACE
  try  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    auto fmiId = message.getFmiParameterId();
    if (fmiId == 0)
      return std::string("");

    const auto *p = getNetCdfParameterMappingByFmiId(fmiId);
    if (!p)
      return std::string("");

    return p->mNetCdfParameterName;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the NetCDF parameter name for the given GRIB2 message. */

std::string GridDef::getNetCdfParameterName(const GRIB2::Message& message)
{
  FUNCTION_TRACE
  try
  {
    updateCheck();
    AutoReadLock lock(&mModificationLock);

    auto fmiId = message.getFmiParameterId();
    if (fmiId == 0)
      return std::string("");

    const auto *p = getNetCdfParameterMappingByFmiId(fmiId);
    if (!p)
      return std::string("");

    return p->mNetCdfParameterName;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




}  // namespace GRIB2
}  // namespace SmartMet
