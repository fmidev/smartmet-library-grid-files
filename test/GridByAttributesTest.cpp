// Grids defined by geometry attributes: a coordinate reference system, a bounding box and a
// grid size or a cell size (GridDef::getGridLatLonCoordinatesByGeometry).
//
// The query server gets the values of a grid with the attributes, and then the coordinates of
// the values by using the same attributes again. Both must describe the same grid.
//
// No data files are needed, so the test always runs.

#define BOOST_TEST_MODULE GridByAttributesTest
#include <boost/test/included/unit_test.hpp>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <unistd.h>
#include <macgyver/Exception.h>
#include "TestCommon.h"
#include "../src/common/AttributeList.h"
#include "../src/common/Coordinate.h"
#include "../src/grid/Typedefs.h"
#include "../src/identification/GridDef.h"

using namespace SmartMet;

namespace
{
// ETRS-TM35FIN, a projected coordinate reference system
const char *const TM35FIN = "EPSG:3067";

// A rotated latlon coordinate reference system whose south pole is at 30S 0E, as the library
// itself describes the rotated latlon grids of the data files

const char *const ROTATED = "+proj=ob_tran +o_proj=longlat +o_lon_p=0 +o_lat_p=30 +lon_0=0 +R=6367470 +no_defs";

double attribute(const T::AttributeList& attributes,const char *name)
{
  const char *value = attributes.getAttributeValue(name);
  BOOST_REQUIRE_MESSAGE(value != nullptr,"attribute " << name << " is not set");
  return std::atof(value);
}

void checkCorners(const T::Coordinate_svec& coordinates,double lon1,double lat1,double lon2,double lat2,double tolerance = 1e-6)
{
  BOOST_REQUIRE(coordinates);
  BOOST_REQUIRE(!coordinates->empty());
  BOOST_CHECK_SMALL(coordinates->front().x() - lon1,tolerance);
  BOOST_CHECK_SMALL(coordinates->front().y() - lat1,tolerance);
  BOOST_CHECK_SMALL(coordinates->back().x() - lon2,tolerance);
  BOOST_CHECK_SMALL(coordinates->back().y() - lat2,tolerance);
}
}  // namespace


// A projected grid between the corners of a latlon bounding box. The size of its cells is given
// in kilometers like that of any projected grid, and the latlon box is not its bounding box.

BOOST_AUTO_TEST_CASE(projected_grid_by_latlon_box_and_size)
{
  T::AttributeList attributes;
  attributes.addAttribute("grid.crs",TM35FIN);
  attributes.addAttribute("grid.llbox","20,60,30,65");
  attributes.addAttribute("grid.width","11");
  attributes.addAttribute("grid.height","6");

  T::Coordinate_svec coordinates;
  uint width = 0;
  uint height = 0;
  Identification::gridDef.getGridLatLonCoordinatesByGeometry(attributes,coordinates,width,height);

  BOOST_CHECK_EQUAL(width,11U);
  BOOST_CHECK_EQUAL(height,6U);
  BOOST_REQUIRE(coordinates);
  BOOST_CHECK_EQUAL(coordinates->size(),66U);
  checkCorners(coordinates,20,60,30,65);

  // The corners are 110043,6672079 and 641428,7211811 in the projected coordinates
  BOOST_CHECK_CLOSE(attribute(attributes,"grid.cell.width"),53.1385,0.01);
  BOOST_CHECK_CLOSE(attribute(attributes,"grid.cell.height"),107.946,0.01);

  const char *bbox = attributes.getAttributeValue("grid.bbox");
  BOOST_CHECK_MESSAGE(bbox == nullptr,"the latlon box was returned as the bounding box " << bbox);
}


// The attributes returned describe the same grid when they are used again

BOOST_AUTO_TEST_CASE(projected_grid_by_latlon_box_twice)
{
  T::AttributeList attributes;
  attributes.addAttribute("grid.crs",TM35FIN);
  attributes.addAttribute("grid.llbox","20,60,30,65");
  attributes.addAttribute("grid.width","11");
  attributes.addAttribute("grid.height","6");

  T::Coordinate_svec coordinates;
  uint width = 0;
  uint height = 0;
  Identification::gridDef.getGridLatLonCoordinatesByGeometry(attributes,coordinates,width,height);

  T::Coordinate_svec again;
  Identification::gridDef.getGridLatLonCoordinatesByGeometry(attributes,again,width,height);

  BOOST_CHECK_EQUAL(width,11U);
  BOOST_CHECK_EQUAL(height,6U);
  checkCorners(again,20,60,30,65);
}


