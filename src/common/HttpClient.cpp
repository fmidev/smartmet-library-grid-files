#include "HttpClient.h"
#include <macgyver/Exception.h>
#include <cstdio>
#include <string>
#include "ShowFunction.h"
#include "Client.h"
#include <fmt/format.h>

#define FUNCTION_TRACE FUNCTION_TRACE_OFF

namespace SmartMet
{


/*! \brief Default constructor that initializes the underlying curl handle. */

HttpClient::HttpClient()
{
  FUNCTION_TRACE
  try
  {
    mActive = false;
    curl = curl_easy_init();
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Destructor that releases the underlying curl handle. */

HttpClient::~HttpClient()
{
  FUNCTION_TRACE
  if (curl != nullptr)
    curl_easy_cleanup(curl);
}





/*! \brief Fetches HTTP response headers for the given URL via curl. */

int HttpClient::getHeaderData(const char *server,const char *filename,int dataSize,char *dataPtr)
{
  FUNCTION_TRACE
  try
  {
    if (!curl)
      return 0;

    // printf("*** SEND REQUEST %s  : %ld : %d\n",info.filename.c_str(),filePosition,dataSize);
    Response response{};
    response.data = dataPtr;
    response.maxSize = dataSize;
    response.dataSize = 0;

    const std::string url = std::string("http://") + server + filename;
    //printf("URL [%s]\n",url);

    curl_easy_setopt(curl, CURLOPT_URL,url.c_str());
    curl_easy_setopt(curl, CURLOPT_PROXY,"");
    curl_easy_setopt(curl, CURLOPT_HTTPGET, 1L);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION,curl_responseProcessing);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(curl, CURLOPT_HEADER, 1L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0);
    curl_easy_setopt(curl, CURLOPT_NOBODY, 1L);

    if (mDebugEnabled)
    {
      curl_easy_setopt(curl, CURLOPT_DEBUGFUNCTION, curl_trace);
      curl_easy_setopt(curl, CURLOPT_VERBOSE, 1L);
    }

    struct curl_slist *headerList = nullptr;
    headerList = curl_slist_append(headerList, "Range: bytes=0-0");

    headerList = addAuthenticationHeaders(server,filename,headerList);
    if (headerList)
      curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headerList);

    CURLcode res = curl_easy_perform(curl);
    if (res != CURLE_OK)
      fprintf(stderr, "curl_easy_perform() failed: %s\n",curl_easy_strerror(res));

    if (headerList)
      curl_slist_free_all(headerList);

    // An error status (404, 500, ...) is a read error, not the headers of the file

    long status = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
    if (status >= 400)
      response.dataSize = 0;

    response.data[response.dataSize] = '\0';
    //printf("%s\n",response.data);

    return response.dataSize;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Fetches a byte range from a remote HTTP URL via curl. */

int HttpClient::getData(const char *server,const char *filename,std::size_t filePosition,int dataSize,char *dataPtr)
{
  FUNCTION_TRACE
  try
  {
    if (!curl)
      return 0;

    // printf("*** SEND REQUEST %s  : %ld : %d\n",info.filename.c_str(),filePosition,dataSize);

    Response response{};
    response.data = dataPtr;
    response.maxSize = dataSize;
    response.dataSize = 0;

    const std::string url = std::string("http://") + server + filename;
    //printf("URL [%s]\n",url);

    curl_easy_setopt(curl, CURLOPT_URL,url.c_str());
    curl_easy_setopt(curl, CURLOPT_PROXY,"");
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_HTTPGET, 1L);
    curl_easy_setopt(curl, CURLOPT_HEADER, 0L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION,curl_responseProcessing);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);

    if (mDebugEnabled)
    {
      curl_easy_setopt(curl, CURLOPT_DEBUGFUNCTION, curl_trace);
      curl_easy_setopt(curl, CURLOPT_VERBOSE, 1L);
    }

    struct curl_slist *headerList = nullptr;

    if ((int)filePosition != dataSize)
    {
      std::string tmp = fmt::format("Range: bytes={:d}-{:d}",filePosition,filePosition+dataSize-1);
      headerList = curl_slist_append(headerList, tmp.c_str());
    }

    headerList = addAuthenticationHeaders(server,filename,headerList);
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headerList);

    CURLcode res = curl_easy_perform(curl);
    if (res != CURLE_OK)
      fprintf(stderr, "curl_easy_perform() failed: %s\n",curl_easy_strerror(res));

    curl_slist_free_all(headerList);

    // An error status (404, 500, ...) is a read error: the error page is not file content

    long status = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
    if (status >= 400)
      return 0;

    return response.dataSize;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}



}

