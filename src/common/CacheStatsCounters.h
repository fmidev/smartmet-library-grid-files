#pragma once

#include <macgyver/CacheStats.h>
#include <cstddef>


namespace SmartMet
{

/*! \brief Thread-safe updates of the counters of the shared Fmi::Cache::CacheStats structures.

    The coordinate and point caches of the grid files are used by all the request threads at
    the same time, and their statistics are global CacheStats structures with plain counters.
    The counters are therefore updated and read with relaxed atomic operations: they are
    statistics only and need no ordering with respect to other data. */

/*! \brief Increment a counter by one. */

inline void cacheStatsIncrement(std::size_t& counter)
{
  __atomic_fetch_add(&counter,1,__ATOMIC_RELAXED);
}


/*! \brief Set a counter. */

inline void cacheStatsSet(std::size_t& counter,std::size_t value)
{
  __atomic_store_n(&counter,value,__ATOMIC_RELAXED);
}


/*! \brief Return a copy of the statistics with the counters read atomically. The start time
    is set only when the cache is initialized or cleared. */

inline Fmi::Cache::CacheStats cacheStatsSnapshot(const Fmi::Cache::CacheStats& stats)
{
  Fmi::Cache::CacheStats copy(stats.starttime);
  copy.maxsize = __atomic_load_n(&stats.maxsize,__ATOMIC_RELAXED);
  copy.size = __atomic_load_n(&stats.size,__ATOMIC_RELAXED);
  copy.inserts = __atomic_load_n(&stats.inserts,__ATOMIC_RELAXED);
  copy.hits = __atomic_load_n(&stats.hits,__ATOMIC_RELAXED);
  copy.misses = __atomic_load_n(&stats.misses,__ATOMIC_RELAXED);
  copy.evictions = __atomic_load_n(&stats.evictions,__ATOMIC_RELAXED);
  return copy;
}

}  // namespace SmartMet