// The size of a projected grid is counted from the size of the original cells in kilometers

BOOST_AUTO_TEST_CASE(projected_grid_by_latlon_box_and_cell_size)
{
  T::AttributeList attributes;
  attributes.addAttribute("grid.crs",TM35FIN);
  attributes.addAttribute("grid.llbox","20,60,30,65");
  attributes.addAttribute("grid.original.cell.width","20");
  attributes.addAttribute("grid.original.cell.height","20");
  attributes.addAttribute("grid.original.projectionType",std::to_string(T::GridProjectionValue::PolarStereographic));

  T::Coordinate_svec coordinates;
  uint width = 0;
  uint height = 0;
  Identification::gridDef.getGridLatLonCoordinatesByGeometry(attributes,coordinates,width,height);

  // The grid is 531385 meters wide and 539732 meters high
  BOOST_CHECK_EQUAL(width,27U);
  BOOST_CHECK_EQUAL(height,27U);
  checkCorners(coordinates,20,60,30,65);
}


// A latlon grid by a latlon bounding box: the cells are in degrees, and the box is the bounding box

BOOST_AUTO_TEST_CASE(latlon_grid_by_latlon_box)
{
  T::AttributeList attributes;
  attributes.addAttribute("grid.crs","EPSG:4326");
  attributes.addAttribute("grid.llbox","20,60,30,65");
  attributes.addAttribute("grid.width","11");
  attributes.addAttribute("grid.height","6");

  T::Coordinate_svec coordinates;
  uint width = 0;
  uint height = 0;
  Identification::gridDef.getGridLatLonCoordinatesByGeometry(attributes,coordinates,width,height);

  BOOST_CHECK_EQUAL(width,11U);
  BOOST_CHECK_EQUAL(height,6U);
  checkCorners(coordinates,20,60,30,65);
  BOOST_CHECK_CLOSE(attribute(attributes,"grid.cell.width"),1.0,0.001);
  BOOST_CHECK_CLOSE(attribute(attributes,"grid.cell.height"),1.0,0.001);
  BOOST_CHECK(attributes.getAttributeValue("grid.bbox") != nullptr);

  T::Coordinate_svec again;
  Identification::gridDef.getGridLatLonCoordinatesByGeometry(attributes,again,width,height);
  checkCorners(again,20,60,30,65);
}


// A latlon grid by its bounding box only: the cells are in degrees

BOOST_AUTO_TEST_CASE(latlon_grid_by_bounding_box)
{
  T::AttributeList attributes;
  attributes.addAttribute("grid.crs","EPSG:4326");
  attributes.addAttribute("grid.bbox","20,60,30,65");
  attributes.addAttribute("grid.width","11");
  attributes.addAttribute("grid.height","6");

  T::Coordinate_svec coordinates;
  uint width = 0;
  uint height = 0;
  Identification::gridDef.getGridLatLonCoordinatesByGeometry(attributes,coordinates,width,height);

  checkCorners(coordinates,20,60,30,65);
  BOOST_CHECK_CLOSE(attribute(attributes,"grid.cell.width"),1.0,0.001);
  BOOST_CHECK_CLOSE(attribute(attributes,"grid.cell.height"),1.0,0.001);
}


// A rotated latlon grid between the corners of a latlon bounding box. Its coordinates are degrees,
// but they are not latlon coordinates: the latlon box is not its bounding box, and the
// attributes returned describe the same grid when they are used again.

