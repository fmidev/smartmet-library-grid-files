#include <macgyver/Exception.h>
#include <ogr_geometry.h>
#include <algorithm>
#include <memory>
#include <cmath>
#include <csetjmp>
#include <cstdio>
#include <cstdlib>
#include "GeneralFunctions.h"
#include "ImageFunctions.h"
#include "ImagePaint.h"
#include "ShowFunction.h"
#include "Typedefs.h"


#define FUNCTION_TRACE FUNCTION_TRACE_OFF


extern "C"
{
  #include <math.h>
#include <stdlib.h>
  #include <stdio.h>
  #include <jpeglib.h>
  #include <png.h>
  #include <setjmp.h>
  #include <webp/encode.h>
  #include <webp/mux.h>
};


namespace SmartMet
{


using uchar = unsigned char;



/*! \brief qsort comparator that orders two double coordinate values in ascending order. */

int compare_coordinates(const void *p1, const void *p2)
{
  const auto *v1 = (const double*)p1;
  const auto *v2 = (const double*)p2;

  if (*v1 < *v2)
    return -1;

  if (*v1 > *v2)
    return 1;

  return 0;
}



/*! \brief Returns the smaller of two integer values. */

namespace
{
int int_min(int _val1,int _val2)
{
  if (_val1 < _val2)
    return _val1;

  return _val2;
}
}  // namespace




/*! \brief Parses an ARGB color string in hex or comma-separated form into a packed 32-bit color. */

uint argb(const char *colStr)
{
  if (!colStr)
    return 0;

  std::vector<uint> v;
  splitString(colStr,',',v);
  uint col = 0;
  if (v.size() == 1)
  {
    // RGB or ARGB in hex format

    int len = strlen(colStr);
    if (len == 6)
      col = 0xFF000000 + strtoul(colStr,nullptr,16);
    else
    if (len == 8)
      col = strtoul(colStr,nullptr,16);
  }
  else if (v.size() == 3)
  {
    // RGB (a,r,g,b)
    col = 0xFF000000 + (v[0] <<  16) + (v[1] <<  8) + v[2];
  }
  else if (v.size() == 4)
  {
    // ARGB (a,r,g,b)
    col = (v[0] <<  24) + (v[1] <<  16) + (v[2] <<  8) + v[3];
  }
  return col;
}






// ********************************************* JPEG *********************************************************


// ### Here's the extended error handler struct:

struct my_error_mgr
{
  struct jpeg_error_mgr pub;  // ### "public" fields
  jmp_buf setjmp_buffer;      // ### for return to caller
};

using my_error_ptr = struct my_error_mgr*;




// ### Here's the routine that will replace the standard error_exit method:



/*! \brief libjpeg error_exit replacement that prints the message and jumps to the setjmp recovery point. */

[[noreturn]] METHODDEF(void) my_error_exit (j_common_ptr cinfo)
{
  // ### cinfo->err really points to a my_error_mgr struct, so coerce pointer

  auto *myerr = (my_error_ptr) cinfo->err;

  // ### Always display the message.
  // ### We could postpone this until after returning, if we chose.

  (*cinfo->err->output_message) (cinfo);

  // ### Return control to the setjmp point

  // NOLINTNEXTLINE(cert-err52-cpp): libpng/libjpeg report errors with longjmp
  longjmp(myerr->setjmp_buffer, 1);
}





/*! \brief Writes a 32-bit pixel buffer to disk as a JPEG file at the given quality. */

void jpeg_save(const char *filename, const uint *image, int image_height,int image_width, int quality)
{
  try
  {
    int size = image_width * image_height;
    auto image_buffer = std::make_unique<unsigned char[]>(size*3);
    uint c = 0;
    uint p = 0;

    for (int y=0; y<image_height; y++)
    {
      for (int x=0; x<image_width; x++)
      {
        uint col = image[c];
        image_buffer[p++] = C_UCHAR((col & 0xFF0000) >> 16);
        image_buffer[p++] = C_UCHAR((col & 0x00FF00) >> 8);
        image_buffer[p++] = C_UCHAR(col & 0xFF);
        c++;
      }
    }

    struct jpeg_compress_struct cinfo{};
    struct my_error_mgr jerr{};
    FILE * volatile outfile = nullptr;  // ### Set after setjmp
    JSAMPROW row_pointer[1];
    int row_stride = 0;

    // ### The default error handler of libjpeg calls exit()

    cinfo.err = jpeg_std_error(&jerr.pub);
    jerr.pub.error_exit = my_error_exit;

    // NOLINTNEXTLINE(cert-err52-cpp): libjpeg reports errors with longjmp
    if (setjmp(jerr.setjmp_buffer))
    {
      jpeg_destroy_compress(&cinfo);
      if (outfile != nullptr)
        (void)fclose(outfile);

      Fmi::Exception exception(BCP,"Cannot write the JPG file!");
      exception.addParameter("Filename",filename);
      throw exception;
    }

    jpeg_create_compress(&cinfo);

    if ((outfile = fopen(filename, "wbe")) == nullptr)
    {
      jpeg_destroy_compress(&cinfo);
      Fmi::Exception exception(BCP,"Cannot create the JPG file!");
      exception.addParameter("Filename",filename);
      throw exception;
    }

    jpeg_stdio_dest(&cinfo, outfile);

    cinfo.image_width = image_width;
    cinfo.image_height = image_height;
    cinfo.input_components = 3;
    cinfo.in_color_space = JCS_RGB;

    jpeg_set_defaults(&cinfo);

    jpeg_set_quality(&cinfo, quality, TRUE /* limit to baseline-JPEG values */);
    jpeg_start_compress(&cinfo, TRUE);
    row_stride = image_width * 3; /* JSAMPLEs per row in image_buffer */

    while (cinfo.next_scanline < cinfo.image_height)
    {
      row_pointer[0] = & image_buffer[cinfo.next_scanline * row_stride];
      (void) jpeg_write_scanlines(&cinfo, row_pointer, 1);
    }

    jpeg_finish_compress(&cinfo);
    if (fclose(outfile) != 0)
      throw Fmi::Exception(BCP, "Failed to close the output file");

    jpeg_destroy_compress(&cinfo);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}











/*! \brief Loads a JPEG file from disk into the given CImage, converting color components to RGB. */

int jpg_load(const char *_filename,CImage& _image)
{
  try
  {
    if (getFileSize(_filename) <= 0)
    {
      Fmi::Exception exception(BCP,"File is empty or missing!");
      exception.addParameter("Filename",_filename);
      throw exception;
    }
    // ### This struct contains the JPEG decompression parameters and pointers to
    // ### working space (which is allocated as needed by the JPEG library).

    struct jpeg_decompress_struct cinfo{};

    // ### We use our private extension JPEG error handler.
    // ### Note that this struct must live as long as the main JPEG parameter
    // ### struct, to avoid dangling-pointer problems.

    struct my_error_mgr jerr{};

    JSAMPARRAY buffer = nullptr;  // ### Output row buffer
    int row_stride = 0;     // ###  physical row width in output buffer

    FILE *infile = fopen(_filename, "rbe");
    if (infile == nullptr)
    {
  //    fprintf(moutput, "ERROR; Cannot open file (%s)!\n", _filename);
      return - 1;
    }


    // ### Step 1: allocate and initialize JPEG decompression object

    // ### We set up the normal JPEG error routines, then override error_exit.

    cinfo.err = jpeg_std_error(&jerr.pub);
    jerr.pub.error_exit = my_error_exit;

    // ### Establish the setjmp return context for my_error_exit to use.

    // NOLINTNEXTLINE(cert-err52-cpp): libpng/libjpeg report errors with longjmp
    if (setjmp(jerr.setjmp_buffer))
    {
      // ### If we get here, the JPEG code has signaled an error.
      // ### We need to clean up the JPEG object, close the input file, and return.

      jpeg_destroy_decompress(&cinfo);
      (void)fclose(infile);
      return - 2;
    }

    // ### Now we can initialize the JPEG decompression object.

    jpeg_create_decompress(&cinfo);


    // ### Step 2: specify data source (eg, a file)

    jpeg_stdio_src(&cinfo, infile);


    // ### Step 3: read file parameters with jpeg_read_header()

    jpeg_read_header(&cinfo, TRUE);

    //printf("DataPrecision %d\n",cinfo.data_precision);
    //printf("ColorComponents %d\n",cinfo.num_components);
    //printf("ColorSpace %d\n",cinfo.jpeg_color_space);


    // ### Step 4: set parameters for decompression

    // ### We don't need to change any of the defaults set by jpeg_read_header(), so we do nothing here.


    // ### Step 5: Start decompressor

    jpeg_start_decompress(&cinfo);


    // ### We may need to do some setup of our own at this point before reading
    // ### the data.  After jpeg_start_decompress() we have the correct scaled
    // ### output image dimensions available, as well as the output colormap
    // ### if we asked for color quantization.
    // ### In this example, we need to make an output work buffer of the right size.

    // ### JSAMPLEs per row in output buffer:

    row_stride = cinfo.output_width * cinfo.output_components;

    // ### Make a one-row-high sample array that will go away when done with image:

    buffer = (*cinfo.mem->alloc_sarray) ((j_common_ptr) &cinfo, JPOOL_IMAGE, row_stride, 1);


    // ### Step 6: while (scan lines remain to be read) jpeg_read_scanlines(...);

    // ###  Here we use the library's state variable cinfo.output_scanline as the
    // ### loop counter, so that we don't have to keep track ourselves.

  //  setSize(cinfo.output_width,cinfo.output_height);

    _image.width = cinfo.output_width;
    _image.height = cinfo.output_height;
    _image.pixel = new uint[_image.width * _image.height];

    int y = 0;

    //printf("MCOLORSPACE : %d\n",cinfo.jpeg_color_space);

    while (cinfo.output_scanline < cinfo.output_height)
    {
      // ### jpeg_read_scanlines expects an array of pointers to scanlines.
      // ### Here the array is only one element long, but you could ask for
      // ### more than one scanline at a time if that's more convenient.

      jpeg_read_scanlines(&cinfo, buffer, 1);

      // ### Assume put_scanline_someplace wants a pointer and sample count.

      int p = 0;
      auto *data = (uchar*)buffer[0];
      for (uint x=0; x<cinfo.output_width; x++)
      {
        uchar cc[10] = {0};
        uint color = 0;
        for (int a=0; a < cinfo.output_components; a++)
        {
          cc[a] = data[p];
          //color = color << 8;
          //color = color + data[p];
          p++;
        }

        //if (cinfo.jpeg_color_space == JCS_RGB /* &&  cinfo.num_components == 3*/)
        {
          color = rgb(cc[0],cc[1],cc[2]);
        }

        if (cinfo.jpeg_color_space == JCS_GRAYSCALE  &&  cinfo.num_components == 1)
        {
          /*
          double h = 0.0, s = 0.0, v = 0.0;
          color_rgb2hsv(color,h,s,v);
          */
          color = rgb(cc[0],cc[0],cc[0]);
        }

        if (cinfo.jpeg_color_space == JCS_CMYK  &&  cinfo.num_components == 4)
        {
          color = cmyk2rgb(C_DOUBLE(cc[0])/255,C_DOUBLE(cc[1])/255,C_DOUBLE(cc[2])/255,C_DOUBLE(cc[3])/255);
        }

        if (cinfo.jpeg_color_space == JCS_YCCK  &&  cinfo.num_components == 4)
        {

          uchar r = 255 - int_min(255, cc[0] + cc[3]);
          uchar g = 255 - int_min(255, cc[1] + cc[3]);
          uchar b = 255 - int_min(255, cc[2] + cc[3]);

  /*
          double R = (double)cc[0] + 1.402*(double)cc[2] - 179.456;
          double G = (double)cc[0] - 0.34414*(double)cc[1] - 0.71414*(double)cc[2] + 135.45984;
          double B = (double)cc[0] + 1.772*(double)cc[1] - 226.816;

          double C = 255 - (int)R;
          double M = 255 - (int)G;
          double Y = 255 - (int)B;

          color = color_cmyk2rgb(C/255,M/255,Y/255,(double)cc[3]/255);
          printf("CMYK %f %f % %f %f => %06x\n",C/255,M/255,Y/255,cc[3]/255,color);

          //color = color_rgb((uchar)(255-cc[0]),(uchar)(255-cc[1]),(uchar)(255-cc[2]));
           */

          color = rgb(r,g,b);
        }

        _image.pixel[y*_image.width + x] = color;
      }
      y++;
    }

    // ### Step 7: Finish decompression */

    (void) jpeg_finish_decompress(&cinfo);


    // ### Step 8: Release JPEG decompression object

    // ### This is an important step since it will release a good deal of memory.

    jpeg_destroy_decompress(&cinfo);

    // ### After finish_decompress, we can close the input file.


    (void)fclose(infile);

    // ### At this point you may want to check to see whether any corrupt-data
    // ### warnings occurred (test whether jerr.pub.num_warnings is nonzero).

    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}






// ********************************************* PNG **********************************************************



namespace
{
png_structp png_ptr = nullptr;
png_infop info_ptr = nullptr;

png_uint_32 width = 0, height = 0;
int bit_depth = 0, color_type = 0;
uchar *image_data = nullptr;




/*! \brief Placeholder that would print the libpng and zlib version information. */






/*! \brief Initializes libpng for reading from the given file and returns the image dimensions. */

int readpng_init(FILE *infile, uint *pWidth, uint *pHeight)
{
  uchar sig[8];

  if (fread(sig, 1, 8, infile) != 8 || !png_check_sig(sig, 8))
    return -1;   /* bad signature */


  png_ptr = png_create_read_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
  if (!png_ptr)
    return -2;   /* out of memory */

  info_ptr = png_create_info_struct(png_ptr);
  if (!info_ptr)
  {
    png_destroy_read_struct(&png_ptr, nullptr, nullptr);
    return -3;   /* out of memory */
  }

  // NOLINTNEXTLINE(cert-err52-cpp): libpng/libjpeg report errors with longjmp
  if (setjmp(png_jmpbuf(png_ptr)))
  {
    png_destroy_read_struct(&png_ptr, &info_ptr, nullptr);
    return -4;
  }


  png_init_io(png_ptr, infile);
  png_set_sig_bytes(png_ptr, 8);

  png_read_info(png_ptr, info_ptr);

  png_get_IHDR(png_ptr, info_ptr, &width, &height, &bit_depth, &color_type,nullptr, nullptr, nullptr);

  *pWidth = width;
  *pHeight = height;

  return 0;
}





/*! \brief Retrieves the PNG file's background color, normalized to 8-bit RGB. */






/*! \brief Decodes the PNG image into a freshly allocated pixel buffer applying gamma correction. */

uchar *readpng_get_image(double display_exponent, int *pChannels, uint *pRowbytes)
{
  double gamma = NAN;
  png_uint_32 i = 0;
  png_uint_32 rowbytes = 0;


  // NOLINTNEXTLINE(cert-err52-cpp): libpng/libjpeg report errors with longjmp
  if (setjmp(png_jmpbuf(png_ptr)))
  {
    png_destroy_read_struct(&png_ptr, &info_ptr, nullptr);
    return nullptr;
  }

  if (color_type == PNG_COLOR_TYPE_PALETTE)
    png_set_expand(png_ptr);

  if (color_type == PNG_COLOR_TYPE_GRAY && bit_depth < 8)
    png_set_expand(png_ptr);

  if (png_get_valid(png_ptr, info_ptr, PNG_INFO_tRNS))
    png_set_expand(png_ptr);

  if (bit_depth == 16)
    png_set_strip_16(png_ptr);

  if (color_type == PNG_COLOR_TYPE_GRAY  ||  color_type == PNG_COLOR_TYPE_GRAY_ALPHA)
    png_set_gray_to_rgb(png_ptr);

  if (png_get_gAMA(png_ptr, info_ptr, &gamma))
    png_set_gamma(png_ptr, display_exponent, gamma);


  png_read_update_info(png_ptr,info_ptr);

  *pRowbytes = rowbytes = png_get_rowbytes(png_ptr, info_ptr);
  *pChannels = C_INT(png_get_channels(png_ptr, info_ptr));

  if ((image_data = (uchar *)malloc((size_t)rowbytes*(size_t)height)) == nullptr)
  {
    png_destroy_read_struct(&png_ptr, &info_ptr, nullptr);
    return nullptr;
  }

  auto *row_pointers = (png_bytepp)malloc(height*sizeof(png_bytep));
  if (row_pointers == nullptr)
  {
    png_destroy_read_struct(&png_ptr, &info_ptr, nullptr);
    free(image_data);
    image_data = nullptr;
    return nullptr;
  }

  for (i = 0;  i < height;  ++i)
    row_pointers[i] = image_data + i*rowbytes;


  png_read_image(png_ptr, row_pointers);

  free(row_pointers);
  row_pointers = nullptr;

  png_read_end(png_ptr, nullptr);

  return image_data;
}





/*! \brief Releases libpng read structures and optionally the decoded image buffer. */

void readpng_cleanup(int free_image_data)
{
  if (free_image_data && image_data)
  {
    free(image_data);
    image_data = nullptr;
  }

  if (png_ptr && info_ptr)
  {
    png_destroy_read_struct(&png_ptr, &info_ptr, nullptr);
    png_ptr = nullptr;
    info_ptr = nullptr;
  }
}
}  // namespace





/*! \brief Loads a PNG file from disk into the given CImage with BGRA byte ordering. */

int png_load(const char *_filename,CImage& _image)
{
  try
  {
    if (getFileSize(_filename) <= 0)
    {
      Fmi::Exception exception(BCP,"File is empty or missing!");
      exception.addParameter("Filename",_filename);
      throw exception;
    }

    double LUT_exponent = 1.0;
    double CRT_exponent = 2.2;
    double display_exponent = LUT_exponent * CRT_exponent;
    int image_channels = 0;
    uint image_rowbytes = 0;

    uint width = 0;
    uint height = 0;


    FILE *infile = fopen(_filename, "rbe");
    if (infile == nullptr)
      return -1;

    if (readpng_init(infile, &width, &height) != 0)
    {
      (void)fclose(infile);
      return -2;
    }

    _image.width = width;
    _image.height = height;

    uchar *pixel = readpng_get_image(display_exponent, &image_channels,&image_rowbytes);
    if (pixel == nullptr)
    {
      (void)fclose(infile);
      return -3;
    }

    int size = width * height;
    _image.pixel = (uint*)pixel;

    _image.pixel = new uint[size]();  // RGB images leave the alpha byte unset

    int p1 = 0;
    int p2 = 0;

    auto *ptr = (uchar*)_image.pixel;

    for (int t=0; t<size; t++)
    {
      ptr[p2+0] = pixel[p1+2];
      ptr[p2+1] = pixel[p1+1];
      ptr[p2+2] = pixel[p1+0];

      if (image_channels == 4)
      {
        ptr[p2+3] = pixel[p1+3];
        /*
        if (pixel[p1+3] == 0)
        {
          ptr[p2+3] = 0x01;
        }
        else
          ptr[p2+3] = 0;
          */
      }

      p1 = p1 + image_channels;
      p2 = p2 + 4;
    }

    free(pixel);

    readpng_cleanup(0);
    (void)fclose(infile);

    if (!_image.pixel)
      return -4;

    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Loads a PNG file from disk into a vector of packed pixels and returns its dimensions. */

int png_load(const char *_filename,std::vector<uint>& _image,uint& _width,uint& _height)
{
  try
  {
    if (getFileSize(_filename) <= 0)
    {
      Fmi::Exception exception(BCP,"File is empty or missing!");
      exception.addParameter("Filename",_filename);
      throw exception;
    }

    double LUT_exponent = 1.0;
    double CRT_exponent = 2.2;
    double display_exponent = LUT_exponent * CRT_exponent;
    int image_channels = 0;
    uint image_rowbytes = 0;

    FILE *infile = fopen(_filename, "rbe");
    if (infile == nullptr)
      return -1;

    if (readpng_init(infile, &_width, &_height) != 0)
    {
      (void)fclose(infile);
      return -2;
    }

    uchar *pixel = readpng_get_image(display_exponent, &image_channels,&image_rowbytes);
    if (pixel == nullptr)
    {
      (void)fclose(infile);
      return -3;
    }

    int size = _width * _height;
    _image.reserve(size);
    int p1 = 0;

    uint pix = 0;
    auto *ptr = (uchar*)&pix;

    for (int t=0; t<size; t++)
    {
      ptr[0] = pixel[p1+2];
      ptr[1] = pixel[p1+1];
      ptr[2] = pixel[p1+0];

      if (image_channels == 4)
      {
        ptr[3] = pixel[p1+3];
      }

      p1 = p1 + image_channels;
      _image.push_back(pix);
    }

    free(pixel);

    readpng_cleanup(0);
    (void)fclose(infile);

    return 0;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}



struct CImageHandle_png
{
  png_structp   png_ptr;
  png_infop     info_ptr;
  FILE          *file;
};



/* local prototype */

namespace
{
[[noreturn]] void writepng_error_handler(png_structp png_ptr, png_const_charp msg);



/*! \brief Opens a PNG file for streaming row-by-row write and returns an opaque handle. */

void* png_writeOpen(const char *_filename,int image_width,int image_height,int compressionLevel)
{
  auto *handle = new CImageHandle_png;

  handle->file = fopen(_filename,"wb");
  if (handle->file == nullptr)
  {
    delete handle;
    return nullptr;
  }

  handle->png_ptr = png_create_write_struct(PNG_LIBPNG_VER_STRING, nullptr,writepng_error_handler, nullptr);
  if (!handle->png_ptr)
  {
    delete handle;
    return nullptr;   // out of memory
  }

  handle->info_ptr = png_create_info_struct(handle->png_ptr);
  if (!handle->info_ptr)
  {
    png_destroy_write_struct(&handle->png_ptr, nullptr);
    return nullptr;   // out of memory
  }

  if (setjmp(png_jmpbuf(handle->png_ptr)))
  {
    png_destroy_write_struct(&handle->png_ptr, &handle->info_ptr);
    (void)fclose(handle->file);
    delete handle;
    return nullptr;
  }

  png_init_io(handle->png_ptr,handle->file);
  png_set_compression_level(handle->png_ptr, compressionLevel);
  png_set_IHDR(handle->png_ptr,handle->info_ptr,image_width,image_height,8,PNG_COLOR_TYPE_RGBA,PNG_INTERLACE_NONE,PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
  png_write_info(handle->png_ptr, handle->info_ptr);
  png_set_packing(handle->png_ptr);

  return handle;
}





/*! \brief Finalizes the PNG output, closes the file and releases the write handle. */

int png_writeClose(void *_handle)
{
  auto *handle = (CImageHandle_png*)_handle;
  if (setjmp(png_jmpbuf(handle->png_ptr)))
  {
    png_destroy_write_struct(&handle->png_ptr, &handle->info_ptr);
    (void)fclose(handle->file);
    delete handle;
    return -1;
  }
  png_write_end(handle->png_ptr, nullptr);
  png_destroy_write_struct(&handle->png_ptr, &handle->info_ptr);

  const int result = fclose(handle->file);
  delete handle;

  return (result == 0 ? 0 : -1);
}





/*! \brief libpng error handler: jumps back to the setjmp point of the PNG function being run. */

[[noreturn]] void writepng_error_handler(png_structp png_ptr, png_const_charp /*msg*/)
{
  png_longjmp(png_ptr, 1);
}




/*! \brief Opens an in-memory PNG writer backed by the given buffer and returns an opaque handle. */

void* png_writeOpenMem(char *buffer,int bufferSize,int image_width,int image_height,int compressionLevel)
{
  auto *handle = new CImageHandle_png;

  handle->file = fmemopen(buffer,bufferSize,"w");
  if (handle->file == nullptr)
  {
    delete handle;
    return nullptr;
  }

  handle->png_ptr = png_create_write_struct(PNG_LIBPNG_VER_STRING, nullptr,writepng_error_handler, nullptr);
  if (!handle->png_ptr)
  {
    delete handle;
    return nullptr;   // out of memory
  }

  handle->info_ptr = png_create_info_struct(handle->png_ptr);
  if (!handle->info_ptr)
  {
    png_destroy_write_struct(&handle->png_ptr, nullptr);
    return nullptr;   // out of memory
  }

  if (setjmp(png_jmpbuf(handle->png_ptr)))
  {
    png_destroy_write_struct(&handle->png_ptr, &handle->info_ptr);
    (void)fclose(handle->file);
    delete handle;
    return nullptr;
  }

  png_init_io(handle->png_ptr,handle->file);
  png_set_compression_level(handle->png_ptr,compressionLevel);
  png_set_IHDR(handle->png_ptr,handle->info_ptr,image_width,image_height,8,PNG_COLOR_TYPE_RGBA,PNG_INTERLACE_NONE,PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
  png_write_info(handle->png_ptr, handle->info_ptr);
  png_set_packing(handle->png_ptr);

  return handle;
}


/*! \brief Finalizes the in-memory PNG, releases the handle and returns the number of bytes written. */

int png_writeCloseMem(void *_handle)
{
  auto *handle = (CImageHandle_png*)_handle;
  if (setjmp(png_jmpbuf(handle->png_ptr)))
  {
    png_destroy_write_struct(&handle->png_ptr, &handle->info_ptr);
    (void)fclose(handle->file);
    delete handle;
    return -1;
  }
  png_write_end(handle->png_ptr, nullptr);
  png_destroy_write_struct(&handle->png_ptr, &handle->info_ptr);
  int sz = ftell(handle->file);
  if (fclose(handle->file) != 0)
    sz = -1;
  delete handle;
  return sz;
}
}  // namespace


/*! \brief Writes a 32-bit pixel buffer to disk as a PNG file using the given compression level. */

int png_save(const char *filename,uint *image,int image_width,int image_height,int compressionLevel)
{
  auto *handle = (CImageHandle_png*)png_writeOpen(filename,image_width,image_height,compressionLevel);
  if (handle == nullptr)
    return -1;

  int psize = sizeof(uint);
  int len = image_width * psize;
  auto *pixel = new uchar[len];

  if (setjmp(png_jmpbuf(handle->png_ptr)))
  {
    delete[] pixel;
    png_destroy_write_struct(&handle->png_ptr, &handle->info_ptr);
    (void)fclose(handle->file);
    delete handle;
    return -1;
  }

  for (int y=0; y<image_height; y++)
  {
    int p1 = 0;
    int p2 = 0;
    uchar* ptr = (uchar*)image + y * image_width * psize;

    for (int x=0; x<image_width; x++)
    {
      // codechecker_false_positive [security.ArrayBound] p1 + 3 < 4 * image_width, the size of the row buffer
      pixel[p1+3] = ptr[p2+3];
      pixel[p1+2] = ptr[p2+0];
      pixel[p1+1] = ptr[p2+1];
      pixel[p1+0] = ptr[p2+2];

      p1 = p1 + 4;
      p2 = p2 + psize;
    }
    png_write_row(handle->png_ptr,pixel);
  }

  delete[] pixel;
  return png_writeClose(handle);
}



/*! \brief Writes a 32-bit pixel buffer to disk as a PNG file using the default compression level. */

int png_save(const char *filename,uint *image,int image_width,int image_height)
{
  return png_save(filename,image,image_width,image_height,9);
}



/*! \brief Encodes a 32-bit pixel buffer as PNG into the given memory buffer at the chosen compression level. */

int png_saveMem(char *buffer,int bufferSize,uint *image,int image_width,int image_height,int compressionLevel)
{
  auto *handle = (CImageHandle_png*)png_writeOpenMem(buffer,bufferSize,image_width,image_height,compressionLevel);
  if (handle == nullptr)
    return -1;

  int psize = sizeof(uint);
  int len = image_width * psize;
  auto *pixel = new uchar[len];

  if (setjmp(png_jmpbuf(handle->png_ptr)))
  {
    delete[] pixel;
    png_destroy_write_struct(&handle->png_ptr, &handle->info_ptr);
    (void)fclose(handle->file);
    delete handle;
    return -1;
  }

  for (int y=0; y<image_height; y++)
  {
    int p1 = 0;
    int p2 = 0;
    uchar* ptr = (uchar*)image + y * image_width * psize;

    for (int x=0; x<image_width; x++)
    {
      pixel[p1+3] = ptr[p2+3];
      pixel[p1+2] = ptr[p2+0];
      pixel[p1+1] = ptr[p2+1];
      pixel[p1+0] = ptr[p2+2];

      p1 = p1 + 4;
      p2 = p2 + psize;
    }
    png_write_row(handle->png_ptr,pixel);
  }
  delete[] pixel;
  return png_writeCloseMem(handle);
}



/*! \brief Encodes a 32-bit pixel buffer as PNG into the given memory buffer using the default compression level. */

int png_saveMem(char *buffer,int bufferSize,uint *image,int image_width,int image_height)
{
  return png_saveMem(buffer,bufferSize,image,image_width,image_height,9);
}





/*! \brief Encodes a series of RGBA images into an animated WebP file with per-frame time steps. */

int webp_anim_save(const char *filename,
                        uint **image,
                        int image_width,
                        int image_height,
                        int numberOfImages,
                        std::vector<int>& timeStepMsec)
{
  // Images must be in RGBA format (=> byte order A,B,G,R)

  WebPAnimEncoder* enc = nullptr;
  WebPData out;
  out.bytes = nullptr;
  out.size = 0;

  FILE* file = nullptr;

  try
  {
    WebPAnimEncoderOptions enc_options;
    WebPAnimEncoderOptionsInit(&enc_options);
    enc = WebPAnimEncoderNew(image_width, image_height, &enc_options);
    if (!enc)
      throw Fmi::Exception(BCP, "WebPAnimEncoderNew failed", nullptr);

    int ts = 0;

    for (int t = 0; t < numberOfImages; t++)
    {
      WebPConfig config;
      WebPConfigInit(&config);
      config.quality = 90;
      config.lossless = 0;

      WebPPicture frame;
      if (!WebPPictureInitInternal(&frame, WEBP_ENCODER_ABI_VERSION))
        throw Fmi::Exception(BCP, "WebPPictureInit failed", nullptr);

      frame.width  = image_width;
      frame.height = image_height;

      if (!WebPPictureImportRGBA(&frame,reinterpret_cast<uint8_t*>(image[t]),
                                 image_width * 4))
      {
        WebPPictureFree(&frame);
        throw Fmi::Exception(BCP, "WebPPictureImportRGBA failed", nullptr);
      }

      if (!WebPAnimEncoderAdd(enc, &frame, ts, &config))
      {
        WebPPictureFree(&frame);
        throw Fmi::Exception(BCP, "WebPAnimEncoderAdd failed", nullptr);
      }

      WebPPictureFree(&frame);
      int dt = 50;
      if (t < (int)timeStepMsec.size())
        dt = timeStepMsec[t];

      ts += dt;
    }

    if (!WebPAnimEncoderAssemble(enc, &out))
      throw Fmi::Exception(BCP, "WebPAnimEncoderAssemble failed", nullptr);

    file = fopen(filename, "wb");
    if (!file)
      throw Fmi::Exception(BCP, "Cannot create a file!", nullptr);

    const bool written = (fwrite(out.bytes, 1, out.size, file) == out.size);
    const int closed = fclose(file);
    file = nullptr;  // the catch block below must not close it again
    if (closed != 0 || !written)
      throw Fmi::Exception(BCP, "Failed to write the output file");

    WebPDataClear(&out);
    WebPAnimEncoderDelete(enc);
    enc = nullptr;

    return 0;
  }
  catch (...)
  {
    if (file)
      (void)fclose(file);

    if (out.bytes)
      WebPDataClear(&out);

    if (enc)
      WebPAnimEncoderDelete(enc);

    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




namespace
{

/*! \brief Converts an ARGB image to RGBA into a new buffer and adds it as an animation frame. */

void addWebpFrame(WebPAnimEncoder* enc,
                  const uint *argb,
                  uint*& rgba,
                  uint sz,
                  int image_width,
                  int image_height,
                  int ts)
{
  WebPConfig config;
  WebPConfigInit(&config);
  config.quality = 90;
  config.lossless = 0;

  WebPPicture frame;
  if (!WebPPictureInitInternal(&frame, WEBP_ENCODER_ABI_VERSION))
    throw Fmi::Exception(BCP, "WebPPictureInit failed", nullptr);

  frame.width  = image_width;
  frame.height = image_height;

  rgba = new uint[sz];

  for (uint s = 0; s < sz; s++)
  {
    uint oldCol = argb[s];
    uint newCol = (oldCol & 0xFF000000) + ((oldCol & 0x00FF0000) >> 16) + (oldCol & 0x0000FF00) +((oldCol & 0x000000FF) << 16);
    rgba[s] = newCol;
  }

  if (!WebPPictureImportRGBA(&frame,
                             reinterpret_cast<uint8_t*>(rgba),
                             image_width * 4))
  {
    WebPPictureFree(&frame);
    throw Fmi::Exception(BCP, "WebPPictureImportRGBA failed", nullptr);
  }

  if (!WebPAnimEncoderAdd(enc, &frame, ts, &config))
  {
    WebPPictureFree(&frame);
    throw Fmi::Exception(BCP, "WebPAnimEncoderAdd failed", nullptr);
  }

  WebPPictureFree(&frame);
}

}  // namespace



/*! \brief Encodes a series of ARGB images into an animated WebP file after converting to RGBA. */

int webp_anim_save_ARGB(const char *filename,
                        uint **image,
                        int image_width,
                        int image_height,
                        int numberOfImages,
                        std::vector<int>& timeStepMsec)
{
  WebPAnimEncoder* enc = nullptr;
  WebPData out;
  out.bytes = nullptr;
  out.size = 0;

  FILE* file = nullptr;

  uint* newImage[numberOfImages];
  for (int i = 0; i < numberOfImages; i++)
    newImage[i] = nullptr;

  try
  {
    WebPAnimEncoderOptions enc_options;
    WebPAnimEncoderOptionsInit(&enc_options);
    enc = WebPAnimEncoderNew(image_width, image_height, &enc_options);
    if (!enc)
      throw Fmi::Exception(BCP, "WebPAnimEncoderNew failed", nullptr);

    int ts = 0;
    uint sz = image_width * image_height;

    for (int t = 0; t < numberOfImages; t++)
    {
      addWebpFrame(enc,image[t],newImage[t],sz,image_width,image_height,ts);

      int dt = 50;
      if (t < (int)timeStepMsec.size())
        dt = timeStepMsec[t];

      ts += dt;
    }

    if (!WebPAnimEncoderAssemble(enc, &out))
      throw Fmi::Exception(BCP, "WebPAnimEncoderAssemble failed", nullptr);

    file = fopen(filename, "wb");
    if (!file)
      throw Fmi::Exception(BCP, "Cannot create a file!", nullptr);

    const bool written = (fwrite(out.bytes, 1, out.size, file) == out.size);
    const int closed = fclose(file);
    file = nullptr;  // the catch block below must not close it again
    if (closed != 0 || !written)
      throw Fmi::Exception(BCP, "Failed to write the output file");

    WebPDataClear(&out);
    WebPAnimEncoderDelete(enc);
    enc = nullptr;

    for (int t = 0; t < numberOfImages; t++)
      delete[] newImage[t];

    return 0;
  }
  catch (...)
  {
    if (file)
      (void)fclose(file);

    if (out.bytes)
      WebPDataClear(&out);

    if (enc)
      WebPAnimEncoderDelete(enc);

    for (int t = 0; t < numberOfImages; t++)
      delete[] newImage[t];

    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}





/*! \brief Alpha-blends two ARGB pixel arrays into a destination array using the top layer's alpha. */

void merge_ARGB_arrays(uint32_t *top, uint32_t *bottom, uint32_t *newArray,uint32_t size)
{
  try
  {
    if (size == 0)
    {
      Fmi::Exception exception(BCP,"Array size is zero!");
      throw exception;
    }

    for (uint32_t a = 0; a < size; a++)
    {
      uint cc = (top[a] & 0xFF000000);
      if (cc == 0xFF000000)
      {
        newArray[a] = top[a];
      }
      else
      {
        if (cc > 0)
          newArray[a] = merge_ARGB(top[a], bottom[a]);
      }
    }
  }
  catch (Fmi::Exception&)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}



/*! \brief Reads and alpha-composites a list of PNG files in order and writes the result as a new PNG. */

void mergePngFiles(const char *newFile,std::vector<std::string>& fileList)
{
  try
  {
    uint size = fileList.size();

    if (size == 0)
    {
      Fmi::Exception exception(BCP,"No files defined!");
      throw exception;
    }

    CImage image;
    if (png_load(fileList[0].c_str(),image) != 0)
    {
      Fmi::Exception exception(BCP,"PNG load failed!");
      exception.addParameter("Filename",fileList[0]);
      throw exception;
    }

    int sz = image.width * image.height;

    for (uint t = 1; t < size; t++)
    {
      CImage img;
      if (png_load(fileList[t].c_str(),img) != 0  ||  img.width != image.width ||  img.height != image.height)
      {
        Fmi::Exception exception(BCP,"PNG load failed!");
        exception.addParameter("Filename",fileList[t]);
        throw exception;
      }

      if (img.width != image.width ||  img.height != image.height)
      {
        Fmi::Exception exception(BCP,"Image sizes are not equal!");
        exception.addParameter("Filename",fileList[t]);
        throw exception;
      }

      for (int a=0; a<sz; a++)
      {
        unsigned long col = img.pixel[a];
        uint cc = col & 0xFF000000;
        if (cc == 0xFF000000)
          // codechecker_false_positive [security.ArrayBound] both images have been checked to have sz = width * height pixels
          image.pixel[a] = col;
        else
        if (cc > 0)
          // codechecker_false_positive [security.ArrayBound] both images have been checked to have sz = width * height pixels
          image.pixel[a] = merge_ARGB(col, image.pixel[a]);
      }
    }

    // The function writes an image data to the PNG file.

    png_save(newFile,image.pixel,image.width,image.height);
  }
  catch (Fmi::Exception&)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}



/*! \brief Renders a single OGR geometry to an image and saves it as a JPEG file. */

void saveGeometryAsJpeg(const char *_filename,int width,int height,uint backgroundColor,uint drawColor,uint fillColor,const OGRGeometry *geom,bool autoscale)
{
  try
  {
    auto* out = new unsigned char[geom->WkbSize()+10];
    geom->exportToWkb(wkbNDR,out,wkbVariantOldOgc);

    //std::string st = Fmi::OGR::exportToWkt(*geom);
    ImagePaint imagePaint(width, height,backgroundColor,drawColor,fillColor,false,true);

    double dx = 0;
    double dy = 0;

    double ww = width;
    double hh = height;

    double ss = 1;

    if (autoscale)
    {
      double minX = 0;
      double minY = 0;
      double maxX = 0;
      double maxY = 0;
      imagePaint.countPaintWkbArea(out,geom->WkbSize(),minX,minY,maxX,maxY);

      dx = -minX;
      dy = -minY;

      ww = maxX - minX;
      hh = maxY - minY;

      double sx = (width-20)/ww;
      double sy = (height-20)/hh;

      ss = sx;
      if (sy < sx)
        ss = sy;
    }

    imagePaint.paintWkb(ss, ss, dx+10/ss, dy+10/ss,out,geom->WkbSize());

    CPLFree(out);
    imagePaint.saveJpgImage(_filename);
  }
  catch (Fmi::Exception&)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}




/*! \brief Renders a collection of OGR geometries into a shared image and saves it as a JPEG file. */

void saveGeometryAsJpeg(const char *_filename,int width,int height,uint backgroundColor,uint drawColor,uint fillColor,const std::vector<std::shared_ptr<OGRGeometry>>& geomVec,bool autoscale)
{
  try
  {
    double ww = width;
    double hh = height;
    double dx = 0;
    double dy = 0;
    double ss = 1;

    ImagePaint imagePaint(width, height,backgroundColor,drawColor,fillColor,false,true);

    double tminX = 0;
    double tminY = 0;
    double tmaxX = 0;
    double tmaxY = 0;
    if (autoscale)
    {
      tminX = 1000000000;
      tminY = 1000000000;
      tmaxX = -1000000000;
      tmaxY = -1000000000;

      for (const auto& g : geomVec)
      {
        auto *gg = g.get();
        auto* out = new unsigned char[gg->WkbSize()+10];
        gg->exportToWkb(wkbNDR,out,wkbVariantOldOgc);

      //std::string st = Fmi::OGR::exportToWkt(*g);

        double minX = 0;
        double minY = 0;
        double maxX = 0;
        double maxY = 0;
        imagePaint.countPaintWkbArea(out,gg->WkbSize(),minX,minY,maxX,maxY);
        CPLFree(out);

        //printf("PAINT %f %f %f %f\n",minX,minY,maxX,maxY);

        tminX = std::min(minX, tminX);

        tminY = std::min(minY, tminY);

        tmaxX = std::max(maxX, tmaxX);

        tmaxY = std::max(maxY, tmaxY);
      }
    }

    //printf("*** PAINT %f %f %f %f\n",tminX,tminY,tmaxX,tmaxY);

    if (autoscale)
    {
      dx = -tminX;
      dy = -tminY;

      ww = tmaxX - tminX;
      hh = tmaxY - tminY;
    }

    double sx = (width-20)/ww;
    double sy = (height-20)/hh;

    ss = sx;
    if (sy < sx)
      ss = sy;

    for (const auto& g : geomVec)
    {
      auto *gg = g.get();
      auto* out = new unsigned char[gg->WkbSize()+10];
      gg->exportToWkb(wkbNDR,out,wkbVariantOldOgc);
      imagePaint.paintWkb(ss, ss, dx+10/ss, dy+10/ss,out,gg->WkbSize());
      CPLFree(out);
    }

    imagePaint.saveJpgImage(_filename);
  }
  catch (Fmi::Exception&)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}


}
