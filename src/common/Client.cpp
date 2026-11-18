#include "Client.h"
#include <macgyver/Exception.h>
#include <cstdio>
#include <cstring>
#include <ctime>
#include "GeneralFunctions.h"
#include "ShowFunction.h"
#include "Typedefs.h"
#include <fmt/format.h>
#include <string>

#define FUNCTION_TRACE FUNCTION_TRACE_OFF


namespace SmartMet
{


/*! \brief Default constructor for Client. */

Client::Client()
{
  FUNCTION_TRACE
  try
  {
    mActive = false;
    mAuthenticationMethod = 0;
    mDebugEnabled = false;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Destructor for Client. */

Client::~Client() = default;




/*! \brief Stub for fetching a range of bytes from a file; must be implemented in a subclass. */

int Client::getData(const char * /*server*/,const char * /*filename*/,std::size_t /*filePosition*/,int /*dataSize*/,char * /*dataPtr*/)
{
  throw Fmi::Exception(BCP,"Should be implemented in the child class!");
}




/*! \brief Stub for fetching file header data; must be implemented in a subclass. */

int Client::getHeaderData(const char * /*server*/,const char * /*filename*/,int /*dataSize*/,char * /*dataPtr*/)
{
  throw Fmi::Exception(BCP,"Should be implemented in the child class!");
}




/*! \brief Returns whether the client is currently active. */

bool Client::isActive()
{
  return mActive;
}




/*! \brief Sets the active state of the client. */

void Client::setActive(bool active)
{
  mActive = active;
}



/*! \brief Enables or disables debug output for the client. */

void Client::setDebugEnabled(bool enabled)
{
  mDebugEnabled = enabled;
}




/*! \brief Sets the authentication method, username, and password. */

void Client::setAuthentication(uint authenticationMethod,const char *username,const char *password)
{
  FUNCTION_TRACE
  try
  {
    mAuthenticationMethod = authenticationMethod;
    mUsername = username;
    mPassword = password;
    //printf("SET AUTH %u:%s:%s\n",authenticationMethod,username,password);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Adds AWS S3 V4 authentication headers to the given curl header list. */

struct curl_slist* Client::addAuthenticationHeaders(const char *server,const char *filename,struct curl_slist *headerList)
{
  FUNCTION_TRACE
  try
  {
    if (mAuthenticationMethod == 1)
    {
      time_t currentTime = time(nullptr);

      std::string timeStamp = utcTimeFromTimeT(currentTime);
      std::string date = timeStamp.substr(0,8);
      //std::string username = "test";
      //std::string password = "testtest";
      std::string dateRegion = "eu-north-1";
      std::string dateRegionService = "s3";
      std::string signing = "aws4_request";

      std::string canonicalRequest;
      canonicalRequest += "GET\n";
      canonicalRequest += fmt::format("{}\n",filename);
      canonicalRequest += "\n";
      canonicalRequest += fmt::format("host:{}\n",server);
      canonicalRequest += "x-amz-content-sha256:e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855\n";
      canonicalRequest += fmt::format("x-amz-date:{}Z\n",timeStamp.c_str());
      canonicalRequest += "\n";
      canonicalRequest += "host;x-amz-content-sha256;x-amz-date\n";
      canonicalRequest += "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855";


      std::string hexHash;
      hash_sha256((unsigned char*)canonicalRequest.data(),canonicalRequest.size(),hexHash);

      //printf("CANONICAL REQUEST:\n%s\n",canonicalRequest);

      std::string stringToSign;
      stringToSign += "AWS4-HMAC-SHA256\n";
      stringToSign += fmt::format("{}Z\n",timeStamp.c_str());
      stringToSign += fmt::format("{}/{}/{}/{}\n",date.c_str(),dateRegion.c_str(),dateRegionService.c_str(),signing.c_str());
      stringToSign += fmt::format("{}",hexHash);

      //printf("STRING TO SIGN:\n%s\n",stringToSign);

      std::string hexSignature;
      if (signature_aws_s3_v4(mUsername.c_str(),mPassword.c_str(),date.c_str(),dateRegion.c_str(),dateRegionService.c_str(),stringToSign.c_str(),hexSignature) == 0)
      {
        //printf("SIGNATURE : %s\n",hexSignature);

        headerList = curl_slist_append(headerList,"x-amz-content-sha256:e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");

        std::string tmp = fmt::format("x-amz-date:{}Z",timeStamp.c_str());
        headerList = curl_slist_append(headerList, tmp.c_str());

        tmp = fmt::format("Authorization: AWS4-HMAC-SHA256 Credential={}/{}/{}/{}/{},SignedHeaders=host;x-amz-content-sha256;x-amz-date,Signature={}",
            mUsername.c_str(),date.c_str(),dateRegion.c_str(),dateRegionService.c_str(),signing.c_str(),hexSignature);

        headerList = curl_slist_append(headerList, tmp.c_str());
      }
    }

    return headerList;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Curl write callback that appends response bytes into the response buffer. */

size_t curl_responseProcessing(const char *ptr, size_t /*size*/, size_t nmemb, void *userdata)
{
  FUNCTION_TRACE
  try
  {
    //printf("### RECEIVE %ld\n",nmemb);
    auto *response = (Client::Response*)userdata;

    for (size_t t=0; t<nmemb; t++)
    {
      char ch = ptr[t];
      if (response->dataSize < response->maxSize)
      {
        response->data[response->dataSize] = ch;
        response->dataSize++;
      }
    }
    return nmemb;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Dumps a hex/ASCII view of a memory buffer to the given stream. */

namespace
{
void curl_dump(const char *text,FILE *stream, unsigned char *ptr, size_t size)
{
  size_t i = 0;
  size_t c = 0;
  unsigned int width=0x10;

  fprintf(stream, "%s, %10.10ld bytes (0x%8.8lx)\n",
          text, (long)size, (unsigned long)size);

  for(i=0; i<size; i+= width)
  {
    fprintf(stream, "%4.4lx: ", (unsigned long)i);

    /* show hex to the left */
    for(c = 0; c < width; c++)
    {
      if(i+c < size)
        fprintf(stream, "%02x ", ptr[i+c]);
      else
        fputs("   ", stream);
    }

    /* show data on the right */
    for(c = 0; (c < width) && (i+c < size); c++)
    {
      char x = (ptr[i+c] >= 0x20 && ptr[i+c] < 0x80) ? ptr[i+c] : '.';
      fputc(x, stream);
    }

    fputc('\n', stream); /* newline */
  }
}
}  // namespace



/*! \brief Curl debug trace callback that dumps protocol details to stderr. */

int curl_trace(CURL *handle, curl_infotype type,char *data, size_t size,void *userp)
{
  const char *text = nullptr;
  (void)handle; /* prevent compiler warning */
  (void)userp;

  switch (type)
  {
    case CURLINFO_TEXT:
      fprintf(stderr, "== Info: %s", data);
      return 0;
    default: /* in case a new one is introduced to shock us */
      return 0;

    case CURLINFO_HEADER_OUT:
      text = "=> Send header";
      break;
    case CURLINFO_DATA_OUT:
      text = "=> Send data";
      break;
    case CURLINFO_SSL_DATA_OUT:
      text = "=> Send SSL data";
      break;
    case CURLINFO_HEADER_IN:
      text = "<= Recv header";
      break;
    case CURLINFO_DATA_IN:
      text = "<= Recv data";
      break;
    case CURLINFO_SSL_DATA_IN:
      text = "<= Recv SSL data";
      break;
  }

  curl_dump(text, stderr, (unsigned char *)data, size);
  return 0;
}




}