BOOST_AUTO_TEST_CASE(rotated_latlon_grid_by_latlon_box)
{
  T::AttributeList attributes;
  attributes.addAttribute("grid.crs",ROTATED);
  attributes.addAttribute("grid.llbox","17.9645,56.9848,45.0119,70.0045");
  attributes.addAttribute("grid.width","72");
  attributes.addAttribute("grid.height","248");

  T::Coordinate_svec coordinates;
  uint width = 0;
  uint height = 0;
  Identification::gridDef.getGridLatLonCoordinatesByGeometry(attributes,coordinates,width,height);

  BOOST_CHECK_EQUAL(width,72U);
  BOOST_CHECK_EQUAL(height,248U);
  checkCorners(coordinates,17.9645,56.9848,45.0119,70.0045);

  // The corners are 9.6788,-1.6960 and 14.5066,15.1000 in the rotated coordinates
  BOOST_CHECK_CLOSE(attribute(attributes,"grid.cell.width"),0.068,0.1);
  BOOST_CHECK_CLOSE(attribute(attributes,"grid.cell.height"),0.068,0.1);

  const char *bbox = attributes.getAttributeValue("grid.bbox");
  BOOST_CHECK_MESSAGE(bbox == nullptr,"the latlon box was returned as the bounding box " << bbox);

  T::Coordinate_svec again;
  Identification::gridDef.getGridLatLonCoordinatesByGeometry(attributes,again,width,height);
  checkCorners(again,17.9645,56.9848,45.0119,70.0045);
}


// A rotated latlon grid by its bounding box in the rotated coordinates: the cells are in degrees

BOOST_AUTO_TEST_CASE(rotated_latlon_grid_by_bounding_box)
{
  T::AttributeList attributes;
  attributes.addAttribute("grid.crs",ROTATED);
  attributes.addAttribute("grid.bbox","9.6788,-1.696,14.5066,15.1");
  attributes.addAttribute("grid.width","72");
  attributes.addAttribute("grid.height","248");

  T::Coordinate_svec coordinates;
  uint width = 0;
  uint height = 0;
  Identification::gridDef.getGridLatLonCoordinatesByGeometry(attributes,coordinates,width,height);

  BOOST_CHECK_EQUAL(width,72U);
  BOOST_CHECK_EQUAL(height,248U);
  checkCorners(coordinates,17.9645,56.9848,45.0119,70.0045,0.001);
  BOOST_CHECK_CLOSE(attribute(attributes,"grid.cell.width"),0.068,0.1);
  BOOST_CHECK_CLOSE(attribute(attributes,"grid.cell.height"),0.068,0.1);
}


// A latlon grid around the globe. The corners of a global grid are given with longitudes in the
// range -180 ... 180: the last column of a grid starting from the prime meridian with a tenth of
// a degree between its columns is at -0.1. The rows of the grid are here from north to south.

BOOST_AUTO_TEST_CASE(latlon_grid_around_the_globe)
{
  T::AttributeList attributes;
  attributes.addAttribute("grid.crs","EPSG:4326");
  attributes.addAttribute("grid.llbox","0,90,-0.1,-90");
  attributes.addAttribute("grid.bbox","0,90,-0.1,-90");
  attributes.addAttribute("grid.width","200");
  attributes.addAttribute("grid.height","91");

  T::Coordinate_svec coordinates;
  uint width = 0;
  uint height = 0;
  Identification::gridDef.getGridLatLonCoordinatesByGeometry(attributes,coordinates,width,height);

  BOOST_CHECK_EQUAL(width,200U);
  BOOST_CHECK_EQUAL(height,91U);
  checkCorners(coordinates,0,90,-0.1,-90);

  // 359.9 degrees in 199 steps
  BOOST_CHECK_CLOSE(attribute(attributes,"grid.cell.width"),1.80854,0.001);
  BOOST_CHECK_CLOSE(attribute(attributes,"grid.cell.height"),2.0,0.001);

  // The columns go to the east around the globe
  BOOST_REQUIRE(coordinates);
  BOOST_REQUIRE_EQUAL(coordinates->size(),18200U);
  BOOST_CHECK_CLOSE((*coordinates)[1].x(),1.80854,0.001);
  BOOST_CHECK_CLOSE((*coordinates)[50].x(),90.4271,0.001);
  BOOST_CHECK_CLOSE((*coordinates)[150].x(),-88.7186,0.001);
  BOOST_CHECK_CLOSE((*coordinates)[200].y(),88.0,0.001);

  T::Coordinate_svec again;
  Identification::gridDef.getGridLatLonCoordinatesByGeometry(attributes,again,width,height);
  checkCorners(again,0,90,-0.1,-90);
  BOOST_REQUIRE(again);
  BOOST_REQUIRE_EQUAL(again->size(),18200U);
  BOOST_CHECK_CLOSE((*again)[50].x(),90.4271,0.001);
}


