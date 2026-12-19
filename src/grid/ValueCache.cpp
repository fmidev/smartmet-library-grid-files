#include "ValueCache.h"
#include <macgyver/Exception.h>
#include <sys/stat.h>
#include <dirent.h>
#include <macgyver/DateTime.h>
#include <algorithm>
#include <atomic>
#include <mutex>
#include <unordered_map>
#include <vector>
#include <utility>
#include "../common/AttributeNode.h"
#include "../common/AutoReadLock.h"
#include "../common/AutoWriteLock.h"
#include "Typedefs.h"
#include <fmt/format.h>
#include <string>


namespace SmartMet
{
namespace GRID
{

/*! \brief This is a global cache object. */
ValueCache valueCache;



namespace
{
// The insert stamps of the cache slots, kept outside the class to keep its layout unchanged.
// A slot's stamp is set under the cache's write lock when values are inserted into it and
// read under its read lock. The counter is never reset, so a stamp is never reused.

//
// The state is allocated on first use and never destroyed, since the global valueCache
// above is destroyed after any static objects defined below it.

struct InsertStampState
{
  std::mutex mutex;
  std::unordered_map<const ValueCache*,std::vector<UInt64>> table;
  std::atomic<UInt64> counter{0};
};

InsertStampState& insertStampState()
{
  static auto* state = new InsertStampState;
  return *state;
}

std::vector<UInt64>* insertStamps(const ValueCache* cache,bool create = false)
{
  auto& state = insertStampState();
  std::lock_guard<std::mutex> lock(state.mutex);
  if (create)
    return &state.table[cache];
  auto it = state.table.find(cache);
  if (it == state.table.end())
    return nullptr;
  return &it->second;
}

UInt64 nextInsertStamp()
{
  return ++insertStampState().counter;
}

void eraseInsertStamps(const ValueCache* cache)
{
  auto& state = insertStampState();
  std::lock_guard<std::mutex> lock(state.mutex);
  state.table.erase(cache);
}
}  // namespace



/*! \brief The constructor of the class. */

ValueCache::ValueCache()
{
  try
  {
    mAccessCounter = 0;
    mKeyCounter = 0;
    mMaxSize = 1000;
    mEntryList = nullptr;
    init(1000,1000);
    mFileCacheEnabled = false;

    mCacheStats.starttime = Fmi::SecondClock::universal_time();
    mCacheStats.maxsize = mMaxSize*1000000;
    mCacheStats.size = 0;
    mCacheStats.inserts = 0;
    mCacheStats.hits = 0;
    mCacheStats.misses = 0;

    mCacheHits.store(0);
    mCacheMisses.store(0);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief The destructor of the class. */

ValueCache::~ValueCache()
{
  try
  {
    clear();
    eraseInsertStamps(this);
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Destructor failed",nullptr);
    exception.printError();
  }
}





/*! \brief This method can be used for reinitializing the cache size and the time limit
    for the data removal.
*/

void ValueCache::init(uint maxLen,UInt64 maxSize)
{
  try
  {
    init(maxLen,maxSize,false);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Reinitializes the cache with the given size limits and file-cache mode. */

void ValueCache::init(uint maxLen,UInt64 maxSize,bool fileCacheEnabled)
{
  try
  {
    clear();
    mKeyCounter = 0;
    mMaxLength = maxLen;
    mMaxSize = maxSize;
    mCacheStats.maxsize = mMaxSize*1000000;
    mFileCacheEnabled = fileCacheEnabled;

    AutoWriteLock lock(&mModificationLock);

    mEntryList = new ValueCacheEntry_ptr[mMaxLength];
    for (uint t=0; t<mMaxLength; t++)
      mEntryList[t] = nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Sets the on-disk cache directory and removes any stale cache files from it. */

void ValueCache::setCacheDir(const char *cacheDir)
{
  try
  {
    mCacheDir = cacheDir;
    std::string fname = fmt::format("{}/GRID_{:08d}.dat",mCacheDir.c_str(),mKeyCounter);

    DIR *dp = opendir(cacheDir);
    if (dp == nullptr)
      return;

    bool ind = true;

    while (ind)
    {
      struct dirent *ep = readdir(dp);
      if (ep != nullptr)
      {
        if (ep->d_type == DT_REG)
        {
          if (strncmp(ep->d_name,"GRID_",5) == 0)
          {
            std::string fullName = fmt::format("{}/{}", cacheDir, ep->d_name);
            (void)remove(fullName.c_str());
          }
        }
      }
      else
      {
        ind = false;
      }
    }
    closedir(dp);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Populates the given statistics map with this cache's metrics. */

void ValueCache::getCacheStats(Fmi::Cache::CacheStatistics& statistics) const
{
  try
  {
    Fmi::Cache::CacheStats stats = mCacheStats;
    stats.hits = mCacheHits.load(std::memory_order_relaxed);
    stats.misses = mCacheMisses.load(std::memory_order_relaxed);
    statistics.insert(std::make_pair("Grid-files::gridData_cache", stats));
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Adds the current cache configuration and usage attributes to the given parent node. */

void ValueCache::getStateAttributes(const std::shared_ptr<T::AttributeNode>& parent)
{
  try
  {
    if (mFileCacheEnabled)
    {
      parent->addAttribute("Type","filesys");
      parent->addAttribute("Directory",mCacheDir);
    }
    else
      parent->addAttribute("Type","memory");

    parent->addAttribute("Current Size (Mb)",mCacheStats.size / 1000000);
    parent->addAttribute("Max Size (Mb)",mMaxSize);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Returns an available cache slot key, evicting the least-recently-used entry if needed. */

uint ValueCache::getEmpty()
{
  try
  {
    UInt64 ac = mAccessCounter;
    uint idx = 0xFFFFFFFF;

    uint key = mKeyCounter;
    uint k = 0;

    for (uint t=0; t<mMaxLength; t++)
    {
      key++;
      uint i = key % mMaxLength;

      if (mEntryList[i] == nullptr)
        return key;

      if (mEntryList[i]->mAccessCounter < ac)
      {
        ac = mEntryList[i]->mAccessCounter;
        idx = i;
        k = key;
      }
    }

    if (idx != 0xFFFFFFFF &&  mEntryList[idx] != nullptr)
    {
      mCacheStats.size -= mEntryList[idx]->mSize * sizeof(T::ParamValue);
      delete mEntryList[idx];
      mEntryList[idx] = nullptr;
    }

    return k;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Evicts the cache entry with the lowest access counter. */

void ValueCache::deleteOldest()
{
  try
  {
    UInt64 ac = mAccessCounter;
    uint idx = 0xFFFFFFFF;

    for (uint t=0; t<mMaxLength; t++)
    {
      if (mEntryList[t] != nullptr)
      {
        if (mEntryList[t]->mAccessCounter < ac)
        {
          ac = mEntryList[t]->mAccessCounter;
          idx = t;
        }
      }
    }

    if (idx != 0xFFFFFFFF  &&  mEntryList[idx] != nullptr)
    {
      mCacheStats.size -= mEntryList[idx]->mSize * sizeof(T::ParamValue);
      delete mEntryList[idx];
      mEntryList[idx] = nullptr;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief The method clears all memory structures used by the cache. */

void ValueCache::clear()
{
  try
  {
    AutoWriteLock lock(&mModificationLock);

    if (mEntryList != nullptr)
    {
      for (uint t=0; t<mMaxLength; t++)
      {
        if (mEntryList[t] != nullptr)
        {
          delete mEntryList[t];
          mEntryList[t] = nullptr;
        }
      }
      delete[] mEntryList;
      mEntryList = nullptr;
    }
    mAccessCounter = 0;
    mKeyCounter = 0;

    mCacheStats.size = 0;
    mCacheStats.inserts = 0;
    mCacheStats.hits = 0;
    mCacheStats.misses = 0;

    mCacheHits.store(0);
    mCacheMisses.store(0);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Returns the current size of all cached entries in bytes. */

UInt64 ValueCache::getSizeInBytes()
{
  try
  {
    UInt64 memorySize = 0;

    if (mEntryList != nullptr)
    {
      for (uint t=0; t<mMaxLength; t++)
      {
        if (mEntryList[t] != nullptr)
        {
          memorySize += mEntryList[t]->mSize;
        }
      }
    }
    return memorySize * sizeof(T::ParamValue);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Evicts entries until the cache size is within the configured limit. */

void ValueCache::checkLimits()
{
  try
  {
    AutoWriteLock lock(&mModificationLock);

    UInt64 memorySize = getSizeInBytes();

    while (memorySize > (mMaxSize*1000000))
    {
      deleteOldest();
      memorySize = getSizeInBytes();
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief This method adds a new value vector into the cache.

       \param values      The value vector.
       \return            The key to the cached data.
*/

uint ValueCache::addValues(T::ParamValue_vec& values)
{
  try
  {
    uint sz = values.size();
    if (sz == 0)
      return 0;

    checkLimits();

    AutoWriteLock lock(&mModificationLock);

    mKeyCounter = getEmpty();
    uint idx = mKeyCounter % mMaxLength;

    if (mEntryList[idx])
    {
      mCacheStats.size -= mEntryList[idx]->mSize * sizeof(T::ParamValue);
      delete mEntryList[idx];
      mEntryList[idx] = nullptr;
    }

    if (mFileCacheEnabled)
    {
      std::string fname = fmt::format("{}/GRID_{:08d}.dat",mCacheDir.c_str(),mKeyCounter);
      mEntryList[idx] = new ValueCacheEntry(mKeyCounter,values,fname.c_str());
    }
    else
    {
      mEntryList[idx] = new ValueCacheEntry(mKeyCounter,values,nullptr);
    }

    mCacheStats.inserts++;
    mCacheStats.size += mEntryList[idx]->mSize * sizeof(T::ParamValue);
    mEntryList[idx]->mAccessCounter = mAccessCounter++;

    std::vector<UInt64>* stamps = insertStamps(this,true);
    if (stamps->size() != mMaxLength)
      stamps->assign(mMaxLength,0);
    (*stamps)[idx] = nextInsertStamp();

    return mKeyCounter;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief This method returns a value vector from the cache according to its cache key.

       \param key         The value vector's cache key.
       \param values      The returned value vector.
       \return            The method returns 'true' if the value vector was found
                          from the cache. Otherwise the method return false.
*/

bool ValueCache::getValues(uint key,T::ParamValue_vec& values)
{
  try
  {
    uint idx = key % mMaxLength;

    AutoReadLock lock(&mModificationLock);

    ValueCacheEntry_ptr entry = mEntryList[idx];

    if (!entry || entry->mKey != key || !entry->mGrid)
    {
      mCacheMisses.fetch_add(1,std::memory_order_relaxed);
      return false;
    }

    mCacheHits.fetch_add(1,std::memory_order_relaxed);

    uint sz = entry->mSize;
    T::ParamValue *grid = entry->mGrid;

    values.assign(grid,grid+sz);

    entry->mAccessCounter = mAccessCounter++;
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}



bool ValueCache::getValuesStamp(uint key,UInt64& stamp)
{
  try
  {
    stamp = 0;
    if (key == 0)
      return false;

    AutoReadLock lock(&mModificationLock);

    if (mEntryList == nullptr || mMaxLength == 0)
      return false;

    uint idx = key % mMaxLength;
    ValueCacheEntry_ptr entry = mEntryList[idx];
    if (!entry || entry->mKey != key || !entry->mGrid)
      return false;

    const std::vector<UInt64>* stamps = insertStamps(this);
    if (stamps == nullptr || idx >= stamps->size() || (*stamps)[idx] == 0)
      return false;

    stamp = (*stamps)[idx];

    // Identifying the values counts as using them, as in getValues()
    entry->mAccessCounter.store(mAccessCounter.fetch_add(1,std::memory_order_relaxed),std::memory_order_relaxed);
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





bool ValueCache::getValuesByIndexList(uint key,std::vector<uint>& indexList,T::ParamValue_vec& values)
{
  try
  {
    uint sz = indexList.size();
    if (!sz)
      return false;

    uint idx = key % mMaxLength;

    AutoReadLock lock(&mModificationLock);

    ValueCacheEntry_ptr entry = mEntryList[idx];

    if (!entry || entry->mKey != key || !entry->mGrid)
    {
      mCacheMisses.fetch_add(1,std::memory_order_relaxed);
      return false;
    }

    mCacheHits.fetch_add(1,std::memory_order_relaxed);

    uint gsz = entry->mSize;
    T::ParamValue *grid = entry->mGrid;

    values.reserve(sz);
    for (std::size_t t=0; t<sz; t++)
    {
      uint i = indexList[t];
      if (i < gsz)
        values.push_back(grid[i]);
      else
        values.push_back(ParamValueMissing);
    }

    entry->mAccessCounter = mAccessCounter++;
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Deletes the cached value vector identified by the given key. */

void ValueCache::deleteValues(uint key)
{
  try
  {
    uint idx = key % mMaxLength;

    AutoWriteLock lock(&mModificationLock);
    ValueCacheEntry_ptr entry = mEntryList[idx];

    if (!entry || entry->mKey != key || !entry->mGrid)
      return;

    mCacheStats.size -= entry->mSize * sizeof(T::ParamValue);

    delete mEntryList[idx];
    mEntryList[idx] = nullptr;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}



/*! \brief This method returns the minimum and the maximum values stored into
    the cached value vector.

       \param key         The value vector's cache key.
       \param minValue    The minimum value in the value vector.
       \param maxValue    The maxmum value in the value vector.
       \return            The method returns 'true' if the value vector was found
                          from the cache. Otherwise the method return false.
*/

bool ValueCache::getMinAndMaxValues(uint key,T::ParamValue& minValue,T::ParamValue& maxValue)
{
  try
  {
    minValue = 1000000000;
    maxValue = -1000000000;

    uint idx = key % mMaxLength;

    AutoReadLock lock(&mModificationLock);

    ValueCacheEntry_ptr entry = mEntryList[idx];

    if (!entry || entry->mKey != key || !entry->mGrid)
      return false;

    T::ParamValue *values = entry->mGrid;
    std::size_t sz = entry->mSize;
    for (std::size_t t=0; t < sz; t++)
    {
      auto val = values[t];
      if (val != ParamValueMissing)
      {
        maxValue = std::max(val, maxValue);

        minValue = std::min(val, minValue);
      }
    }
    entry ->mAccessCounter = mAccessCounter++;

    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}


}
}
