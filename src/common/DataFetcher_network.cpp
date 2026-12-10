#include "DataFetcher_network.h"
#include <macgyver/Exception.h>
#include <macgyver/TimeParser.h>
#include <curl/curl.h>
#include <vector>
#include <cstdio>
#include <cstring>
#include <utility>
#include "AutoThreadLock.h"
#include "HttpClient.h"
#include "HttpsClient.h"
#include "GeneralFunctions.h"
#include "ShowFunction.h"
#include "Client.h"
#include "DataFetcher.h"
#include "XmlElement.h"
#include <fmt/format.h>
#include <string>

#define FUNCTION_TRACE FUNCTION_TRACE_OFF


namespace SmartMet
{

/*! \brief Default constructor for DataFetcher_network. */

DataFetcher_network::DataFetcher_network()
{
  FUNCTION_TRACE
  try
  {
    mDebugEnabled = false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Destructor that releases all pooled network clients. */

DataFetcher_network::~DataFetcher_network()
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);
    for (auto& mClient : mClients)
    {
      for (auto con = mClient.second.begin(); con != mClient.second.end(); ++con)
      {
        delete (*con);
      }
    }
  }
  catch (...)
  {
    Fmi::Exception exception(BCP,"Destructor failed",nullptr);
    exception.printError();
  }
}





/*! \brief Creates a new client instance for the given protocol. */

Client* DataFetcher_network::newClient(uint protocol)
{
  FUNCTION_TRACE
  try
  {
    switch (protocol)
    {
      case Protocol::HTTP:
        return new HttpClient();

      case Protocol::HTTPS:
        return new HttpsClient();
      default:
        break;
    }
    return new HttpClient();
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Cannot get a connection!",nullptr);
  }
}




/*! \brief Returns an available pooled client for the given server, creating one if needed. */

Client* DataFetcher_network::getClient(const char *serverAddress,uint serverType,uint protocol)
{
  FUNCTION_TRACE
  try
  {
    AutoThreadLock lock(&mThreadLock);

    std::string key = std::string(serverAddress) + ":" + std::to_string(serverType) + ":" + std::to_string(protocol);

    auto convec = mClients.find(key);
    if (convec != mClients.end())
    {
      //printf("Connections %ld:%ld\n",mClients.size(),convec->second.size());

      for (auto& it : convec->second)
      {
        if (!it->isActive())
        {
          it->setActive(true);
          it->setDebugEnabled(mDebugEnabled);
          return it;
        }
      }

      if (convec->second.size() >= 100)
        return nullptr;

      Client *conn = newClient(protocol);
      conn->setActive(true);
      conn->setDebugEnabled(mDebugEnabled);
      AccessInfo *accessInfo = getAccessInfo(serverAddress);
      if (accessInfo)
        conn->setAuthentication(accessInfo->authenticationMethod,accessInfo->username.c_str(),accessInfo->password.c_str());
      //else
      //  printf("NO AUTH %s\n",serverAddress);

      convec->second.push_back(conn);
      //printf("Connections %ld:%ld\n",mClients.size(),convec->second.size());
      return conn;
    }
    Client_ptr_vec vec;
    Client *conn = newClient(protocol);
    AccessInfo *accessInfo = getAccessInfo(serverAddress);
    if (accessInfo)
      conn->setAuthentication(accessInfo->authenticationMethod,accessInfo->username.c_str(),accessInfo->password.c_str());
    //else
    //  printf("NO AUTH %s\n",serverAddress);
    conn->setActive(true);
    conn->setDebugEnabled(mDebugEnabled);
    vec.push_back(conn);
    mClients.insert(std::pair<std::string,Client_ptr_vec>(key,vec));
    return conn;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Cannot get a connection!",nullptr);
  }
}





/*! \brief Fetches a byte range from a remote file via a pooled client. */

int DataFetcher_network::getData(uint serverType,uint protocol,const char *server,const char *filename,std::size_t filePosition,int dataSize,char *dataPtr)
{
  FUNCTION_TRACE
  try
  {
    Client *client = nullptr;
    uint cnt = 0;
    while (!client)
    {
      client = getClient(server,serverType,protocol);
      if (!client)
      {
        cnt++;
        if (cnt == 1000)
          return 0;

        time_usleep(0,1000);
      }
    }

    if (client)
    {
      auto res = client->getData(server,filename,filePosition,dataSize,dataPtr);
      client->setActive(false);
      return res;
    }
    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Cannot get data!",nullptr);
  }
}




