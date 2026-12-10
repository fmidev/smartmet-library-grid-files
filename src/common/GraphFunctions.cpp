#include "GraphFunctions.h"
#include <trax/Grid.h>
#include <trax/Contour.h>
#include <trax/IsolineValues.h>
#include <trax/IsobandLimits.h>
#include <trax/Smoother.h>
#include <trax/SmoothOptions.h>
#include <fmt/format.h>
#include <geos/io/WKBWriter.h>
#include <geos/version.h>
#include <macgyver/Exception.h>
#include <macgyver/FastMath.h>
#include <macgyver/Cache.h>
#include <boost/algorithm/string/replace.hpp>
#include <macgyver/Hash.h>
#include <newbase/NFmiSvgPath.h>
#include <trax/GeometryCollection.h>
#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>
#include <sstream>
#include <thread>
#include <cstdlib>
#include <iterator>
#include <optional>
#include <set>
#include <utility>
#include "GeneralFunctions.h"
#include "ImageFunctions.h"
#include "MemoryWriter.h"
#include "ShowFunction.h"
#include "InterpolationFunctions.h"
#include "Coordinate.h"
#include "Point.h"
#include "Typedefs.h"
#include "../grid/Typedefs.h"
#include <string>

class OGRCoordinateTransformation;
namespace SmartMet
{
class MemoryReader;
}

#define FUNCTION_TRACE FUNCTION_TRACE_OFF

namespace SmartMet
{

using GeometryPtr = std::shared_ptr<geos::geom::Geometry>;

namespace
{
Fmi::Cache::Cache<std::size_t, std::vector<T::Point>> gridPointsCache(300);

// Number of row-bands for parallel contouring, clamped to [1, number of cores] so contouring
// never uses more threads than there are cores. 0/1 means single-threaded.
int clampContourThreads(int threads)
{
  if (threads <= 1)
    return 1;
  unsigned int cores = std::max(1U, std::thread::hardware_concurrency());
  return std::min(threads, static_cast<int>(cores));
}
}  // namespace

class TraxGrid: public Trax::Grid
{
  public:
    TraxGrid(std::vector<float> *gridData, std::vector<T::Coordinate> *coordinates, long width, long height) : mGridData(gridData), mCoordinates(coordinates), mWidth(width), mHeight(height)
    {




    }

    std::size_t width() const override
    {
      return mWidth;
    }

    std::size_t height() const override
    {
      return mHeight;
    }

    double x(long i, long j) const override
    {
      if (mCoordinates == nullptr)
        return i;

      return (*mCoordinates)[i + mWidth * j].x();
    }

    double y(long i, long j) const override
    {
      if (mCoordinates == nullptr)
        return j;

      return (*mCoordinates)[i + mWidth * j].y();
    }

    float operator()(long i, long j) const override
    {
      T::ParamValue v = (*mGridData)[i + mWidth * j];
      if (v == ParamValueMissing)
        return NAN;

      return v;
    }

    float get(long i, long j) const
    {
      T::ParamValue v = (*mGridData)[i + mWidth * j];
      if (v == ParamValueMissing)
        return NAN;

      return v;
    }

    void set(long i, long j, float z) override
    {
      (*mGridData)[i + mWidth * j] = z;
    }

    void set(long i, long j, double x, double y)
    {
      (*mCoordinates)[i + mWidth * j].set(x, y);
    }

    // A cell is valid if its coordinates are. Missing values are not a reason to skip a
    // cell: Trax needs the cell for the isoband of missing values (NaN...NaN limits).
    bool valid(long i, long j) const override
    {
      return !std::isnan(x(i, j)) && !std::isnan(x(i + 1, j)) && !std::isnan(x(i, j + 1)) && !std::isnan(x(i + 1, j + 1)) && !std::isnan(y(i, j))
          && !std::isnan(y(i + 1, j)) && !std::isnan(y(i, j + 1)) && !std::isnan(y(i + 1, j + 1));
    }

    std::string dump(const std::string &indent) const
    {
      std::string out;
      for (long j = mHeight - 1; j >= 0; j--)
      {
        for (long i = 0; i < mWidth; i++)
        {
          if (i == 0)
            out += indent;
          else
            out += ' ';
          out += fmt::format("{}", (*this)(i, j));
        }
        out += '\n';
      }
      return out;
    }