// A latlon grid across the antimeridian. The corners of the grid are returned with longitudes in
// the range -180 ... 180, and they describe the same grid when they are used again.

BOOST_AUTO_TEST_CASE(latlon_grid_across_the_antimeridian)
{
  T::AttributeList attributes;
  attributes.addAttribute("grid.crs","EPSG:4326");
  attributes.addAttribute("grid.llbox","170,40,190,60");
  attributes.addAttribute("grid.width","41");
  attributes.addAttribute("grid.height","21");

  T::Coordinate_svec coordinates;
  uint width = 0;
  uint height = 0;
  Identification::gridDef.getGridLatLonCoordinatesByGeometry(attributes,coordinates,width,height);

  BOOST_CHECK_EQUAL(width,41U);
  BOOST_CHECK_EQUAL(height,21U);
  checkCorners(coordinates,170,40,-170,60);
  BOOST_CHECK_CLOSE(attribute(attributes,"grid.cell.width"),0.5,0.001);
  BOOST_REQUIRE(coordinates);
  BOOST_REQUIRE_EQUAL(coordinates->size(),861U);
  BOOST_CHECK_CLOSE((*coordinates)[10].x(),175.0,0.001);
  BOOST_CHECK_CLOSE((*coordinates)[30].x(),-175.0,0.001);

  T::Coordinate_svec again;
  Identification::gridDef.getGridLatLonCoordinatesByGeometry(attributes,again,width,height);

  checkCorners(again,170,40,-170,60);
  BOOST_CHECK_CLOSE(attribute(attributes,"grid.cell.width"),0.5,0.001);
  BOOST_REQUIRE(again);
  BOOST_REQUIRE_EQUAL(again->size(),861U);
  BOOST_CHECK_CLOSE((*again)[10].x(),175.0,0.001);
  BOOST_CHECK_CLOSE((*again)[30].x(),-175.0,0.001);
}


// The corners of a latlon grid across the antimeridian given with longitudes in the range
// -180 ... 180

BOOST_AUTO_TEST_CASE(latlon_grid_across_the_antimeridian_by_normalized_corners)
{
  T::AttributeList attributes;
  attributes.addAttribute("grid.crs","EPSG:4326");
  attributes.addAttribute("grid.llbox","170,40,-170,60");
  attributes.addAttribute("grid.width","41");
  attributes.addAttribute("grid.height","21");

  T::Coordinate_svec coordinates;
  uint width = 0;
  uint height = 0;
  Identification::gridDef.getGridLatLonCoordinatesByGeometry(attributes,coordinates,width,height);

  checkCorners(coordinates,170,40,-170,60);
  BOOST_CHECK_CLOSE(attribute(attributes,"grid.cell.width"),0.5,0.001);
  BOOST_REQUIRE(coordinates);
  BOOST_REQUIRE_EQUAL(coordinates->size(),861U);
  BOOST_CHECK_CLOSE((*coordinates)[10].x(),175.0,0.001);
  BOOST_CHECK_CLOSE((*coordinates)[30].x(),-175.0,0.001);
}


// The coordinate reference system is a definition, not the name of a file or a URL to read it from

BOOST_AUTO_TEST_CASE(crs_is_a_definition)
{
  const std::string definition = "+proj=utm +zone=35 +ellps=GRS80 +units=m +no_defs";
  const std::string filename = "/tmp/smartmet-grid-files-test-" + std::to_string(getpid()) + ".prj";
  {
    std::ofstream out(filename);
    out << definition << "\n";
  }

  auto grid = [](const std::string& crs)
  {
    T::AttributeList attributes;
    attributes.addAttribute("grid.crs",crs);
    attributes.addAttribute("grid.llbox","20,60,30,65");
    attributes.addAttribute("grid.width","11");
    attributes.addAttribute("grid.height","6");
    T::Coordinate_svec coordinates;
    uint width = 0;
    uint height = 0;
    Identification::gridDef.getGridLatLonCoordinatesByGeometry(attributes,coordinates,width,height);
    return coordinates ? coordinates->size() : 0;
  };

  BOOST_CHECK_EQUAL(grid(definition),66U);
  BOOST_CHECK_THROW(grid(filename),Fmi::Exception);
  BOOST_CHECK_THROW(grid("http://127.0.0.1:1/crs"),Fmi::Exception);
  std::remove(filename.c_str());
}