namespace
{
/*! \brief Reads the file record from the S3 Contents element. */

void readS3Contents(const XmlElement& contents,uint protocol,const char *server,const std::string& name,bool truncated,std::string& lastKey,DataFetcher::FileRec& rec)
{
  rec.serverType = DataFetcher::ServerType::S3;
  rec.protocol = protocol;
  rec.server = server;
  for (auto& c : contents.elementList)
  {
    if (strcasecmp(c->tag.c_str(), "Key") == 0)
    {
      if (truncated)
        lastKey = c->value;

      rec.filename = "/" + name + "/" + c->value;
    }
    else
    if (strcasecmp(c->tag.c_str(), "LastModified") == 0)
    {
      auto tt = Fmi::TimeParser::parse(c->value);
      rec.lastModified = toTimeT(tt);
    }
    else
    if (strcasecmp(c->tag.c_str(), "Size") == 0)
    {
      rec.size = toInt64(c->value.c_str());
    }
  }
}



/*! \brief Reads the file records from the S3 ListBucketResult element. */

void readS3ListBucketResult(const XmlElement& result,uint protocol,const char *server,const std::vector<std::string> &filePatterns,std::vector<DataFetcher::FileRec>& fileList,std::string& lastKey,bool& truncated)
{
  std::string name;
  for (auto b = result.elementList.begin(); b != result.elementList.end(); ++b)
  {
    if (strcasecmp((*b)->tag.c_str(), "IsTruncated") == 0)
    {
      if (strcasecmp((*b)->value.c_str(),"true") == 0)
        truncated = true;
    }
    if (strcasecmp((*b)->tag.c_str(), "Name") == 0)
    {
      name = (*b)->value;
    }
    else
    if (strcasecmp((*b)->tag.c_str(), "Contents") == 0)
    {
      DataFetcher::FileRec rec;
      readS3Contents(**b,protocol,server,name,truncated,lastKey,rec);

      if (filePatterns.empty() || patternMatch(rec.filename.c_str(),filePatterns))
        fileList.push_back(rec);
    }
  }
}
}  // namespace





/*! \brief Parses an S3 ListBucketResult XML element into a list of file records. */

bool DataFetcher_network::getFileList(uint protocol,const char *server,const XmlElement& rootElement,const std::vector<std::string> &filePatterns,std::vector<FileRec>& fileList,std::string& lastKey)
{
  FUNCTION_TRACE
  try
  {
    bool truncated = false;
    for (const auto& a : rootElement.elementList)
    {
      if (strcasecmp(a->tag.c_str(), "ListBucketResult") == 0)
      {
        readS3ListBucketResult(*a,protocol,server,filePatterns,fileList,lastKey,truncated);
      }
    }
    return truncated;
  }
  catch (Fmi::Exception&)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}



/*! \brief Dispatches the file listing call based on the server type. */

void DataFetcher_network::getFileList(uint serverType,uint protocol,const char *server,const char *dir,std::vector<std::string> &filePatterns,std::vector<FileRec>& fileList)
{
  FUNCTION_TRACE
  try
  {
    switch (serverType)
    {
      case ServerType::Unknown:
        return;

      case ServerType::Filesys:
        return;

      case ServerType::S3:
        getFileList_S3(protocol,server,dir,filePatterns,fileList);
        return;

      case ServerType::THREDDS:
        return;

      case ServerType::HTTPD:
        return;
      default:
        break;
    }
  }
  catch (Fmi::Exception&)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}



/*! \brief Lists files in an S3 bucket directory, handling pagination. */

void DataFetcher_network::getFileList_S3(uint protocol,const char *server,const char *dir,const std::vector<std::string> &filePatterns,std::vector<FileRec>& fileList)
{
  FUNCTION_TRACE
  try
  {
    int dataSize = 1000000;
    std::vector<char> dataVec(dataSize);
    char *data = dataVec.data();
    bool truncated = false;
    std::string lastKey;
    std::string fname;

    for (bool more = true; more; more = truncated)
    {
      if (truncated)
        fname = std::string(dir) + "?marker=" + lastKey;
      else
        fname = dir;

      int n = getData(ServerType::S3,protocol,server,fname.c_str(),dataSize,dataSize,data);
      //printf("READ %d\n",n);
      if (n <= 0)
        return;

      XmlElement xml;
      XmlElement::parseXml(data,n,xml);
      truncated = getFileList(protocol,server,xml,filePatterns,fileList,lastKey);
    }

  }
  catch (Fmi::Exception&)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}



/*! \brief Fetches and parses HTTP headers for a remote file. */

void DataFetcher_network::getFileHeaders(uint serverType,uint protocol,const char *server,const char *filename,std::map<std::string,std::string>& headers)
{
  FUNCTION_TRACE
  try
  {
    Client *client = nullptr;
    uint cnt = 0;
    while (!client)
    {
      client = getClient(server,serverType,protocol);
      if (!client)
      {
        cnt++;
        if (cnt == 1000)
          return;

        time_usleep(0,1000);
      }
    }

    if (client)
    {
      constexpr int dataSize = 20000;
      char data[dataSize];

      auto n = client->getHeaderData(server,filename,dataSize,data);
      client->setActive(false);
      parseHeaders(data,n,headers);
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}



/*! \brief Returns the size of a remote file by inspecting Content-Range headers. */

Int64 DataFetcher_network::getFileSize(uint serverType,uint protocol,const char *server,const char *filename)
{
  FUNCTION_TRACE
  try
  {
    std::map<std::string,std::string> headers;
    getFileHeaders(serverType,protocol,server,filename,headers);
    auto it = headers.find("CONTENT-RANGE");
    if (it != headers.end())
    {
      char *p = (char*)it->second.c_str();
      char *n = strstr(p,"/");
      if (n)
        return toInt64(n+1);
    }

    return -1;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}



}  // namespace SmartMet
