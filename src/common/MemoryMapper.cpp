#include "MemoryMapper.h"
#include <macgyver/Exception.h>
#include <macgyver/ThreadName.h>
#include <fmt/format.h>
#include <macgyver/MappedFile.h>
#include <boost/iostreams/device/mapped_file.hpp>
#include <atomic>
#include <iostream>
#include <cerrno>
#include <cstdio>
#include <ctime>
#include <cstring>
#include <utility>
#include "AutoWriteLock.h"
#include "AutoReadLock.h"
#include "AutoThreadLock.h"
#include "GeneralFunctions.h"
#include "DataFetcher_filesys.h"
#include "DataFetcher_network.h"
#include "ShowFunction.h"
#include "AttributeNode.h"
#include "MapInfo.h"
#include <linux/userfaultfd.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <sys/ioctl.h>
#include <fcntl.h>
#include <poll.h>
#include <curl/curl.h>
#include <sys/utsname.h>

#ifndef UFFD_USER_MODE_ONLY
// Kernel headers older than 5.11 (RHEL8) do not define the flag
#define UFFD_USER_MODE_ONLY 1
#endif


#define FUNCTION_TRACE FUNCTION_TRACE_OFF


namespace SmartMet
{


MemoryMapper memoryMapper;



/*! \brief Thread entry point that runs the MemoryMapper fault handler loop. */

namespace
{
void* fault_handler_thread(void *arg)
{
  Fmi::set_thread_name("mmap-fault");
  auto *mapper = (MemoryMapper*)arg;
  mapper->faultHandlerThread();
  pthread_exit(nullptr);
}



/*! \brief Thread entry point that runs the MemoryMapper fault processing loop. */

void* fault_processing_thread(void *arg)
{
  static std::atomic<unsigned> counter{0};
  Fmi::set_thread_name(fmt::format("mmap-flt-{}", ++counter));
  auto *mapper = (MemoryMapper*)arg;
  mapper->faultProcessingThread();
  pthread_exit(nullptr);
}

/*! \brief Converts a Unix file mode bitmask into a human-readable rwx permission string. */

std::string permission_string(mode_t mode)
{
  std::string permissions;
  permissions += ((mode & S_IRUSR) ? "r" : "-");
  permissions += ((mode & S_IWUSR) ? "w" : "-");
  permissions += ((mode & S_IXUSR) ? "x" : "-");
  permissions += ((mode & S_IRGRP) ? "r" : "-");
  permissions += ((mode & S_IWGRP) ? "w" : "-");
  permissions += ((mode & S_IXGRP) ? "x" : "-");
  permissions += ((mode & S_IROTH) ? "r" : "-");
  permissions += ((mode & S_IWOTH) ? "w" : "-");
  permissions += ((mode & S_IXOTH) ? "x" : "-");
  return permissions;
}
}  // namespace
  

/*! \brief Constructs the MemoryMapper with default configuration values. */

MemoryMapper::MemoryMapper()
{
  FUNCTION_TRACE
  try
  {
    mEnabled = false;
    mMaxProcessingThreads = 30;
    mMaxMessages = 100000;
    mMessage = nullptr;
    mFileHandleLimit = 10000;
    mFaultProcessingThread = nullptr;

    mThreadsRunning = 0;
    mStopRequired = false;
    mMessageReadCount.store(0);
    mMessageProcessCount.store(0);
    mUffd = -1;
    mPageSize = 0;
    mPageCache = nullptr;
    mPageCacheIndex = nullptr;
    mPageCacheCounter = 0;
    mPageCacheFreedCounter = 0;
    mPageCacheSize = 2000000;
    mPremapEnabled = true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Constructor failed!",nullptr);
  }
}





/*! \brief Destructor; signals worker threads to stop and frees mapper resources. */

MemoryMapper::~MemoryMapper()
{
  FUNCTION_TRACE
  mStopRequired = true;

  while (mEnabled  &&  mThreadsRunning)
    time_usleep(0,100);

  delete [] mMessage;

  
    delete [] mFaultProcessingThread;

  curl_global_cleanup();
}




/*! \brief Inserts a new memory-mapping descriptor into the sorted mapping list. */

void MemoryMapper::addMapInfo(const MapInfo_sptr& mapInfo)
{
  FUNCTION_TRACE
  try
  {

    // std::cout << "MAP " << mapInfo->protocol << ":" << mapInfo->serverType << ":" << mapInfo->server << ":" << mapInfo->filename << "\n";

    //AutoWriteLock lock(&mModificationLock);

    int length = mMemoryMappings.size();
    int idx = getClosestIndex(mapInfo->memoryPtr);

    while (idx < length  &&  mMemoryMappings[idx]->memoryPtr <  mapInfo->memoryPtr)
      idx++;

    if (idx == length)
    {
      mMemoryMappings.push_back(mapInfo);
      return;
    }

    mMemoryMappings.insert(mMemoryMappings.begin() + idx, mapInfo);

/*
    printf("\n\nMAPPINGS\n");
    for (auto it = mMemoryMappings.begin(); it != mMemoryMappings.end(); ++it)
    {
      printf("%lld - %lld : %s\n",(Int64)(*it)->memoryPtr,(Int64)(*it)->memoryPtr+(*it)->allocatedSize,(*it)->filename.c_str());
    }
    printf("\n");
*/
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Returns the index of the mapping whose memory pointer is closest to the given address. */

int MemoryMapper::getClosestIndex(char *address)
{
  FUNCTION_TRACE
  try
  {
    int length = mMemoryMappings.size();
    if (length == 0)
      return 0;

    int low = 0;
    int high = C_INT(length) - 1;
    int mid = 0;

    while (low <= high)
    {
      mid = (low + high) / 2;
      int res = ptr_compare(mMemoryMappings[mid]->memoryPtr,address);

      if (res == 0)
      {
        while (mid > 0  &&  ptr_compare(mMemoryMappings[mid-1]->memoryPtr,address) == 0)
          mid--;

        return mid;
      }

      if (res < 0)
        low = mid + 1;
      else
        high = mid - 1;
    }

    if (mid >= 0  &&  mid < length)
    {
      if (ptr_compare(mMemoryMappings[mid]->memoryPtr,address) < 0)
      {
        while (mid < length  &&   ptr_compare(mMemoryMappings[mid]->memoryPtr,address) < 0)
          mid++;

        return mid-1;
      }
      while (mid > 0  &&  ptr_compare(mMemoryMappings[mid]->memoryPtr,address) > 0)
        mid--;

      return mid;
    }
    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Returns true when the userfaultfd-based memory mapper is enabled. */

bool MemoryMapper::isEnabled() const
{
  return mEnabled;
}




/*! \brief Returns true when page prefetching/premapping is enabled. */

bool MemoryMapper::isPremapEnabled() const
{
  if (mEnabled)
    return mPremapEnabled;

  return false;
}




/*! \brief Sets the maximum number of page-fault processing threads. */

void MemoryMapper::setMaxProcessingThreads(uint maxThreads)
{
  mMaxProcessingThreads = maxThreads;
}




/*! \brief Sets the maximum number of buffered userfault messages. */

void MemoryMapper::setMaxMessages(uint maxMessages)
{
  mMaxMessages = maxMessages;
}




/*! \brief Sets the size of the in-memory page cache used for prefetched data. */

void MemoryMapper::setPageCacheSize(std::size_t pageCacheSize)
{
  mPageCacheSize = pageCacheSize;
}





/*! \brief Sets the maximum number of open file handles used by the filesystem fetcher. */

void MemoryMapper::setFileHandleLimit(std::size_t fileHandleLimit)
{
  mFileHandleLimit = fileHandleLimit;
}




/*! \brief Enables or disables page prefetching/premapping. */

void MemoryMapper::setPremapEnabled(bool enabled)
{
  mPremapEnabled = enabled;
}




/*! \brief Registers authentication credentials for a remote server on all data fetchers. */

void MemoryMapper::addAccessInfo(const char *server,uint authenticationMethod,const char *username,const char *password)
{
  FUNCTION_TRACE
  try
  {
    for (auto& mDataFetcher : mDataFetchers)
    {
      (mDataFetcher.second)->addAccessInfo(server,authenticationMethod,username,password);
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Sets the path to the file containing remote-server access credentials. */

void MemoryMapper::setAccessFile(const char *filename)
{
  FUNCTION_TRACE
  try
  {
    mAccessFile = filename;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Enables the userfaultfd memory mapper and starts background fault-handling threads. */

void MemoryMapper::setEnabled(bool enabled)
{
  FUNCTION_TRACE
  try
  {
    if (enabled)
    {
      struct utsname systemInfo{};
      if (uname(&systemInfo) != 0)
      {
        std::cout << "### WARNING: MemoryMapper::setEnabled(): Error getting system information\n";
        return;
      }

      if (systemInfo.release[0] < '4' &&  systemInfo.release[1] == '.')
      {
        std::cout << "### WARNING: MemoryMapper::setEnabled(): Cannot enable user fault based memory mapping\n";
        return;
      }
    }


    if (enabled  &&  mUffd < 0)
    {
      curl_global_init(CURL_GLOBAL_ALL);

      // ### Initializing the service

      mMessage = new uffd_msg[mMaxMessages];
      for (uint t=0; t<mMaxMessages; t++)
        mMessage[t].event = 0;

      mFaultProcessingThread = new pthread_t[mMaxProcessingThreads];

      auto *fs = new DataFetcher_filesys();
      fs->setFileHandleLimit(mFileHandleLimit);
      DataFetcher_sptr df_filesys(fs);
      DataFetcher_sptr df_network(new DataFetcher_network());

      if (!mAccessFile.empty())
        df_network->setAccessFile(mAccessFile.c_str());

      mDataFetchers.insert(std::pair<uint,DataFetcher_sptr>(DataFetcher::ServerType::Unknown,df_filesys));   // Unknown protocol
      mDataFetchers.insert(std::pair<uint,DataFetcher_sptr>(DataFetcher::ServerType::Filesys,df_filesys));   // Fileys
      mDataFetchers.insert(std::pair<uint,DataFetcher_sptr>(DataFetcher::ServerType::S3,df_network));        // S3
      mDataFetchers.insert(std::pair<uint,DataFetcher_sptr>(DataFetcher::ServerType::THREDDS,df_network));   // THREDDS
      mDataFetchers.insert(std::pair<uint,DataFetcher_sptr>(DataFetcher::ServerType::HTTPD,df_network));     // HTTPD

      mPageSize = sysconf(_SC_PAGE_SIZE);
      // Kernels 5.11 and newer refuse userfaultfd from an unprivileged process unless
      // vm.unprivileged_userfaultfd=1 (the default is 0, for example on RHEL9) or the
      // descriptor only handles faults from user mode. The grid data is read in user space,
      // so the user mode flag is enough. Older kernels (RHEL8) do not know the flag and
      // reject it with EINVAL, but they do not restrict userfaultfd either.
      mUffd = syscall(__NR_userfaultfd, O_CLOEXEC | O_NONBLOCK | UFFD_USER_MODE_ONLY);
      if (mUffd == -1 && errno == EINVAL)
        mUffd = syscall(__NR_userfaultfd, O_CLOEXEC | O_NONBLOCK);

      if (mUffd == -1)
      {
        printf("### WARNING: Cannot initialize UserFault signal based memory mapping!\n"
          "  ** File   : %s (%d)\n  ** Method : %s\n  ** Error  : %s\n",
          BCP, strerror(errno));
        return;
      }

      struct uffdio_api uffdio_api{};
      uffdio_api.api = UFFD_API;
      uffdio_api.features = 0;

      if (ioctl(mUffd, UFFDIO_API, &uffdio_api) == -1)
      {
        printf("### WARNING: Cannot initialize UserFault signal based memory mapping (ioctl-UFFDIO_API)!\n"
          "  ** File   : %s (%d)\n  ** Method : %s\n  ** Error  : %s\n",
          BCP, strerror(errno));
        return;
      }

      mPageCacheIndex = new Int64[mPageCacheSize];
      mPageCache = new char*[mPageCacheSize];
      for (uint t=0; t<mPageCacheSize; t++)
      {
        mPageCache[t] = new char[mPageSize];
        mPageCacheIndex[t] = -1;
      }

      mEnabled = enabled;
      startFaultHandler();
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Throws a descriptive error for a network file that has no local copy.

    Called when the old memory mapper cannot find the file locally. A server may read a file
    that is registered with a network protocol through a local mount of the same path (with
    the memory mapper disabled), so only a missing local copy is an error. Without this
    error a network file would be reported just as missing, which hides the real reason:
    reading it over the network requires the userfaultfd memory mapper. */

void MemoryMapper::checkLocalFile(uint protocol,const std::string& server,const std::string& filename)
{
  if (protocol == MapInfo::Protocol::None)
    return;

  Fmi::Exception exception(BCP,"A network grid file has no local copy, and reading it over the network requires the userfaultfd memory mapper, which is not enabled!");
  exception.addParameter("Server",server);
  exception.addParameter("Filename",filename);
  throw exception;
}




/*! \brief Memory-maps the file described by the given MapInfo, using userfaultfd when enabled. */

void MemoryMapper::map(const MapInfo_sptr& info)
{
  FUNCTION_TRACE
  try
  {
    AutoWriteLock lock(&mModificationLock);

    info->mappingTime = time(nullptr);

    if (!mEnabled)
    {
      // We should use the old memory mapper, which can map only local files. A network
      // file may also be available through a local mount of the same path.

      struct stat buf{};
      if (stat(info->filename.c_str(), &buf) == 0)
      {
        info->fileSize = (std::size_t)buf.st_size;
      }
      else
      {
        checkLocalFile(info->protocol,info->server,info->filename);
        Fmi::Exception exception(BCP,"The file does not exist!");
        exception.addParameter("Filename",info->filename);
        throw exception;
      }

      if (info->fileSize == 0)
      {
        Fmi::Exception exception(BCP,"The file size is zero!");
        exception.addParameter("Filename",info->filename);
        throw exception;
      }

      // Sometimes MappedFile fails even though stat has already succeeded
      try
      {
        MappedFileParams params(info->filename);
        params.flags = boost::iostreams::mapped_file::readonly;
        params.length = info->fileSize;
        info->mappedFile.reset(new MappedFile(params));
        //mFileModificationTime = getFileModificationTime(mFileName.c_str());
        __atomic_store_n(&info->memoryPtr,const_cast<char*>(info->mappedFile->const_data()),__ATOMIC_RELEASE);

        // Fmi::MappedFile already applies MADV_DONTDUMP to the whole mapping, so the mapped
        // grid file is kept out of core dumps without a separate madvise() call here.

        return;
      }
      catch(...)
      {
        Fmi::Exception exception(BCP, "Boost MappedFile call failed", nullptr);
        exception.addParameter("Permissions", permission_string(buf.st_mode));
        exception.addParameter("Filesize", std::to_string(buf.st_size));
        throw exception;
      }
       
    }

    info->allocatedSize = (((info->fileSize + 100)/ mPageSize) + 1) * mPageSize;
    char* ptr = (char*)mmap(nullptr, info->allocatedSize, PROT_READ, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);

    if (ptr == MAP_FAILED)
    {
      Fmi::Exception exception(BCP,"mmap failed");
      exception.addParameter("allocatedSize",std::to_string(info->allocatedSize));
      exception.addParameter("filename",info->filename);
      exception.addParameter("fileSize",std::to_string(info->fileSize));
      exception.addParameter("error",std::strerror(errno));
      throw exception;
    }

    __atomic_store_n(&info->memoryPtr,ptr,__ATOMIC_RELEASE);

    // printf("Add %ld %s %lld - %lld  %ld\n",info.fileSize,info.filename.c_str(),(Int64)info.memoryPtr,(Int64)info.memoryPtr+info.allocatedSize,info.allocatedSize);

    addMapInfo(info);
    //mMemoryMappings.insert(std::pair<char*,MapInfo>(info.memoryPtr,info));

    struct uffdio_register uffdio_register{};
    uffdio_register.range.start = (unsigned long)info->memoryPtr;
    uffdio_register.range.len = info->allocatedSize;
    uffdio_register.mode = UFFDIO_REGISTER_MODE_MISSING;

    if (ioctl(mUffd, UFFDIO_REGISTER, &uffdio_register) == -1)
      throw Fmi::Exception(BCP,"ioctl-UFFDIO_REGISTER");

  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Releases the memory mapping described by the given MapInfo. */

void MemoryMapper::unmap(const MapInfo_sptr& info)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
    {
      if (info->mappedFile)
        info->mappedFile->close();

      return;
    }

    if (info->memoryPtr != nullptr)
    {
      {
        AutoWriteLock lock(&mModificationLock);
        int index = getClosestIndex(info->memoryPtr);
        if (mMemoryMappings[index]->memoryPtr == info->memoryPtr)
        {
          //printf("DELETE MEMORY MAP %s\n",info.filename.c_str());
          //delete mMemoryMappings[index];
          mMemoryMappings.erase(mMemoryMappings.begin() + index);
        }
      }

      struct uffdio_register uffdio_register{};
      uffdio_register.range.start = (unsigned long)info->memoryPtr;
      uffdio_register.range.len = info->allocatedSize;
      uffdio_register.mode = UFFDIO_REGISTER_MODE_MISSING;

      ioctl(mUffd, UFFDIO_UNREGISTER, &uffdio_register);

      munmap(info->memoryPtr,info->allocatedSize);
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Returns the MapInfo whose mapping starts at the given memory address, or nullptr. */

MapInfo_sptr MemoryMapper::getMapInfo(char *address)
{
  FUNCTION_TRACE
  try
  {
    AutoReadLock lock(&mModificationLock);

    std::size_t index = getClosestIndex(address);
    if (index >= mMemoryMappings.size())
      return nullptr;

    MapInfo_sptr info = mMemoryMappings[index];
    if (!info || info->memoryPtr != address)
      return nullptr;

    return info;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




namespace
{
Int64 premapCnt = 0;
}  // namespace


/*! \brief Prefetches and caches the pages covering the given address range. */

void MemoryMapper::premap(char *startAddress,char *endAddress)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
      return;

    {
      AutoWriteLock writeLock(&mPageCacheModificationLock);
      if (mPremapRequests.find(startAddress) == mPremapRequests.end())
        mPremapRequests.insert(std::pair<char*,char*>(startAddress,endAddress));
      else
        return;
    }

    //printf("PREMAP REQUESTED\n");
    MapInfo_sptr info;
    int index = 0;
    {
      AutoReadLock lock(&mModificationLock);

      index = getClosestIndex(startAddress);
      if (index < (int)mMemoryMappings.size())
        info = mMemoryMappings[index];
    }

    if (!info || info->memoryPtr > startAddress ||  startAddress > (info->memoryPtr+info->allocatedSize) ||  info->protocol <= 1)
      return;

    Int64 pageIndex = (Int64)startAddress / mPageSize;
    Int64 endPageIndex = (Int64)endAddress / mPageSize;

    Int64 address = pageIndex * mPageSize;

    Int64 fp = address - (Int64)info->memoryPtr;

    Int64 pages = endPageIndex - pageIndex + 1;

    Int64 dataSize = pages*mPageSize;
    char *data = new char[dataSize];
    uint p = 0;

    /*int n =*/ getData(info,fp,dataSize,data);

    {
      AutoWriteLock writeLock(&mPageCacheModificationLock);
      for (uint t=0; t<pages; t++)
      {
        uint idx = mPageCacheCounter % mPageCacheSize;
        //printf("PREMAP %lld : %lld\n",pageIndex,mPageCacheCounter);
        memcpy(mPageCache[idx],data+p,mPageSize);
        mPageCacheIndex[idx] = pageIndex;

        mPageCacheIndexList.insert(std::pair<Int64,uint>(pageIndex,idx));
        p = p + mPageSize;
        mPageCacheCounter++;
        pageIndex++;
      }

      
        delete [] data;
    }


    // Pointing addresses so that kernel loads cached memory pages into the memory from the cache.

    //uint c = 0;
    char *addr = startAddress;
    while (addr < endAddress)
    {
      premapCnt += addr[0];
      addr += mPageSize;
      /*
      c++;
      if ((c % 10) == 0)  // Let's give some time to other threads to send their mapping requests.
      {
        //printf("SLEEP %u\n",c);
        time_usleep(0,1000);
      }
      */
    }

    {
      AutoWriteLock writeLock(&mPageCacheModificationLock);
      if (mPageCacheIndexList.size() > mPageCacheSize)
      {
        //printf("*** PAGE CACHE CLEAR START %ld %ld\n",mPageCacheIndexList.size(),mPageCacheSize);
        mPageCacheIndexList.clear();
        mPremapRequests.clear();
        for (std::size_t t=0; t<mPageCacheSize; t++)
        {
          if (mPageCacheIndex[t] >= 0)
            mPageCacheIndexList.insert(std::pair<Int64,uint>(mPageCacheIndex[t],t));
        }
        //printf("*** PAGE CACHE CLEAR END %ld %ld\n",mPageCacheIndexList.size(),mPageCacheSize);
      }
    }

  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Spawns the fault-handler and fault-processing background threads. */

void MemoryMapper::startFaultHandler()
{
  try
  {
    if (!mEnabled)
      throw Fmi::Exception(BCP,"MemoryMapper is disabled!");

    pthread_create(&mFaultHandlerThread, nullptr, fault_handler_thread,this);

    for (uint t=0; t<mMaxProcessingThreads; t++)
      pthread_create(&mFaultProcessingThread[t], nullptr, fault_processing_thread,this);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Signals the fault-handler threads to stop and waits for them to exit. */

void MemoryMapper::stopFaultHandler()
{
  try
  {
    if (!mEnabled)
      return;

    mStopRequired = true;

    while (mThreadsRunning)
      time_usleep(0,100);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Returns the file size queried from the appropriate data fetcher for the server type. */

Int64 MemoryMapper::getFileSize(uint serverType,uint protocol,const char *server,const char *filename)
{
  FUNCTION_TRACE
  try
  {
    if (!mEnabled)
    {
      // We should use the old memory mapper, which can map only local files. A network
      // file may also be available through a local mount of the same path.

      struct stat buf{};
      if (stat(filename, &buf) == 0)
        return (Int64)buf.st_size;

      checkLocalFile(protocol,server,filename);
      return -1;
    }

    auto it = mDataFetchers.find(serverType);
    if (it != mDataFetchers.end())
      return it->second->getFileSize(serverType,protocol,server,filename);

    return -1;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Fetches a block of data from the page cache or the underlying data fetcher. */

int MemoryMapper::getData(const MapInfo_sptr& info,std::size_t filePosition,int dataSize,char *dataPtr)
{
  try
  {
    if (dataSize == mPageSize)
    {
      Int64 address = (Int64)info->memoryPtr + filePosition;
      Int64 pageIndex = address / mPageSize;

      AutoReadLock readLock(&mPageCacheModificationLock);

      auto it = mPageCacheIndexList.find(pageIndex);
      if (it != mPageCacheIndexList.end())
      {
        uint idx = it->second;
        if (mPageCacheIndex[idx] == it->first)
        {
          memcpy(dataPtr,mPageCache[idx],mPageSize);
          //printf("-- Load from precache %lld %u\n",pageIndex,idx);

          mPageCacheIndex[idx] = -1;
          mPageCacheFreedCounter++;
          return mPageSize;
        }
      }
      else
      {
        //printf("-- Fail to load from precache %lld\n",pageIndex);
      }
    }

    auto it = mDataFetchers.find(info->serverType);
    if (it != mDataFetchers.end())
    {
      for (uint t=0; t<5; t++)
      {
        int n = it->second->getData(info->serverType,info->protocol,info->server.c_str(),info->filename.c_str(),filePosition,dataSize,dataPtr);
        if (n == dataSize || (filePosition + n) >= info->fileSize)
          return dataSize;

        // It seems that we did not get the requested data. Let's try again.
        time_usleep(0,500000);
      }
    }

    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Takes the next unprocessed fault message for the current thread and returns its index, or -1 if there is none. */

int MemoryMapper::takeNextMessage(Int64& currentCounter,int ownerId)
{
  try
  {
    int idx = -1;
    Int64 len = 0;
    {
      AutoThreadLock tlock(&mThreadLock);
      len = mMessageReadCount.load() - mMessageProcessCount.load();
      if (len > 0  &&  currentCounter < mMessageProcessCount)
      {
        idx = mMessageProcessCount % mMaxMessages;
        currentCounter = mMessageProcessCount;
        if (idx >= 0  &&  mMessage[idx].event == UFFD_EVENT_PAGEFAULT)
          mMessage[idx].event = ownerId;  // This indicates that the current thread has taken
                                          // this message for processing.
        mMessageProcessCount++;
      }
    }
    return idx;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Fetches the data page of the given fault message and copies it into the faulting region. */

void MemoryMapper::processFaultMessage(int idx,char *page,uint& errorCounter)
{
  try
  {
    struct uffdio_copy uffdio_copy{};

    AutoReadLock lock(&mModificationLock);

    auto *address = (char*)mMessage[idx].arg.pagefault.address;  // NOLINT(cppcoreguidelines-pro-type-union-access): kernel uffd_msg API

    std::size_t index = getClosestIndex(address);

    MapInfo_sptr info;
    if (index < mMemoryMappings.size())
      info = mMemoryMappings[index];

    if (info  &&  info->memoryPtr <= address  &&  (info->memoryPtr + info->allocatedSize) > address)
    {
      //printf("FOUND %lld => %lld (%s)\n",(Int64)address,(Int64)info->memoryPtr,info->filename.c_str());

      UInt64 fp = (Int64)address - (Int64)info->memoryPtr;
      try
      {
        int n = 0;

        if (!info->mappingError)
          n = getData(info,fp,mPageSize,page);

        if (n == 0)
        {
          //printf("***** ZERO DATA RETURNED\n");
          memset(page,0,mPageSize);
          info->mappingError = true;
          errorCounter++;
          if (errorCounter == 1)
            printf("#### WARNING: Memory mapper got no data!\n");
        }
        //else
        //  info->mappingError = false;
      }
      catch (...)
      {
        Fmi::Exception exception(BCP,"Cannot fetch memory page!",nullptr);
        exception.printError();
        memset(page,0,mPageSize);
        info->mappingError = true;
      }
    }
    else
    {
      // The closest mapping does not contain the address, so it must not be marked as failed
      memset(page,0,mPageSize);
      errorCounter++;
      if (errorCounter == 1)
        printf("#### WARNING: Memory mapping not found %ld\n",(Int64)mMessageProcessCount);
    }

    uffdio_copy.src = (unsigned long)page;
    uffdio_copy.dst = (unsigned long)address & ~(mPageSize - 1);
    uffdio_copy.len = mPageSize;
    uffdio_copy.mode = 0;
    uffdio_copy.copy = 0;

    if (ioctl(mUffd, UFFDIO_COPY, &uffdio_copy) == -1  &&  errno != 17)
    {
      Fmi::Exception exception(BCP,"ioctl-UFFDIO_COPY!");
      exception.addParameter("errno",std::to_string(errno));
      throw exception;
    }

    mMessage[idx].event = 0;  // This indicates that the message slot is now free to re-use.
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Sleeps while waiting for new fault messages. */

void MemoryMapper::waitForFaultMessages(uint sleepCount,uint threadId)
{
  try
  {
    if (sleepCount < 100  &&  mMessageReadCount.load() > 0)
    {
      time_usleep(0,500000);
    }
    else
    {
      if (threadId < 5)
        time_usleep(0,10000000);
      else
        time_usleep(0,50000000);
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Polls userfaultfd and reads the next page-fault message into the given message slot. */

void MemoryMapper::readFaultMessage(Int64 idx)
{
  try
  {
    struct pollfd pollfd{};
    pollfd.fd = mUffd;
    pollfd.events = POLLIN;
    int nready = poll(&pollfd, 1, 1000);
    if (nready == -1)
      throw Fmi::Exception(BCP,"Poll error!");

    if (nready > 0)
    {
      ssize_t nread = read(mUffd, &mMessage[idx], sizeof(uffd_msg));
      if (nread == 0)
        throw Fmi::Exception(BCP,"EOF on userfaultfd!");

      if (nread == -1)
        throw Fmi::Exception(BCP,"Read error!");

      if (mMessage[idx].event != UFFD_EVENT_PAGEFAULT)
        throw Fmi::Exception(BCP,"Unexpected event on userfaultfd!");

      AutoThreadLock tlock(&mThreadLock);

      // Several threads might request the same memory page at the same time. So
      // we should check that we are not ready handling the same page request.

      /*
      bool found = false;
      auto address = mMessage[idx].arg.pagefault.address;  // NOLINT(cppcoreguidelines-pro-type-union-access): kernel uffd_msg API
      for (auto t = (Int64)mMessageProcessCount; t<(Int64)mMessageReadCount.load()  &&  !found; t++)
      {
        auto i = t % mMaxMessages;
        if (mMessage[i].arg.pagefault.address == address)  // NOLINT(cppcoreguidelines-pro-type-union-access): kernel uffd_msg API
          found = true;
      }
      if (!found)
      */
        mMessageReadCount++;
      //else
      //  printf("-------------- PAGE ALREADY IN THE MAPPING LIST\n");
      //printf("READ %lld  %lld\n",(Int64)mMessageReadCount,(Int64)mMessageProcessCount);
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Worker thread loop that resolves userfaultfd page faults by copying data pages. */

void MemoryMapper::faultProcessingThread()
{
  try
  {
    if (!mEnabled)
      throw Fmi::Exception(BCP,"MemoryMapper is disabled!");

    uint errorCounter = 0;

    uint threadId = mThreadsRunning;
    mThreadsRunning++;

    /* Create a page that will be copied into the faulting region. */

    char *page = (char*)mmap(nullptr, mPageSize, PROT_READ | PROT_WRITE,MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (page == MAP_FAILED)
      throw Fmi::Exception(BCP,"Memory map creation failed!");

    /* Loop, handling incoming events on the userfaultfd file descriptor. */

    uint sleepCount = 0;
    Int64 currentCounter = -1;
    int ownerId = threadId + 100;  // UFFD_EVENT_PAGEFAULT = 0x12
    while (!mStopRequired)
    {
      try
      {
        int idx = takeNextMessage(currentCounter,ownerId);

        // Resetting error counter after 10000 processed messages.
        if ((mMessageProcessCount % 10000) == 0)
          errorCounter = 0;

        if (idx >= 0  &&  mMessage[idx].event == ownerId)
        {
          processFaultMessage(idx,page,errorCounter);
          sleepCount = 0;
        }
        else
        {
          sleepCount++;
          waitForFaultMessages(sleepCount,threadId);
        }
      }
      catch (...)
      {
        Fmi::Exception exception(BCP,"Operation failed!",nullptr);
        exception.printError();
      }
    }
    mThreadsRunning--;
    //std::cout << "THREADS RUNNING " << mThreadsRunning << "\n";
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Reader thread loop that polls userfaultfd and queues page-fault messages for processing. */

void MemoryMapper::faultHandlerThread()
{
  try
  {
    if (!mEnabled)
      throw Fmi::Exception(BCP,"MemoryMapper is disabled!");

    mThreadsRunning++;

    /* Create a page that will be copied into the faulting region. */

    char *page = (char*)mmap(nullptr, mPageSize, PROT_READ | PROT_WRITE,MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (page == MAP_FAILED)
      throw Fmi::Exception(BCP,"Memory map creation failed!");

    /* Loop, handling incoming events on the userfaultfd file descriptor. */

    while (!mStopRequired)
    {
      try
      {
        auto len = mMessageReadCount.load() - mMessageProcessCount.load();

        if (len < mMaxMessages)
        {
          auto idx = mMessageReadCount.load() % mMaxMessages;

          if (mMessage[idx].event == 0)
          {
            readFaultMessage(idx);
          }
          else
          {
            // The current message struct is in use. Let's try the next.
            mMessageReadCount++;
          }
        }
        else
        {
          time_usleep(0,100);
        }
      }
      catch (...)
      {
        Fmi::Exception exception(BCP,"Operation failed!",nullptr);
        // exception.printError();
      }
    }
    mThreadsRunning--;
    //std::cout << "THREADS RUNNING " << mThreadsRunning << "\n";
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Adds the mapper's current runtime state as attributes under the given parent node. */

void MemoryMapper::getStateAttributes(const std::shared_ptr<T::AttributeNode>& parent)
{
  FUNCTION_TRACE
  try
  {
    const char *bs[] = {"False","True"};

    parent->addAttribute("Enabled",bs[(int)mEnabled]);
    if (mEnabled)
    {
      parent->addAttribute("Premap",bs[mPremapEnabled]);
      parent->addAttribute("Max threads",mMaxProcessingThreads);
      parent->addAttribute("Map requests received",mMessageReadCount.load());
      parent->addAttribute("Map requests processed",mMessageProcessCount.load());
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




}  // namespace SmartMet
