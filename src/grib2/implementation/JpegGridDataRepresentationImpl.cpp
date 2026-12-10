#include "JpegGridDataRepresentationImpl.h"
#include <macgyver/Exception.h>
#include "../../common/BitArrayReader.h"
#include "../Message.h"
#include "../../common/Typedefs.h"
#include "../definition/JpegGridDataRepresentation.h"
#include "../definition/PackingSettings.h"

#ifdef JASPER
  #include <jasper/jas_image.h>
  #include <jasper/jas_init.h>
#else
#include "openjpeg.h"
#endif

//#include <openjpeg-1.5/openjpeg.h>
#include <cstring>
#include <cmath>
#include <cstdint>
#include <string>
#include <fmt/format.h>

namespace SmartMet
{
namespace GRIB2
{
/*! \brief The constructor of the class. */

JpegGridDataRepresentationImpl::JpegGridDataRepresentationImpl() = default;

/*! \brief The copy constructor of the class. */

JpegGridDataRepresentationImpl::JpegGridDataRepresentationImpl(const JpegGridDataRepresentationImpl &other) = default;

/*! \brief The destructor of the class. */

JpegGridDataRepresentationImpl::~JpegGridDataRepresentationImpl() = default;

/*! \brief The method creates a duplicate of the current object. */

RepresentationDefinition* JpegGridDataRepresentationImpl::createRepresentationDefinition() const
{
  try
  {
    return (RepresentationDefinition*) new JpegGridDataRepresentationImpl(*this);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}

/*! \brief The method reads and initializes all data related to the current object.
 The purpose of this method is to get access to the read operation that takes place
 in the parent class (which is automatically generated). This means in practice that
 we first call the read operation in the parent class. After that we can ensure that
 the result of the read operation was correct (i.e. attribute values are valid, etc).
 We can also modify or update some attribute values if needed.

 \param memoryReader  This object controls the access to the memory mapped file.
 */

void JpegGridDataRepresentationImpl::read(MemoryReader &memoryReader)
{
  try
  {
    JpegGridDataRepresentation::read(memoryReader);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}

/*! \brief Encodes the given grid values into a JPEG-2000 packed data buffer (placeholder). */

void JpegGridDataRepresentationImpl::encodeValues(Message * /*message*/, T::ParamValue_vec & /*values*/)
{
  try
  {
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}

#ifdef JASPER




/*! \brief Decodes a JPEG-2000 packed message into a vector of parameter values (JASPER backend). */

void JpegGridDataRepresentationImpl::decodeValues(Message* message,
                                                  T::ParamValue_vec& decodedValues) const
{
  try
  {
    if (jas_init()) return;

    std::size_t numOfValues = message->getGridOriginalValueCount();
    T::Data_ptr data = message->getDataPtr();
    std::size_t dataSize = message->getDataSize();
    T::Data_ptr bitmap = message->getBitmapDataPtr();
    std::size_t bitmapSizeInBytes = message->getBitmapDataSizeInBytes();

    if (numOfValues == 0 || data == nullptr || dataSize == 0) return;
    /*
        std::string filename = fmt::format("/tmp/smartmet-library-grid_jpg2000_decoding_{:d}.jpg",getTime());
        FILE *file = fopen(filename,"we");
        fwrite(data,dataSize,1,file);
        fclose(file);
        jas_stream_t *instream = jas_stream_fopen(filename, "rb");
        */

    jas_stream_t* instream = jas_stream_memopen((char*)data, (size_t)dataSize);
    if (instream == nullptr)
    {
      // remove(filename);
      Fmi::Exception exception(BCP, "Cannot open the JPG-2000 file!");
      // exception.addParameter("Filename",filename);
      throw exception;
    }

    int fmtid = jas_image_getfmt(instream);
    if (fmtid < 0)
    {
      jas_stream_close(instream);
      // remove(filename);
      Fmi::Exception exception(BCP, "Not a JPG-2000 image!");
      // exception.addParameter("Filename",filename);
      throw exception;
    }

    /* Decode the image. */

    jas_image_t* image = jas_image_decode(instream, fmtid, 0);

    if (image == nullptr)
    {
      jas_stream_close(instream);
      // remove(filename);
      Fmi::Exception exception(BCP, "Cannot decode the JPG-2000 image!");
      // exception.addParameter("Filename",filename);
      throw exception;
    }

    // int numcmpts = jas_image_numcmpts(image);
    int width = jas_image_cmptwidth(image, 0);
    int height = jas_image_cmptheight(image, 0);
    // int depth = jas_image_cmptprec(image, 0);

    // int sz = width*height;

    // int rawsz = jas_image_rawsize(image);
    // printf("IMAGE %d x %d x %d => %d (%d)\n",width,height,depth,sz,rawsz);

    jas_matrix_t* matrix = jas_matrix_create(height, width);
    jas_image_readcmpt(image, 0, 0, 0, width, height, matrix);

    // Number of decoded samples available in the matrix. The unpack loops below index
    // matrix->data_ with a running counter that must never exceed this, otherwise a
    // crafted JPEG-2000 image smaller than the declared grid causes an OOB heap read.
    if (width <= 0 || height <= 0)
      throw Fmi::Exception(BCP, "Invalid JPEG-2000 image dimensions!");
    const std::size_t jpegSampleCount = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);

    // Vector to return
    decodedValues.clear();
    decodedValues.reserve(numOfValues);

    // Sanity checks
    auto bits_per_value = mPacking.getBitsPerValue();
    if (!bits_per_value)
      throw Fmi::Exception(
          BCP, "GridDataRepresentation number of bits per value must be > 0");

    // Number of bits per value
    // const unsigned int nbits = *bits_per_value;

    // Reference value R, IEEE 32-bit floating point value
    // TODO: GRIB1 USES IBM-FLOATS INSTEAD OF IEEE-754!!!!!
    double R = mPacking.getReferenceValue();

    // Binary scale factor E, possibly negative
    std::int16_t E = (mPacking.getBinaryScaleFactor() ? *mPacking.getBinaryScaleFactor() : 0);

    // Decimal scale factor D, possibly negative
    std::int16_t D = (mPacking.getDecimalScaleFactor() ? *mPacking.getDecimalScaleFactor() : 0);

    // Optimization: (R + X * Efac) * Dfac = RDfac + X * EDFac

    const double Efac = std::pow(2.0, E);
    const double Dfac = std::pow(10, -D);

    const double RDfac = R * Dfac;
    const double EDfac = Efac * Dfac;

    if (bitmapSizeInBytes > 0)
    {
      T::Data_ptr bmap = bitmap;
      unsigned char tmp = 0;
      if (bmap == nullptr) bmap = &tmp;

      BitArrayReader bitmapReader(bmap, bitmapSizeInBytes * 8);

      uint pos = 0;
      for (int i = 0; i < C_INT(numOfValues); i++)
      {
        if (bitmapReader.readBit())
        {
          if (pos >= jpegSampleCount)
            throw Fmi::Exception(BCP, "JPEG-2000 image has fewer samples than the bitmap requires!");
          int X = matrix->data_[pos];
          double Y = RDfac + X * EDfac;
          decodedValues.emplace_back(Y);
          pos++;
        }
        else
        {
          decodedValues.emplace_back(ParamValueMissing);
        }
      }
    }
    else
    {
      if (numOfValues > jpegSampleCount)
        throw Fmi::Exception(BCP, "JPEG-2000 image has fewer samples than the declared value count!");
      for (int i = 0; i < C_INT(numOfValues); i++)
      {
        int X = matrix->data_[i];
        double Y = RDfac + X * EDfac;
        decodedValues.emplace_back(Y);
      }
    }

    jas_matrix_destroy(matrix);
    jas_image_destroy(image);
    jas_image_clearfmts();
    jas_stream_close(instream);
    // remove(filename);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "JPEG decodeValues failed!", nullptr);
  }
}

#endif

#ifndef JASPER




typedef struct
{
  opj_stream_t *stream;
  OPJ_UINT8 *data;
  OPJ_SIZE_T dataSize;
  OPJ_SIZE_T offset;
} StreamHandle;




namespace
{
OPJ_SIZE_T readMemoryStream(void *data, OPJ_SIZE_T dataSize, void *handle)
{
  auto *streamHandle = (StreamHandle*)handle;
  if (streamHandle->offset >= streamHandle->dataSize)
    return (OPJ_SIZE_T)-1;

  OPJ_SIZE_T n = dataSize;

  if ((streamHandle->offset + dataSize) > streamHandle->dataSize)
    n = streamHandle->dataSize - streamHandle->offset;

  memcpy(data, streamHandle->data + streamHandle->offset, n);
  streamHandle->offset += n;
  return n;
}




OPJ_OFF_T moveMemoryStreamOffset(OPJ_OFF_T bytes, void *handle)
{
  if (bytes < 0)
    return -1;

  auto *streamHandle = (StreamHandle*)handle;
  auto n = (OPJ_SIZE_T)bytes;

  if ((streamHandle->offset + bytes) > streamHandle->dataSize)
    n = streamHandle->dataSize - streamHandle->offset;

  streamHandle->offset += n;
  return (OPJ_OFF_T)n;
}



OPJ_BOOL seekMemoryStream(OPJ_OFF_T position, void *handle)
{
  auto *streamHandle = (StreamHandle*)handle;

  if (position < 0)
    return OPJ_FALSE;

  if (position > (OPJ_OFF_T) streamHandle->dataSize)
    return OPJ_FALSE;

  streamHandle->offset = (OPJ_SIZE_T)position;
  return OPJ_TRUE;
}



void nopMemoryStream(void *handle)
{
  OPJ_ARG_NOT_USED(handle);
}



opj_stream_t* createMemoryStream(StreamHandle& streamHandle)
{
  if (!(streamHandle.stream = opj_stream_default_create(true)))
    return (nullptr);

  opj_stream_set_read_function(streamHandle.stream, readMemoryStream);
  opj_stream_set_seek_function(streamHandle.stream, seekMemoryStream);
  opj_stream_set_skip_function(streamHandle.stream, moveMemoryStreamOffset);
  opj_stream_set_user_data(streamHandle.stream, &streamHandle, nopMemoryStream);
  opj_stream_set_user_data_length(streamHandle.stream, streamHandle.dataSize);

  return streamHandle.stream;
}



// OpenJPEG is C code: the callbacks must not throw, since unwinding through the library
// would skip its own cleanup. The first message is recorded and thrown after the call.

struct OpenJpegMessages
{
  std::string error;
  std::string warning;
};

void openjpeg_error_callback(const char *msg, void *userData)
{
  try
  {
    auto *messages = static_cast<OpenJpegMessages *>(userData);
    if (messages->error.empty())
      messages->error = (msg ? msg : "unknown error");
  }
  catch (...)
  {
  }
}


void openjpeg_warning_callback(const char *msg, void *userData)
{
  try
  {
    auto *messages = static_cast<OpenJpegMessages *>(userData);
    if (messages->warning.empty())
      messages->warning = (msg ? msg : "unknown warning");
  }
  catch (...)
  {
  }
}


// Throws if the OpenJPEG call failed or reported an error or a warning

void checkOpenJpeg(bool ok, const OpenJpegMessages& messages, const char *what)
{
  if (!messages.error.empty())
    throw Fmi::Exception(BCP, "JPEG Error: " + messages.error).addParameter("Operation", what);
  if (!messages.warning.empty())
    throw Fmi::Exception(BCP, "JPEG Warning: " + messages.warning).addParameter("Operation", what);
  if (!ok)
    throw Fmi::Exception(BCP, std::string("OpenJPEG operation failed: ") + what);
}


void openjpeg_info_callback(const char *msg, void* /*unused*/)
{
  //std::cout << "OpenJPEG info: " << msg << std::endl;
}


/*! \brief Scales the decoded image values into the output vector, inserting ParamValueMissing where the bitmap bit is not set. */

void storeValues(const OPJ_INT32 *imageData,std::size_t imageSize,T::Data_ptr bitmap,std::size_t bitmapSizeInBytes,std::size_t numOfValues,double RDfac,double EDfac,T::ParamValue_vec& decodedValues)
{
  if (bitmapSizeInBytes > 0)
  {
    T::Data_ptr bmap = bitmap;
    unsigned char tmp = 0;
    if (bmap == nullptr)
      bmap = &tmp;

    BitArrayReader bitmapReader(bmap, bitmapSizeInBytes * 8);

    uint pos = 0;
    for (int t = 0; t < static_cast<int>(numOfValues); t++)
    {
      if (bitmapReader.readBit())
      {
        if (pos >= imageSize)
          throw Fmi::Exception(BCP, "JPEG-2000 image contains fewer values than the bitmap!");
        int X = imageData[pos];
        double Y = RDfac + X * EDfac;
        decodedValues.emplace_back(Y);
        pos++;
      }
      else
      {
        decodedValues.emplace_back(ParamValueMissing);
      }
    }
  }
  else
  {
    if (imageSize < numOfValues)
      throw Fmi::Exception(BCP, "JPEG-2000 image contains fewer values than the grid!");

    for (int t = 0; t < static_cast<int>(numOfValues); t++)
    {
      int X = imageData[t];
      double Y = RDfac + X * EDfac;
      decodedValues.emplace_back(Y);
    }
  }
}
}  // namespace


/*! \brief Decodes a JPEG-2000 packed message into a vector of parameter values (OpenJPEG backend). */

void JpegGridDataRepresentationImpl::decodeValues(Message *message, T::ParamValue_vec &decodedValues) const
{
  try
  {
    std::size_t numOfValues = message->getGridOriginalValueCount();
    T::Data_ptr data = message->getDataPtr();
    std::size_t dataSize = message->getDataSize();
    T::Data_ptr bitmap = message->getBitmapDataPtr();
    std::size_t bitmapSizeInBytes = message->getBitmapDataSizeInBytes();

    if (numOfValues == 0 || data == nullptr || dataSize == 0)
      return;

    opj_stream_t *stream = nullptr;
    opj_codec_t *codec = nullptr;
    opj_image_t *image = nullptr;

    try
    {
      // ### STREAM INITIALIZATION

      StreamHandle streamHandle;
      streamHandle.data = (OPJ_UINT8*)data;
      streamHandle.dataSize = (OPJ_SIZE_T)dataSize;
      streamHandle.offset = 0;
      streamHandle.stream = nullptr;

      stream =  createMemoryStream(streamHandle);
      if (!stream)
        throw Fmi::Exception(BCP, "Cannot create OpenJPEG stream from memory!");


      // ### CODEC INITIALIZATION

      codec = opj_create_decompress(OPJ_CODEC_J2K);
      if (!codec)
        throw Fmi::Exception(BCP, "Cannot create OpenJPEG codec!");

      opj_set_info_handler(codec, openjpeg_info_callback, nullptr);
      OpenJpegMessages messages;
      opj_set_warning_handler(codec, openjpeg_warning_callback, &messages);
      opj_set_error_handler(codec, openjpeg_error_callback, &messages);


      // ### DECODING JPEG-2000

      opj_dparameters_t l_param;
      memset(&l_param, 0, sizeof(l_param));
      opj_set_default_decoder_parameters(&l_param);
      l_param.decod_format = 0;

      checkOpenJpeg(opj_setup_decoder(codec, &l_param), messages, "set up the decoder");

      checkOpenJpeg(opj_read_header(stream, codec, &image), messages, "read the header");

      if (!image)
        throw Fmi::Exception(BCP, "Image not created!");

      // printf("IMAGE %u,%u,%u,%u  %u  %d\n",image->x0,image->y0,image->x1,image->y1,image->numcomps,l_param.decod_format);

      if (!image->comps)
        throw Fmi::Exception(BCP, "Image comps points to NULL!");

      // printf("COMPS %u,%u  %u,%u  %u\n",image->comps->w,image->comps->h,image->comps->dx,image->comps->dy,image->comps->prec);

      checkOpenJpeg(opj_decode(codec, stream, image), messages, "decode");

      checkOpenJpeg(opj_end_decompress(codec, stream), messages, "finish decompression");


      // ### PROCESSING DECODED DATA FOR THE GRIB

      if (image->numcomps < 1 || image->comps == nullptr || image->comps->data == nullptr)
        throw Fmi::Exception(BCP, "JPEG-2000 image contains no data!");

      // The decoded image size is independent of the GRIB value count
      const std::size_t imageSize = C_UINT64(image->comps->w) * C_UINT64(image->comps->h);

      // Clear the output vector and reserve space
      decodedValues.clear();
      decodedValues.reserve(numOfValues);

      // Get reference and scale factors
      auto bits_per_value = mPacking.getBitsPerValue();
      if (!bits_per_value)
        throw Fmi::Exception(BCP, "GridDataRepresentation number of bits per value must be > 0");

      double R = mPacking.getReferenceValue();
      std::int16_t E = (mPacking.getBinaryScaleFactor() ? *mPacking.getBinaryScaleFactor() : 0);
      std::int16_t D = (mPacking.getDecimalScaleFactor() ? *mPacking.getDecimalScaleFactor() : 0);

      const double Efac = std::pow(2.0, E);
      const double Dfac = std::pow(10, -D);
      const double RDfac = R * Dfac;
      const double EDfac = Efac * Dfac;

      // Decode and store values based on the presence of a bitmap
      storeValues(image->comps->data,imageSize,bitmap,bitmapSizeInBytes,numOfValues,RDfac,EDfac,decodedValues);

      opj_stream_destroy(stream);
      opj_destroy_codec(codec);
      opj_image_destroy(image);
    }
    catch (...)
    {
      if (stream)
        opj_stream_destroy(stream);

      if (codec)
        opj_destroy_codec(codec);

      if (image)
        opj_image_destroy(image);

      throw;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "JPEG decodeValues failed!", nullptr);
  }
}

#endif

}  // namespace GRIB2
}  // namespace SmartMet