  private:
    std::vector<float> *mGridData;
    std::vector<T::Coordinate> *mCoordinates;
    long mWidth;
    long mHeight;
};

extern void convertWkbCoordinates(MemoryReader &_memoryReader, MemoryWriter &_memoryWriter, OGRCoordinateTransformation &_transformation);

/*! \brief Comparator for sorting doubles in ascending order via qsort. */

namespace
{
int compare_points(const void *p1, const void *p2)
{
  const auto *v1 = (const double*) p1;
  const auto *v2 = (const double*) p2;

  if (*v1 < *v2)
    return -1;

  if (*v1 > *v2)
    return 1;

  return 0;
}



/*! \brief Packs a grid point into a set key. Points outside the grid may have negative coordinates, convertToGridPoints() leaves them out. */

UInt64 pointKey(int x, int y)
{
  return (C_UINT64(static_cast<uint32_t>(y)) << 32) | static_cast<uint32_t>(x);
}



/*! \brief Adds integer grid points along the given line segment into the supplied set. */

void addLine(double x1, double y1, double x2, double y2, std::set<UInt64> &cList)
{
  try
  {
    if (y2 < y1)
    {
      double tx = x1;
      double ty = y1;
      x1 = x2;
      y1 = y2;
      x2 = tx;
      y2 = ty;
    }

    if (x1 == x2 && (x1 - round(x1)) == 0)
    {
      int yStart = C_INT(std::lround(y1));
      if ((y1 - yStart) > 0)
        yStart++;

      int yEnd = Fmi::floor(y2);

      for (int y = yStart; y <= yEnd; y++)
      {
        UInt64 p = pointKey(C_INT(x1),y);
        //if (cList.find(p) == cList.end())
        cList.insert(p);
      }

      return;
    }

    if (y1 == y2 && (y1 - round(y1)) == 0)
    {
      if (x2 < x1)
      {
        double tx = x1;
        x1 = x2;
        x2 = tx;
      }

      int xStart = C_INT(std::lround(x1));
      if ((x1 - xStart) > 0)
        xStart++;

      int xEnd = C_INT(Fmi::floor(x2));

      for (int x = xStart; x <= xEnd; x++)
      {
        UInt64 p = pointKey(x,C_INT(std::lround(y1)));
        //if (cList.find(p) == cList.end())
        cList.insert(p);
      }

      return;
    }

    double dy = (y2 - y1);
    double dx = (x2 - x1);

    double dd = dx / dy;

    int yStart = C_INT(std::lround(y1));
    if ((y1 - yStart) > 0)
      yStart++;

    int yEnd = C_INT(Fmi::floor(y2));

    for (int y = yStart; y < yEnd; y++)
    {
      double diff = C_DOUBLE(y)- y1;
      double xx = x1 + diff * dd;

      if ((xx - C_INT(xx)) == 0)
      {
        UInt64 p = pointKey(C_INT(xx),y);
        //if (cList.find(p) == cList.end())
        cList.insert(p);
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}



/*! \brief Adds the polygon point coordinates into the hash. */

void hashPolygonPoints(std::size_t& hash, const T::Coordinate_vec &polygonPoints)
{
  uint numOfPoints = polygonPoints.size();
  for (uint t = 0; t < numOfPoints; t++)
  {
    Fmi::hash_merge(hash, polygonPoints[t].x());
    Fmi::hash_merge(hash, polygonPoints[t].y());
  }
}



/*! \brief Closes the polygon (if the last point is not the first point) and adds the points
    below the polygon edges. Returns the number of polygon points. */

uint closePolygonAndAddEdges(T::Coordinate_vec &polygonPoints, std::set<UInt64> &cList)
{
  uint numOfPoints = polygonPoints.size();

  // It the last polygon point is not same than the first point, then we should add it to the list.

  if (polygonPoints[0].x() != polygonPoints[numOfPoints - 1].x() || polygonPoints[0].y() != polygonPoints[numOfPoints - 1].y())
  {
    polygonPoints.emplace_back(polygonPoints[0]);
    numOfPoints++;
  }

  for (uint t = 1; t < numOfPoints; t++)
  {
    addLine(polygonPoints[t - 1].x(), polygonPoints[t - 1].y(), polygonPoints[t].x(), polygonPoints[t].y(), cList);
  }
  return numOfPoints;
}



/*! \brief Updates the row range of the polygon. */

void updateYRange(const T::Coordinate_vec &polygonPoints, int &minY, int &maxY)
{
  for (const auto& polygonPoint : polygonPoints)
  {
    double yp = round(polygonPoint.y());

    if (yp < minY)
      minY = C_INT(yp);

    if (yp > maxY)
      maxY = C_INT(yp);
  }
}



/*! \brief Adds the x-coordinates where the polygon edges cross the row. */

void addScanlineNodes(const T::Coordinate_vec &polygonPoints, int cnt, int y, std::vector<double> &nodeX, int &nodes)
{
  int j = cnt - 1;
  for (int i = 0; i < cnt; i++)
  {
    double xi = polygonPoints[i].x();
    double yi = polygonPoints[i].y();

    double xj = polygonPoints[j].x();
    double yj = polygonPoints[j].y();

    auto dy = C_DOUBLE(y);

    if ((yi < dy && yj >= dy) || (yj < dy && yi >= dy))
    {
      auto xx = C_DOUBLE(xi + (y - yi) / (yj - yi) * (xj - xi));
      if (nodes >= C_INT(nodeX.size()))
        nodeX.resize(2 * nodeX.size());
      nodeX[nodes++] = C_DOUBLE(xx);
    }
    j = i;
  }
}



/*! \brief Adds the grid points between the node pairs of the row. */

void addScanlineSpans(std::vector<double> &nodeX, int nodes, int minX, int maxX, int y, std::set<UInt64> &cList)
{
  for (int i = 0; i < nodes; i += 2)
  {
    if (nodeX[i] >= maxX || (i + 1) >= nodes)
      break;

    if (nodeX[i + 1] > minX)
    {
      nodeX[i] = std::max<__gnu_cxx::__alloc_traits<class std::allocator<double> >::value_type>(nodeX[i], minX);

      nodeX[i + 1] = std::min<__gnu_cxx::__alloc_traits<class std::allocator<double> >::value_type>(nodeX[i + 1], maxX);

      int xStart = C_INT(nodeX[i]);
      int xEnd = C_INT(nodeX[i + 1]);

      if ((nodeX[i] - xStart) > 0)
        xStart++;

      if ((xEnd - nodeX[i + 1]) > 0)
        xEnd--;

      for (int x = xStart; x <= xEnd; x++)
      {
        UInt64 p = pointKey(x,y);
        //if (cList.find(p) == cList.end())
        cList.insert(p);
      }
    }
  }
}



/*! \brief Converts the point keys into grid points. The polygon edges are not clipped, so the points outside the grid are left out here. */

void convertToGridPoints(const std::set<UInt64> &cList, int gridWidth, int gridHeight, std::vector<T::Point> &gridPoints)
{
  for (unsigned long it : cList)
  {
    int y = C_INT(it >> 32);
    int x = C_INT(it & 0xFFFFFFFF);

    if (x >= 0  &&  x < gridWidth  &&  y >= 0  &&  y < gridHeight)
      gridPoints.emplace_back(x, y);
  }
}
}  // namespace



/*! \brief Returns all grid points that lie inside or on the given polygon. */

void getPointsInsidePolygon(int gridWidth, int gridHeight, T::Coordinate_vec &polygonPoints, std::vector<T::Point> &gridPoints)
{
  try
  {
    uint numOfPoints = polygonPoints.size();
    if (numOfPoints == 0)
      return;

    std::size_t hash = 0;
    Fmi::hash_merge(hash, gridWidth);
    Fmi::hash_merge(hash, gridHeight);

    hashPolygonPoints(hash, polygonPoints);

    auto it = gridPointsCache.find(hash);
    if (it)
    {
      gridPoints = *it;
      return;
    }

    std::set<UInt64> cList;

    // It the last polygon point is not same than the first point, then we should add it to the list.

    // Adding points that are below the polygon line.

    numOfPoints = closePolygonAndAddEdges(polygonPoints, cList);

    // Adding points that are inside the polygon line.

    int maxY = 0;
    int minY = gridHeight - 1;
    int minX = 0;
    int maxX = gridWidth - 1;

    updateYRange(polygonPoints, minY, maxY);

    minY = std::max(minY, 0);

    if (maxY >= gridHeight)
      maxY = gridHeight - 1;

    std::vector<double> nodeX(10000, 0.0);

    for (int y = minY; y <= maxY; y++)
    {
      int nodes = 0;
      addScanlineNodes(polygonPoints, numOfPoints, y, nodeX, nodes);

      qsort(nodeX.data(), nodes, sizeof(double), compare_points);

      addScanlineSpans(nodeX, nodes, minX, maxX, y, cList);
    }

    // Converting the list to the actual PointList.

    convertToGridPoints(cList, gridWidth, gridHeight, gridPoints);

    gridPointsCache.insert(hash, gridPoints);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Returns all grid points that lie inside or on any polygon in the given polygon path. */

void getPointsInsidePolygonPath(int gridWidth, int gridHeight, T::Polygon_vec &polygonPath, std::vector<T::Point> &gridPoints)
{
  try
  {
    if (polygonPath.empty())
      return;

    std::size_t hash = 0;
    Fmi::hash_merge(hash, gridWidth);
    Fmi::hash_merge(hash, gridHeight);
    for (auto& polygonPoints : polygonPath)
      hashPolygonPoints(hash, polygonPoints);

    auto it = gridPointsCache.find(hash);
    if (it)
    {
      gridPoints = *it;
      return;
    }

    std::set<UInt64> cList;

    int minY = gridHeight - 1;
    int maxY = 0;
    int minX = 0;
    int maxX = gridWidth - 1;
    std::vector<double> nodeX(10000, 0.0);

    for (auto& polygonPoints : polygonPath)
    {
      if (!polygonPoints.empty())
      {
        // Adding points that are below the polygon line.

        closePolygonAndAddEdges(polygonPoints, cList);

        // Adding points that are inside the polygon line.

        updateYRange(polygonPoints, minY, maxY);
      }
    }

    minY = std::max(minY, 0);

    if (maxY >= gridHeight)
      maxY = gridHeight - 1;

    //  Loop through the rows of the image.
    for (int y = minY; y <= maxY; y++)
    {
      //  Build a list of nodes.
      int nodes = 0;
      for (auto& polygonPoints : polygonPath)
      {
        if (polygonPoints.size() >= 200000)
          throw Fmi::Exception(BCP, "Not enough space for the point list!", nullptr);

        addScanlineNodes(polygonPoints, polygonPoints.size(), y, nodeX, nodes);
      }
      qsort(nodeX.data(), nodes, sizeof(double), compare_points);

      //  Fill the pixels between node pairs.

      addScanlineSpans(nodeX, nodes, minX, maxX, y, cList);
    }

    // Converting the list to the actual PointList.

    convertToGridPoints(cList, gridWidth, gridHeight, gridPoints);

    gridPointsCache.insert(hash, gridPoints);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Returns all grid points whose distance from the given origin is within the radius. */

void getPointsInsideCircle(int gridWidth, int gridHeight, double origoX, double origoY, double radius, std::vector<T::Point> &gridPoints)
{
  try
  {
    double x1 = origoX - radius;
    double y1 = origoY - radius;
    double x2 = origoX + radius;
    double y2 = origoY + radius;

    double rr = radius * radius;

    x1 = std::max<double>(x1, 0);

    y1 = std::max<double>(y1, 0);

    if (x2 >= gridWidth)
      x2 = gridWidth - 1;

    if (y2 >= gridHeight)
      y2 = gridHeight - 1;

    int xx1 = C_INT(x1);
    int xx2 = C_INT(x2);
    int yy1 = C_INT(y1);
    int yy2 = C_INT(y2);

    for (int y = yy1; y <= yy2; y++)
    {
      double dy = C_DOUBLE(y)-origoY;
      for (int x=xx1; x<=xx2; x++)
      {
        double dx = C_DOUBLE(x)-origoX;
        double r2 = dx*dx + dy*dy;

        if (r2 <= rr)
        {
          // Point is inside the circle.
          gridPoints.emplace_back(x,y);
        }
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}



/*! \brief Returns the total number of points across all polygons in the path. */

std::size_t getPolygonPathLength(const T::Polygon_vec &polygonPath)
{
  try
  {
    std::size_t s = 0;
    for (const auto& coordinates : polygonPath)
    {
      s = s + coordinates.size();
    }
    return s;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Flattens a polygon path into a single vector of coordinates. */

void convertToPointVector(T::Polygon_vec &polygonPath, T::Coordinate_vec &polygonPoints)
{
  try
  {
    for (auto& coordinates : polygonPath)
    {
      for (auto cc = coordinates.begin(); cc != coordinates.end(); ++cc)
        polygonPoints.emplace_back(*cc);
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Converts an SVG path into a polygon path of coordinate rings. */

void convertSvgPathToPolygonPath(const NFmiSvgPath &svgPath, T::Polygon_vec &polygonPath)
{
  try
  {
    T::Coordinate_vec polygonPoints;

    for (const auto& it : svgPath)
    {
      switch (it.itsType)
      {
        case NFmiSvgPath::kElementMoveto:
          if (!polygonPoints.empty())
          {
            polygonPath.emplace_back(polygonPoints);
            polygonPoints.clear();
          }
          polygonPoints.emplace_back(it.itsX, it.itsY);
          break;

        case NFmiSvgPath::kElementClosePath:
          if (!polygonPoints.empty())
          {
            int t = C_INT(polygonPoints.size())-1;
            if (t > 0 && (polygonPoints[0].x() != polygonPoints[t].x() || polygonPoints[0].y() != polygonPoints[t].y()))
              polygonPoints.emplace_back(polygonPoints[0]);

            polygonPath.emplace_back(polygonPoints);
            polygonPoints.clear();
          }

          polygonPoints.clear();
          break;

          case NFmiSvgPath::kElementLineto:
          polygonPoints.emplace_back(it.itsX,it.itsY);
          break;

          case NFmiSvgPath::kElementNotValid:
          return;
        }
      }
    if (!polygonPoints.empty())
      polygonPath.emplace_back(polygonPoints);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Converts a WKT multipolygon textual representation into an SVG path string. */

std::string convertWktMultiPolygonToSvgString(const std::string &wktString)
{
  try
  {
    std::string svgString = wktString;
    boost::algorithm::replace_all(svgString, "MULTIPOLYGON ", "");
    boost::algorithm::replace_all(svgString, "POLYGON ", "");
    boost::algorithm::replace_all(svgString, "),(", " Z M ");
    boost::algorithm::replace_all(svgString, ",", " L ");
    boost::algorithm::replace_all(svgString, "(", "");
    boost::algorithm::replace_all(svgString, ")", "");
    svgString.insert(0, "\"M ");
    svgString.append(" Z\"\n");

    return svgString;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Converts a WKT multipolygon string into an NFmiSvgPath object. */

void convertWktMultipolygonToSvgPath(const std::string &wktString, NFmiSvgPath &svgPath)
{
  try
  {
    std::string svgString = convertWktMultiPolygonToSvgString(wktString);
    std::stringstream svgStringStream(svgString);

    svgPath.Read(svgStringStream);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Converts a WKT multipolygon string into a polygon path of coordinate rings. */

void convertWktMultipolygonToPolygonPath(const std::string &wktString, T::Polygon_vec &polygonPath)
{
  try
  {
    std::string svgString = convertWktMultiPolygonToSvgString(wktString);
    std::stringstream svgStringStream(svgString);

    NFmiSvgPath svgPath;
    svgPath.Read(svgStringStream);
    convertSvgPathToPolygonPath(svgPath, polygonPath);
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Computes the intersection point of two infinite lines defined by their endpoints. */

namespace
{
bool getLineIntersection(double ax1, double ay1, double ax2, double ay2, double bx1, double by1, double bx2, double by2, double &x, double &y)
{
  try
  {
    if (ax1 == ax2 && ay1 == ay2)
      return false; // Undefined line a

    if (bx1 == bx2 && by1 == by2)
      return false; // Undefined line b

    //  Translate the lines so that point x1,y1 is on the origin.

    ax2 -= ax1;
    ay2 -= ay1;
    bx1 -= ax1;
    by1 -= ay1;
    bx2 -= ax1;
    by2 -= ay1;

    double da = sqrt(ax2 * ax2 + ay2 * ay2);
    double aCos = ax2 / da;
    double aSin = ay2 / da;
    double newX = bx1 * aCos + by1 * aSin;

    by1 = by1 * aCos - bx1 * aSin;
    bx1 = newX;
    newX = bx2 * aCos + by2 * aSin;
    by2 = by2 * aCos - bx2 * aSin;
    bx2 = newX;

    if (by1 == by2)
      return false;  // The lines are parallel

    double pos = bx2 + (bx1 - bx2) * by2 / (by2 - by1);

    x = ax1 + pos * aCos;
    y = ay1 + pos * aSin;

    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Computes the intersection point of two line segments given as coordinate pairs. */

bool getLineIntersection(std::pair<T::Coordinate, T::Coordinate> line1, std::pair<T::Coordinate, T::Coordinate> line2, T::Coordinate &intersection)
{
  try
  {
    double ix = 0;
    double iy = 0;

    bool res = getLineIntersection(line1.first.x(), line1.first.y(), line1.second.x(), line1.second.y(), line2.first.x(), line2.first.y(), line2.second.x(), line2.second.y(), ix,
        iy);
    if (res)
      intersection.set(ix, iy);
    return res;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Computes the perpendicular offset for enlarging a polygon edge outward. */

void getPointMovement(double x1, double y1, double x2, double y2, double areaExtensionX, double areaExtensionY, double &mx, double &my)
{
  try
  {
    double PI = 3.1415927;

    double dx = fabs(x2 - x1);
    double dy = fabs(y2 - y1);

    double a = atan(dx / dy);
    double b = PI / 2 - a;

    double areaExtension_y = cos(b) * areaExtensionY;
    double areaExtension_x = sin(b) * areaExtensionX;

    if (x1 == x2)
    {
      if (y1 > y2)
      {
        mx = areaExtensionX;
        my = 0;
        return;
      }
      mx = -areaExtensionX;
      my = 0;
      return;
    }

    if (y1 == y2)
    {
      if (x1 > x2)
      {
        mx = 0;
        my = -areaExtensionY;
        return;
      }
      mx = 0;
      my = areaExtensionY;
      return;
    }

    if (x1 < x2)
    {
      if (y1 > y2)
      {
        mx = areaExtension_x;
        my = areaExtension_y;
        return;
      }
      mx = -areaExtension_x;
      my = areaExtension_y;
      return;
    }

    if (x1 > x2)
    {
      if (y1 > y2)
      {
        mx = areaExtension_x;
        my = -areaExtension_y;
        return;
      }
      mx = -areaExtension_x;
      my = -areaExtension_y;
      return;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Computes the perpendicular offset for enlarging a polygon edge in the reverse direction. */

void getPointMovementRev(double x1, double y1, double x2, double y2, double areaExtensionX, double areaExtensionY, double &mx, double &my)
{
  try
  {
    double PI = 3.1415927;

    double dx = fabs(x2 - x1);
    double dy = fabs(y2 - y1);

    double a = atan(dx / dy);
    double b = PI / 2 - a;

    double areaExtension_y = cos(b) * areaExtensionY;
    double areaExtension_x = sin(b) * areaExtensionX;

    if (x1 == x2)
    {
      if (y1 > y2)
      {
        mx = -areaExtensionX;
        my = 0;
        return;
      }
      mx = areaExtensionX;
      my = 0;
      return;
    }

    if (y1 == y2)
    {
      if (x1 > x2)
      {
        mx = 0;
        my = areaExtensionY;
        return;
      }
      mx = 0;
      my = -areaExtensionY;
      return;
    }

    if (x1 < x2)
    {
      if (y1 > y2)
      {
        mx = -areaExtension_x;
        my = -areaExtension_y;
        return;
      }
      mx = areaExtension_x;
      my = -areaExtension_y;
      return;
    }

    if (x1 > x2)
    {
      if (y1 > y2)
      {
        mx = -areaExtension_x;
        my = areaExtension_y;
        return;
      }
      mx = areaExtension_x;
      my = areaExtension_y;
      return;
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}
}  // namespace



/*! \brief Enlarges a polygon by the given offsets, expanding outward or inward depending on the rev flag. */

T::Coordinate_vec getEnlargedPolygon(T::Coordinate_vec &oldCoordinates, double areaExtensionX, double areaExtensionY, bool rev)
{
  try
  {
    T::Coordinate_vec newCoordinates;

    std::vector<std::pair<T::Coordinate, T::Coordinate>> tmpLines;
    int points = C_INT(oldCoordinates.size());
    for (int t = 0; t < points - 1; t++)
    {
      auto p1 = oldCoordinates[t];
      auto p2 = oldCoordinates[t + 1];

      double mx = 0;
      double my = 0;

      if (rev)
        getPointMovementRev(p1.x(), p1.y(), p2.x(), p2.y(), areaExtensionX, areaExtensionY, mx, my);
      else
        getPointMovement(p1.x(), p1.y(), p2.x(), p2.y(), areaExtensionX, areaExtensionY, mx, my);

      T::Coordinate n1(p1.x() + mx, p1.y() + my);
      T::Coordinate n2(p2.x() + mx, p2.y() + my);

      tmpLines.emplace_back(n1, n2);
    }

    int lines = C_INT(tmpLines.size());
    for (int t = 0; t < lines; t++)
    {
      T::Coordinate point;
      if ((t + 1) < lines)
      {
        if (getLineIntersection(tmpLines[t], tmpLines[t + 1], point))
          newCoordinates.emplace_back(point);
      }
      else
      {
        if (getLineIntersection(tmpLines[t], tmpLines[0], point))
        {
          newCoordinates.emplace_back(point);
          newCoordinates.insert(newCoordinates.begin(), point);
        }
      }
    }

    return newCoordinates;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Returns the total perimeter length of the polygon defined by the given coordinates. */

namespace
{
double getPolygonLen(T::Coordinate_vec &coordinates)
{
  try
  {
    int points = C_INT(coordinates.size());
    double len = 0;
    for (int t = 0; t < points - 1; t++)
    {
      auto p1 = coordinates[t];
      auto p2 = coordinates[t + 1];

      double dx = p2.x() - p1.x();
      double dy = p2.y() - p1.y();

      len = len + sqrt(dx * dx + dy * dy);
    }
    return len;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}
}  // namespace



/*! \brief Enlarges a polygon by the given offsets, automatically picking the direction that grows the perimeter. */

T::Coordinate_vec getEnlargedPolygon(T::Coordinate_vec &oldCoordinates, double areaExtensionX, double areaExtensionY)
{
  try
  {
    std::vector<T::Coordinate> newCoordinates;

    double oldLen = getPolygonLen(oldCoordinates);
    newCoordinates = getEnlargedPolygon(oldCoordinates, areaExtensionX, areaExtensionY, false);
    double newLen = getPolygonLen(newCoordinates);

    if (areaExtensionX > 0 && newLen < oldLen)
      return getEnlargedPolygon(oldCoordinates, areaExtensionX, areaExtensionY, true);

    if (areaExtensionX < 0 && newLen > oldLen)
      return getEnlargedPolygon(oldCoordinates, areaExtensionX, areaExtensionY, true);

    return newCoordinates;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Enlarges every polygon in the given polygon path by the specified offsets. */

T::Polygon_vec getEnlargedPolygonPath(T::Polygon_vec &oldPath, double areaExtensionX, double areaExtensionY)
{
  try
  {
    T::Polygon_vec newPath;

    for (auto& coordinates : oldPath)
    {
      T::Coordinate_vec newCoordinates = getEnlargedPolygon(coordinates, areaExtensionX, areaExtensionY);
      newPath.emplace_back(newCoordinates);
    }
    return newPath;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



namespace
{
/*!
 * \brief Fills missing cells next to valid ones with the mean of their valid neighbours,
 *        theAmount times, as the extrapolation of the contour engine. Edge neighbours, then
 *        corner neighbours if no edge neighbour is valid.
 */

void extrapolate(std::vector<float> &values, int width, int height, int theAmount)
{
  auto missing = [](float v) { return v == ParamValueMissing || std::isnan(v); };
  auto tmp = values;
  for (int k = 0; k < theAmount; k++)
  {
    for (int j = 0; j < height; j++)
      for (int i = 0; i < width; i++)
      {
        if (!missing(tmp[j * width + i]))
          continue;
        float sum = 0;
        int count = 0;
        auto add = [&](int x, int y)
        {
          if (x < 0 || y < 0 || x >= width || y >= height)
            return;
          float v = values[y * width + x];
          if (!missing(v))
          {
            sum += v;
            count++;
          }
        };
        add(i - 1, j);
        add(i + 1, j);
        add(i, j - 1);
        add(i, j + 1);
        if (count == 0)
        {
          add(i - 1, j - 1);
          add(i - 1, j + 1);
          add(i + 1, j - 1);
          add(i + 1, j + 1);
        }
        if (count > 0)
          tmp[j * width + i] = sum / count;
      }
    values = tmp;
  }
}
}  // namespace



/*! \brief Reads the contouring options of a query from its contour.* attributes. */

ContourOptions getContourOptions(const T::AttributeList &attributeList)
{
  try
  {
    ContourOptions options;
    auto flag = [&](const char *name, bool &value)
    {
      const char *str = attributeList.getAttributeValue(name);
      if (str != nullptr)
        value = (toInt32(str) != 0);
    };
    auto number = [&](const char *name, int &value)
    {
      const char *str = attributeList.getAttributeValue(name);
      if (str != nullptr)
        value = toInt32(str);
    };

    number("contour.subdivide", options.subdivide);
    number("contour.threads", options.threads);
    number("contour.extrapolation", options.extrapolation);
    flag("contour.closedRange", options.closedRange);
    flag("contour.strict", options.strict);
    flag("contour.validate", options.validate);
    flag("contour.desliver", options.desliver);

    // The Trax grid smoother, active only when a method is given
    const char *method = attributeList.getAttributeValue("contour.smooth.method");
    if (method != nullptr)
    {
      auto &so = options.smoothOptions;
      so.method = Trax::to_smooth_method(method);
      const char *str = nullptr;
      if ((str = attributeList.getAttributeValue("contour.smooth.radius")) != nullptr)
        so.radius = toInt32(str);
      if ((str = attributeList.getAttributeValue("contour.smooth.passes")) != nullptr)
        so.passes = toInt32(str);
      if ((str = attributeList.getAttributeValue("contour.smooth.degree")) != nullptr)
        so.degree = toInt32(str);
      if ((str = attributeList.getAttributeValue("contour.smooth.boundary")) != nullptr)
        so.boundary = Trax::to_smooth_boundary(str);
      if ((str = attributeList.getAttributeValue("contour.smooth.morphology")) != nullptr)
        so.morphology = Trax::to_morphology_op(str);
      if ((str = attributeList.getAttributeValue("contour.smooth.preserve_missing")) != nullptr)
        so.preserve_missing = (toInt32(str) != 0);
    }
    return options;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Computes isolines (the original interface). */

void getIsolines(std::vector<float> &gridData, T::Coordinate_vec *coordinates, int width, int height, std::vector<float> &contourValues, short interpolationMethod,
    size_t /*smooth_size*/, size_t /*smooth_degree*/, T::ByteData_vec &contours, int subdivide, int threads, const Trax::SmoothOptions &smoothOptions)
{
  ContourOptions options;
  options.subdivide = subdivide;
  options.threads = threads;
  options.smoothOptions = smoothOptions;
  getIsolines(gridData, coordinates, width, height, contourValues, interpolationMethod, contours, options);
}



/*! \brief Computes isobands (the original interface). */

void getIsobands(std::vector<float> &gridData, std::vector<T::Coordinate> *coordinates, int width, int height, std::vector<float> &contourLowValues,
    std::vector<float> &contourHighValues, short interpolationMethod, size_t /*smooth_size*/, size_t /*smooth_degree*/, T::ByteData_vec &contours, int subdivide, int threads, const Trax::SmoothOptions &smoothOptions)
{
  ContourOptions options;
  options.subdivide = subdivide;
  options.threads = threads;
  options.smoothOptions = smoothOptions;
  getIsobands(gridData, coordinates, width, height, contourLowValues, contourHighValues, interpolationMethod, contours, options);
}



/*! \brief Computes isolines for the given grid values and returns them as WKB-encoded contours. */

void getIsolines(std::vector<float> &gridData, T::Coordinate_vec *coordinates, int width, int height, std::vector<float> &contourValues, short interpolationMethod,
    T::ByteData_vec &contours, const ContourOptions &options)
{
  try
  {
    size_t sz = gridData.size();
    size_t requiredSize = width * height;
    size_t csz = 0;
    if (coordinates)
      csz = coordinates->size();

    // Without coordinates the grid coordinates are used
    if (sz == 0 || sz != requiredSize || (coordinates != nullptr && sz != csz))
      return;

    Trax::Contour contourer;
    contourer.interpolation((Trax::InterpolationType) interpolationMethod);
    contourer.subdivide(options.subdivide);
    contourer.threads(clampContourThreads(options.threads));
    contourer.strict(options.strict);
    contourer.validate(options.validate);
    contourer.desliver(options.desliver);

    // Extrapolation fills missing cells next to the data, on a copy of the values
    std::vector<float> extrapolated;
    std::vector<float> *values = &gridData;
    if (options.extrapolation > 0)
    {
      extrapolated = gridData;
      extrapolate(extrapolated, width, height, options.extrapolation);
      values = &extrapolated;
    }

    auto grid = std::make_shared<TraxGrid>(values, coordinates, width, height);

    // Optionally smooth the grid before contouring. Trax::smooth returns a new
    // grid sharing the source geometry; an inactive (default) option is a no-op.
    std::shared_ptr<const Trax::Grid> input = grid;
    if (options.smoothOptions.active())
      input = Trax::smooth(grid, options.smoothOptions);

    Trax::IsolineValues isolineValues;
    for (float & contourValue : contourValues)
      isolineValues.add(contourValue);

    auto result = contourer.isolines(*input, isolineValues);

    //ImagePaint paint(3600,1800,0xFFFFFF,0xFF0000,0x0000FF,false,false);
    if (!result.empty())
    {
      for (auto& g : result)
      {
        std::ostringstream out;
        g.wkb(out);
        const auto &wkb = out.str();
        size_t size = wkb.length();

        T::ByteData wkbData;
        if (size > 0)
        {
          const auto &wkb = out.str();
          auto *data = reinterpret_cast<unsigned char*>(const_cast<char*>(wkb.c_str()));

          //paint.paintWkb(1,1,0,0,data,size);

          wkbData.reserve(size);
          for (size_t t = 0; t < size; t++)
            wkbData.emplace_back(data[t]);
        }
        contours.emplace_back(wkbData);
      }
    }

    //paint.saveJpgImage("/tmp/TEST.jpg");
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Computes isobands for the given grid values and returns them as WKB-encoded contours. */

void getIsobands(std::vector<float> &gridData, std::vector<T::Coordinate> *coordinates, int width, int height, std::vector<float> &contourLowValues,
    std::vector<float> &contourHighValues, short interpolationMethod, T::ByteData_vec &contours, const ContourOptions &options)
{
  try
  {
    size_t sz = gridData.size();
    size_t requiredSize = width * height;
    size_t csz = 0;
    if (coordinates)
      csz = coordinates->size();

    // Without coordinates the grid coordinates are used
    if (sz == 0 || sz != requiredSize || (coordinates != nullptr && sz != csz))
      return;

    Trax::Contour contourer;
    contourer.interpolation((Trax::InterpolationType) interpolationMethod);
    contourer.subdivide(options.subdivide);
    contourer.threads(clampContourThreads(options.threads));
    contourer.strict(options.strict);
    contourer.validate(options.validate);
    contourer.desliver(options.desliver);

    // Extrapolation fills missing cells next to the data, on a copy of the values
    std::vector<float> extrapolated;
    std::vector<float> *values = &gridData;
    if (options.extrapolation > 0)
    {
      extrapolated = gridData;
      extrapolate(extrapolated, width, height, options.extrapolation);
      values = &extrapolated;
    }

    auto grid = std::make_shared<TraxGrid>(values, coordinates, width, height);

    // Optionally smooth the grid before contouring. Trax::smooth returns a new
    // grid sharing the source geometry; an inactive (default) option is a no-op.
    std::shared_ptr<const Trax::Grid> input = grid;
    if (options.smoothOptions.active())
      input = Trax::smooth(grid, options.smoothOptions);

    // Whether the last isoband includes its upper limit (lolimit <= x <= hilimit), as the
    // closed_range setting of the WMS plugin and the contour engine
    contourer.closed_range(options.closedRange);

    Trax::IsobandLimits limits;

    uint cnt = contourLowValues.size();
    for (uint t = 0; t < cnt; t++)
      limits.add(contourLowValues[t], contourHighValues[t]);

    auto result = contourer.isobands(*input, limits);

#if 0
    width = width*2;
    height = height*2;

    bool autoscale = true;
    double ww = width;
    double hh = height;
    double dx = 0;
    double dy = 0;
    double ss = 1;

    ImagePaint paint(width,height,0xFFFFFF,0xFF0000,0x0000FF,false,true);
    if (result.size() > 0)
    {
      double tminX = 0, tminY = 0, tmaxX = 0, tmaxY = 0;
      if (autoscale)
      {
        tminX = 1000000000;
        tminY = 1000000000;
        tmaxX = -1000000000;
        tmaxY = -1000000000;

        std::ostringstream out;

        for (auto g = result.begin(); g != result.end(); ++g)
        {
          g->wkb(out);
          const auto &wkb = out.str();
          unsigned char *data = reinterpret_cast<unsigned char *>(const_cast<char *>(wkb.c_str()));
          size_t size = wkb.length();

          double minX = 0, minY = 0, maxX = 0, maxY = 0;
          paint.countPaintWkbArea(data,size,minX,minY,maxX,maxY);


          if (minX < tminX)
            tminX = minX;

          if (minY < tminY)
            tminY = minY;

          if (maxX > tmaxX)
            tmaxX = maxX;

          if (maxY > tmaxY)
            tmaxY = maxY;
        }
      }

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

      ImagePaint ipaint(width,height,0xFFFFFF,0xFF0000,0x0000FF,false,true);

      uint c = 0;
      for (auto g = result.begin(); g != result.end(); ++g)
      {
        std::ostringstream out;

        g->wkb(out);
        const auto &wkb = out.str();
        size_t size = wkb.length();

        if (size > 0)
        {
          unsigned char *data = reinterpret_cast<unsigned char *>(const_cast<char *>(wkb.c_str()));

          uint fillCol = (rand() << 8) + rand();
          ipaint.setDrawColor(fillCol);
          ipaint.setFillColor(fillCol);

          ipaint.paintWkb(ss, ss, dx+10/ss, dy+10/ss,data,size);
        }
/*
        std::string filename = fmt::format("/tmp/TEST_{:04d}.jpg",c);
        ipaint.saveJpgImage(filename);
        c++;
        */
      }
      ipaint.saveJpgImage("/tmp/TEST.jpg");
    }

#endif

    if (!result.empty())
    {
      for (auto& g : result)
      {
        std::ostringstream out;

        g.wkb(out);
        const auto &wkb = out.str();
        size_t size = wkb.length();

        T::ByteData wkbData;
        if (size > 0)
        {
          const auto &wkb = out.str();
          auto *data = reinterpret_cast<unsigned char*>(const_cast<char*>(wkb.c_str()));

          wkbData.reserve(size);
          for (size_t t = 0; t < size; t++)
            wkbData.emplace_back(data[t]);
        }
        contours.emplace_back(wkbData);
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Computes the intersection point of two lines defined by four endpoint coordinates. */

bool getLineIntersectionPoint(double x1, double y1, double x2, double y2, double x3, double y3, double x4, double y4, double &x, double &y)
{
  try
  {
    //printf("getLineIntersectionPoint(%f,%f - %f,%f    %f,%f - %f,%f\n",x1,y1,x2,y2,x3,y3,x4,y4);

    // Truncated as doubles, since the slopes can be infinite or out of the int range
    double k1 = std::trunc(10000 * (x2 - x1) / (y2 - y1));
    double k2 = std::trunc(10000 * (x4 - x3) / (y4 - y3));
    if (k1 == k2)  // No intersection
      return false;

    double a = (x1 * y2 - y1 * x2);
    double b = (x3 * y4 - y3 * x4);
    double c = ((x1 - x2) * (y3 - y4) - (y1 - y2) * (x3 - x4));

    x = (a * (x3 - x4) - (x1 - x2) * b) / c;
    y = (a * (y3 - y4) - (y1 - y2) * b) / c;

    //printf("*** getLineIntersectionPoint(%f,%f - %f,%f    %f,%f - %f,%f     %f,%f\n",x1,y1,x2,y2,x3,y3,x4,y4,x,y);

    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



namespace
{
/*! \brief Finds the point where the direction line leaves the current grid cell. The crossing
    must stay on the same row (left/right) or on the same column (up/down). */

bool nextCellCrossing(double a, double x1, double y1, double x2, double y2, double xo, double yo, double &ix, double &iy)
{
  bool sec = false;
  if (a >= 0 && a < 180)
  {
    // Right
    sec = getLineIntersectionPoint(x1, y1, x2, y2, xo + 1.001, 0, xo + 1.001, 10, ix, iy);
    if (sec && (int) iy == (int) y1)
      return true;

    if (a >= 0 && a < 90)
    {
      // Top
      sec = getLineIntersectionPoint(x1, y1, x2, y2, 0, yo - 0.001, 10, yo - 0.001, ix, iy);
      return (sec && (int) ix == (int) x1);
    }

    // Down
    sec = getLineIntersectionPoint(x1, y1, x2, y2, 0, yo + 1.001, 10, yo + 1.001, ix, iy);
    return (sec && (int) ix == (int) x1);
  }

  // Left
  sec = getLineIntersectionPoint(x1, y1, x2, y2, xo - 0.001, 0, xo - 0.001, 10, ix, iy);
  if (sec && (int) iy == (int) y1)
    return true;

  if (a >= 270 && a < 360)
  {
    // Up
    sec = getLineIntersectionPoint(x1, y1, x2, y2, 0, yo - 0.001, 10, yo - 0.001, ix, iy);
    return (sec && (int) ix == (int) x1);
  }

  // Down
  sec = getLineIntersectionPoint(x1, y1, x2, y2, 0, yo + 1.001, 10, yo + 1.001, ix, iy);
  return (sec && (int) ix == (int) x1);
}



/*! \brief Returns the absolute difference between two doubles, or zero if their integer parts match. */

double diff(double a, double b)
{
  if ((int) a == (int) b)
    return 0;

  if (a < b)
    return b - a;

  return a - b;
}



/*! \brief Finds the point where the direction line leaves the current grid cell. The crossing
    must stay (almost) on the same row (left/right) or on the same column (up/down). */

bool nextCellCrossingByDiff(double a, double x1, double y1, double x2, double y2, double xo, double yo, double &ix, double &iy)
{
  double d0 = 0.000001;
  double d1 = 1.000001;
  double aa = 0.001;
  bool sec = false;

  if (a >= 0 && a < 180)
  {
    sec = getLineIntersectionPoint(x1, y1, x2, y2, xo + d1, 0, xo + d1, 10, ix, iy);
    if (sec && diff(iy, y1) < aa)
      return true;

    if (a >= 0 && a < 90)
    {
      sec = getLineIntersectionPoint(x1, y1, x2, y2, 0, yo - d0, 10, yo - d0, ix, iy);
      return (sec && diff(ix, x1) < aa);
    }

    sec = getLineIntersectionPoint(x1, y1, x2, y2, 0, yo + d1, 10, yo + d1, ix, iy);
    return (sec && diff(ix, x1) < aa);
  }

  sec = getLineIntersectionPoint(x1, y1, x2, y2, xo - d0, 0, xo - d0, 10, ix, iy);
  if (sec && diff(iy, y1) < aa)
    return true;

  if (a >= 270 && a < 360)
  {
    sec = getLineIntersectionPoint(x1, y1, x2, y2, 0, yo - d0, 10, yo - d0, ix, iy);
    return (sec && diff(ix, x1) < aa);
  }

  sec = getLineIntersectionPoint(x1, y1, x2, y2, 0, yo + d1, 10, yo + d1, ix, iy);
  return (sec && diff(ix, x1) < aa);
}
}  // namespace





/*! \brief Recursively traces a streamline through a wind/direction grid using a visited mask. */

int findPath(std::vector<float> &direction, bool *visited, int width, int height, int maxLength, double x1, double y1, int level, uint cellCount,
    std::vector<T::Coordinate> &coordinates)
{
  try
  {
    float PI = 3.14159265358979;
    if (level == maxLength)
    {
      //printf("MAXLEN %u\n\n",level);
      return cellCount;
    }

    int xx = (int) x1;
    int yy = (int) y1;
    double xo = xx;
    double yo = yy;

    if (xx >= width || yy >= height)
    {
      //printf("OUT %u\n\n",level);
      return cellCount;
    }

    int idx = yy * width + xx;
    if (visited[idx])
    {
      //printf("COLLISION %u\n\n",level);
      return cellCount;
    }

    // Original angle indicates "the from direction". For example, wind blows
    // from that direction - not to that direction. Notice also that the starting
    // point of the angle is different than usual.
    //
    //
    //                      N = 0
    //                        |   /
    //                        |  /
    //                        |a/
    //       W = 270 ---------+--------- E = 90
    //                        |
    //                        |
    //                        |
    //                      S=180
    //

    double dat = direction[idx];  // "From direction"
    if (dat == ParamValueMissing)
      return cellCount;

    coordinates.emplace_back(x1, y1);

    if (!visited[idx])
      cellCount++;

    visited[idx] = true;

    double a = (dat + 180); // "To direction"
    if (a > 360)
      a = a - 360;

    // Defining a line

    double angle = 2 * PI * a / 360;  // "To direction" in radians.
    double step = 10;
    double x2 = x1 + sin(angle) * step;
    double y2 = y1 - cos(angle) * step;

    double ix = NAN;
    double iy = NAN;

    /*

     sec[0] =  getLineIntersectionPoint(x1,y1,x2,y2,xo-0.001,0,xo-0.001,10,ix[0],iy[0]);     // Left
     sec[1] =  getLineIntersectionPoint(x1,y1,x2,y2,xo+1.001,0,xo+1.001,10,ix[1],iy[1]);     // Right
     sec[2] =  getLineIntersectionPoint(x1,y1,x2,y2,0,yo-0.001,10,yo-0.001,ix[2],iy[2]);     // Top
     sec[3] =  getLineIntersectionPoint(x1,y1,x2,y2,0,yo+1.001,10,yo+1.001,ix[3],iy[3]);     // Bottom

     double dist[4];
     dist[0] = (x1-ix[0])*(x1-ix[0]) + (y1-iy[0])*(y1-iy[0]);
     dist[1] = (x1-ix[1])*(x1-ix[1]) + (y1-iy[1])*(y1-iy[1]);
     dist[2] = (x1-ix[2])*(x1-ix[2]) + (y1-iy[2])*(y1-iy[2]);
     dist[3] = (x1-ix[3])*(x1-ix[3]) + (y1-iy[3])*(y1-iy[3]);

     for (uint t=0; t<4; t++)
     {
     printf("-- Intersec %f,%f-%f,%f  %f,%f  %d  angle %f %f  dist %f\n",x1,y1,x2,y2,ix[t],iy[t],sec[t],angle,direction[idx],dist[t]);
     }
     */

    if (nextCellCrossing(a, x1, y1, x2, y2, xo, yo, ix, iy))
      return findPath(direction, visited, width, height, maxLength, ix, iy, level + 1, cellCount, coordinates);

    return cellCount;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}






/*! \brief Recursively traces a streamline through a direction grid, marking the image as visited. */

int findPath(float *direction, uint *image, int width, int height, int maxLength, uint backColor, double x1, double y1, int level, uint cellCount,
    std::vector<T::Coordinate> &coordinates)
{
  try
  {
    float PI = 3.14159265358979;
    if (level == maxLength)
      return cellCount;

    uint visited = 0xFFFFFFFE;
    int xx = (int) x1;
    int yy = (int) y1;
    double xo = xx;
    double yo = yy;

    if (xx >= width || yy >= height)
      return cellCount;

    int idx = yy * width + xx;
    if (image[idx] != backColor && image[idx] != visited)
    {
      //Collison
      return cellCount;
    }

    // Original angle indicates "the from direction". For example, wind blows
    // from that direction - not to that direction. Notice also that the starting
    // point of the angle is different than usual.
    //
    //
    //                      N = 0
    //                        |   /
    //                        |  /
    //                        |a/
    //       W = 270 ---------+--------- E = 90
    //                        |
    //                        |
    //                        |
    //                      S=180
    //

    double dat = direction[idx];  // "From direction"
    if (dat == ParamValueMissing)
      return cellCount;

    coordinates.emplace_back(x1, y1);

    if (image[idx] != visited)
      cellCount++;

    image[idx] = visited;

    double a = (dat + 180); // "To direction"
    if (a > 360)
      a = a - 360;

    // Defining a line

    double angle = 2 * PI * a / 360;  // "To direction" in radians.
    double step = 10;
    double x2 = x1 + sin(angle) * step;
    double y2 = y1 - cos(angle) * step;

    double ix = NAN;
    double iy = NAN;

    if (nextCellCrossingByDiff(a, x1, y1, x2, y2, xo, yo, ix, iy))
      return findPath(direction, image, width, height, maxLength, backColor, ix, iy, level + 1, cellCount, coordinates);

    return cellCount;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Recursively traces a streamline through a direction vector, marking the image as visited. */

int findPath(std::vector<float>& direction, uint *image, int width, int height, int maxLength, uint backColor, double x1, double y1, int level, uint cellCount,
    std::vector<T::Coordinate> &coordinates)
{
  try
  {
    float PI = 3.14159265358979;
    if (level == maxLength)
      return cellCount;

    uint visited = 0xFFFFFFFE;
    int xx = (int) x1;
    int yy = (int) y1;
    double xo = xx;
    double yo = yy;

    if (xx >= width || yy >= height)
      return cellCount;

    int idx = yy * width + xx;
    if (image[idx] != backColor && image[idx] != visited)
    {
      // Collison
      return cellCount;
    }

    // Original angle indicates "the from direction". For example, wind blows
    // from that direction - not to that direction. Notice also that the starting
    // point of the angle is different than usual.
    //
    //
    //                      N = 0
    //                        |   /
    //                        |  /
    //                        |a/
    //       W = 270 ---------+--------- E = 90
    //                        |
    //                        |
    //                        |
    //                      S=180
    //

    double dat = direction[idx];  // "From direction"
    if (dat == ParamValueMissing)
      return cellCount;

    coordinates.emplace_back(x1, y1);

    if (image[idx] != visited)
      cellCount++;

    image[idx] = visited;

    double a = (dat + 180); // "To direction"
    if (a > 360)
      a = a - 360;

    // Defining a line

    double angle = 2 * PI * a / 360;  // "To direction" in radians.
    double step = 10;
    double x2 = x1 + sin(angle) * step;
    double y2 = y1 - cos(angle) * step;

    double ix = NAN;
    double iy = NAN;


    if (nextCellCrossingByDiff(a, x1, y1, x2, y2, xo, yo, ix, iy))
      return findPath(direction, image, width, height, maxLength, backColor, ix, iy, level + 1, cellCount, coordinates);

    return cellCount;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



namespace
{
/*! \brief The average of the non-missing values along the streamline. */

float averagePathValue(const std::vector<T::Coordinate>& coordinates, int width, const float *value, float valueRangeStart)
{
  float avg = valueRangeStart;
  float total = 0;
  uint c = 0;
  for (auto it = coordinates.rbegin(); it != coordinates.rend(); ++it)
  {
    int xx = (int) it->x();
    int yy = (int) it->y();
    int idx = yy * width + xx;

    float val = value[idx];
    if (val != ParamValueMissing)
    {
      total = total + val;
      c++;
    }
  }

  if (c > 0)
    avg = total / c;

  return avg;
}



/*! \brief The color of the streamline at the given position. */

uint streamlineColor(float val, float valueStep, float valueRangeStart, int startColor, uint c, int colorStep)
{
  // val = avg;
  if (val == ParamValueMissing || val < valueRangeStart)
    val = valueRangeStart;

  double hh = valueStep * (val - valueRangeStart);
  hh = std::min<double>(hh, 0xFF);

  auto hue = (unsigned char) hh;
  unsigned char saturation = hue;

  // uint pos = c % maxLength;
  auto v = (uchar) (startColor + (c * colorStep));
  return hsv_to_rgb(hue, saturation, v);
}



/*! \brief Paints the streamline into the image, or clears it with the background color. */

void paintStreamline(const std::vector<T::Coordinate>& coordinates, uint *image, int width, int size, const float *value, bool clear, uint backColor,
    float valueStep, float valueRangeStart, int startColor, int colorStep)
{
  uint c = 0;
  for (auto it = coordinates.rbegin(); it != coordinates.rend(); ++it)
  {
    int xx = (int) it->x();
    int yy = (int) it->y();

    int idx = yy * width + xx;
    if (idx < size)
    {
      if (clear)
      {
        image[idx] = backColor;
      }
      else
      {
        float val = valueRangeStart;
        if (value)
          val = value[idx];

        image[idx] = streamlineColor(val, valueStep, valueRangeStart, startColor, c, colorStep);
      }
    }
    c++;
  }
}



/*! \brief Copies the grid values into the direction array in the reversed row order. */

void flipDirections(T::ParamValue_vec &gridValues, int width, int height, float *direction)
{
  uint idx = 0;
  for (int y = 0; y < height; y++)
  {
    uint idx2 = (height - y - 1) * width;
    for (int x = 0; x < width; x++)
    {
      // codechecker_false_positive [security.ArrayBound] idx < width * height, the size of the array
      direction[idx] = gridValues[idx2];
      idx++;
      idx2++;
    }
  }
}



/*! \brief Interpolates the coordinates of the streamline point. */

void interpolateStreamlinePoint(const T::Coordinate& point, int width, int height, std::vector<T::Coordinate>& coordinates, double& cx, double& cy)
{
  double ax = point.x();
  double ay = point.y();

  if (ay >= height)
    ay = height - 1;

  if (ax >= width)
    ax = width - 1;

  int xx = (int) ax;
  int yy = (int) ay;

  double dx = ax - (double) xx;
  double dy = ay - (double) yy;

  int i[4];
  i[0] = (height - yy - 1) * width + xx;
  i[1] = i[0];
  i[2] = i[0];
  i[3] = i[0];

  if ((xx + 1) < width)
  {
    i[1] = i[0] + 1;
    i[2] = i[1];
    if ((yy + 1) < height)
    {
      i[3] = i[0] - width;
      i[2] = i[1] - width;
    }
  }

  cx = linearInterpolation(dx, dy, 0, 0, 1, 1, coordinates[i[0]].x(), coordinates[i[1]].x(), coordinates[i[2]].x(), coordinates[i[3]].x());
  cy = linearInterpolation(dx, dy, 0, 0, 1, 1, coordinates[i[0]].y(), coordinates[i[1]].y(), coordinates[i[2]].y(), coordinates[i[3]].y());
}



/*! \brief Writes the streamline as WKB lines of the given length. */

void writeStreamline(std::vector<T::Coordinate>& lineCoordinates, int lineLen, int width, int height, std::vector<T::Coordinate>& coordinates, uchar *data, uint dataSize, T::ByteData_vec &streamlines)
{
  MemoryWriter memoryWrite(data, dataSize, false);

  // A line has lineLen - 4 points: a shorter length would give no points and would never advance
  lineLen = std::max(lineLen,5);

  int cnt = lineCoordinates.size();
  for (int t = 0; t < cnt; t = t + lineLen)
  {
    int points = lineLen - 4;
    if ((t + points) > cnt)
      points = cnt - t;

    memoryWrite.write_uint8(0);       // Byte order
    memoryWrite.write_uint32(2);      // WkbLine
    memoryWrite.write_uint32(points); // Number of points

    for (int a = 0; a < points; a++)
    {
      int idx = (t + a);
      double cx = 0;
      double cy = 0;
      interpolateStreamlinePoint(lineCoordinates[idx], width, height, coordinates, cx, cy);
      memoryWrite.write_double(cx);
      memoryWrite.write_double(cy);
    }
    uint bytes = memoryWrite.getWritePosition();
    if (bytes > 0)
    {
      std::vector<uchar> wkb;

      wkb.reserve(bytes);
      for (uint t = 0; t < bytes; t++)
        wkb.emplace_back(data[t]);

      streamlines.emplace_back(wkb);
      memoryWrite.setWritePosition(0);
    }
  }

  uint bytes = memoryWrite.getWritePosition();
  if (bytes > 0)
  {
    std::vector<uchar> wkb;
    wkb.reserve(bytes);
    for (uint t = 0; t < bytes; t++)
      wkb.emplace_back(data[t]);

    streamlines.emplace_back(wkb);
  }
}



/*! \brief Clears the streamline path from the image. */

void clearPath(const std::vector<T::Coordinate>& lineCoordinates, uint *image, int width, int sz)
{
  for (const auto& lineCoordinate : lineCoordinates)
  {
    int idx = ((int) lineCoordinate.y()) * width + (int) lineCoordinate.x();
    if (idx >= 0 && idx < sz)
      image[idx] = 0;
  }
}
}  // namespace





/*! \brief Renders a colored streamline image from direction and value grids using the given color range. */

void getStreamlineImage(float *direction, const float *value, uint *image, int width, int height, int xStep, int yStep, int minLength, int maxLength, float valueRangeStart,
    float valueRangeEnd, int startColor, int endColor, uint backColor)
{
  try
  {
    // A step below one would never advance
    xStep = std::max(xStep,1);
    yStep = std::max(yStep,1);

    float valueStep = 255.0 / (valueRangeEnd - valueRangeStart);
    int colorStep = (endColor - startColor) / std::max(maxLength,1);

    int size = width * height;
    for (int t = 0; t < size; t++)
    {
      image[t] = backColor;
    }

    for (int y = 0; y < height; y = y + yStep)
    {
      for (int x = 0; x < width; x = x + xStep)
      {
        std::vector<T::Coordinate> coordinates;
        int cellCount = findPath(direction, image, width, height, maxLength, backColor, (double) x + 0.5, (double) y + 0.5, 0, 0, coordinates);

        float avg = valueRangeStart;
        if (cellCount >= minLength && value)
          avg = averagePathValue(coordinates, width, value, valueRangeStart);

        paintStreamline(coordinates, image, width, size, value, cellCount < minLength || avg < valueRangeStart, backColor, valueStep, valueRangeStart, startColor, colorStep);
      }
    }

  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Renders a streamline image from a direction grid, marking pixels by their sequence index. */

void getStreamlineImage(float *direction, float * /*value*/, uint *image, int width, int height, int xStep, int yStep, int minLength, int maxLength)
{
  try
  {
    // A step below one would never advance
    xStep = std::max(xStep,1);
    yStep = std::max(yStep,1);

    int size = width * height;
    for (int t = 0; t < size; t++)
    {
      image[t] = 0;
    }

    for (int y = 0; y < height; y = y + yStep)
    {
      for (int x = 0; x < width; x = x + xStep)
      {
        std::vector<T::Coordinate> coordinates;
        int cellCount = findPath(direction, image, width, height, maxLength, 0, (double) x + 0.5, (double) y + 0.5, 0, 0, coordinates);

        uint c = 1;
        for (auto it = coordinates.rbegin(); it != coordinates.rend(); ++it)
        {
          int xx = (int) it->x();
          int yy = (int) it->y();

          int idx = yy * width + xx;
          if (idx < size)
          {
            if (cellCount < minLength)
            {
              image[idx] = 0;
            }
            else
            {
              image[idx] = c;
            }
          }
          c++;
        }
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Renders a streamline image from a direction vector, marking pixels by their sequence index. */

void getStreamlineImage(std::vector<float>& direction, float * /*value*/, uint *image, int width, int height, int xStep, int yStep, int minLength, int maxLength)
{
  try
  {
    // A step below one would never advance
    xStep = std::max(xStep,1);
    yStep = std::max(yStep,1);

    int size = width * height;
    for (int t = 0; t < size; t++)
    {
      image[t] = 0;
    }

    for (int y = 0; y < height; y = y + yStep)
    {
      for (int x = 0; x < width; x = x + xStep)
      {
        std::vector<T::Coordinate> coordinates;
        int cellCount = findPath(direction, image, width, height, maxLength, 0, (double) x + 0.5, (double) y + 0.5, 0, 0, coordinates);

        uint c = 1;
        for (auto it = coordinates.rbegin(); it != coordinates.rend(); ++it)
        {
          int xx = (int) it->x();
          int yy = (int) it->y();

          int idx = yy * width + xx;
          if (idx < size)
          {
            if (cellCount < minLength)
            {
              image[idx] = 0;
            }
            else
            {
              image[idx] = c;
            }
          }
          c++;
        }
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}



/*! \brief Extracts streamlines from a direction grid and returns them as WKB-encoded line segments. */

void getStreamlines(T::ParamValue_vec &gridValues, std::vector<T::Coordinate> *coordinates, int width, int height, int minStreamLen, int maxStreamLen, int lineLen, int xStep,
    int yStep, T::ByteData_vec &streamlines)
{
  try
  {
    // A step below one would never advance
    xStep = std::max(xStep,1);
    yStep = std::max(yStep,1);

    // Owned by vectors, so that they are released also when an exception is thrown, for
    // example when the request is cancelled
    int sz = width * height;
    std::vector<float> directionBuffer(sz);
    std::vector<uint> imageBuffer(sz, 0);
    float *direction = directionBuffer.data();
    uint *image = imageBuffer.data();

    flipDirections(gridValues, width, height, direction);

    constexpr uint dataSize = 100000;
    uchar data[dataSize];

    for (int y = 0; y <= height; y = y + yStep)
    {
      for (int t = 0; t < sz; t++)
        image[t] = 0;

      if (y >= height)
      {
        // The last row was already processed with step one
        if (y - yStep == height - 1)
          break;
        y = height - 1;
      }

      for (int x = 0; x <= width; x = x + xStep)
      {
        if (x >= width)
        {
          // The last column was already processed with step one
          if (x - xStep == width - 1)
            break;
          x = width - 1;
        }

        std::vector<T::Coordinate> lineCoordinates;
        int cellCount = findPath(direction, image, width, height, maxStreamLen, 0, (double) x + 0.5, (double) y + 0.5, 0, 0, lineCoordinates);
        if ((int) lineCoordinates.size() >= minStreamLen && cellCount >= minStreamLen)
        {
          writeStreamline(lineCoordinates, lineLen, width, height, *coordinates, data, dataSize, streamlines);
        }
        else
        {
          clearPath(lineCoordinates, image, width, sz);
        }
      }
    }
  }
  catch (...)
  {
    throw Fmi::Exception(BCP, "Operation failed!", nullptr);
  }
}

} // namespace SmartMet
