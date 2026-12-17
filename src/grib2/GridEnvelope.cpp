#include "GridEnvelope.h"
#include "../common/Coordinate.h"
#include "../common/Point.h"
#include "../grid/Typedefs.h"
#include <macgyver/Exception.h>
#include <algorithm>
#include <cmath>
#include <map>
#include <mutex>
#include <string>
#include <vector>


namespace SmartMet
{
namespace GRIB2
{

namespace
{

struct Envelope
{
  bool    available = false;
  double  west = 0;
  double  south = 0;
  double  east = 0;
  double  north = 0;
};


// The envelopes by the geometries of the grids. An envelope takes the coordinates of all
// the grid points of the edges, and the same grids are asked for again and again.

std::mutex envelopeMutex;
std::map<std::string,Envelope> envelopes;
const std::size_t maxEnvelopes = 10000;



/*! \brief Returns the grid points of the edges of a grid, around the grid from its first point. */

std::vector<T::Point> getEdgePoints(int nx,int ny)
{
  try
  {
    std::vector<T::Point> points;
    points.reserve(2 * (static_cast<std::size_t>(nx) + ny));

    for (int i = 0; i < nx - 1; i++)
      points.emplace_back(i,0);

    for (int j = 0; j < ny - 1; j++)
      points.emplace_back(nx - 1,j);

    for (int i = nx - 1; i > 0; i--)
      points.emplace_back(i,ny - 1);

    for (int j = ny - 1; j > 0; j--)
      points.emplace_back(0,j);

    return points;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}



/*! \brief Tells if the pole of the given latitude is inside the grid. A pole on an edge of the grid is not. */

bool isPoleInGrid(const GridDefinition& grid,double latitude)
{
  try
  {
    double i = 0;
    double j = 0;
    return grid.getGridPointByLatLonCoordinatesNoCache(latitude,0,i,j) && i > 0 && j > 0 &&
           i < grid.getGridColumnCount() - 1 && j < grid.getGridRowCount() - 1;
  }
  catch (...)
  {
    // The pole cannot be expressed in the projection of the grid
    return false;
  }
}



/*! \brief Counts the envelope of the edges of a grid, and of the pole in it. */

Envelope getEdgeEnvelope(const GridDefinition& grid)
{
  try
  {
    Envelope e;

    const auto nx = grid.getGridColumnCount();
    const auto ny = grid.getGridRowCount();
    if (nx < 2 || ny < 2)
      return e;

    auto points = getEdgePoints(static_cast<int>(nx),static_cast<int>(ny));
    T::Coordinate_vec coordinates;
    std::vector<bool> found;
    grid.getGridLatLonCoordinatesByGridPointList(points,coordinates,found);
    if (coordinates.size() != points.size() || std::find(found.begin(),found.end(),false) != found.end())
      return e;

    for (const auto& coordinate : coordinates)
    {
      if (!std::isfinite(coordinate.x()) || !std::isfinite(coordinate.y()))
        return e;
    }

    // The longitudes are followed from point to point around the grid, without the jump of
    // the longitude at the antimeridian

    e.west = e.east = coordinates.front().x();
    e.south = e.north = coordinates.front().y();
    double circles = 0;  // the full circles added to the longitudes
    for (std::size_t n = 1; n < coordinates.size(); n++)
    {
      const double change = coordinates[n].x() - coordinates[n - 1].x();
      circles -= 360 * std::round(change / 360);
      const double longitude = coordinates[n].x() + circles;
      e.west = std::min(e.west,longitude);
      e.east = std::max(e.east,longitude);
      e.south = std::min(e.south,coordinates[n].y());
      e.north = std::max(e.north,coordinates[n].y());
    }

    const double cycle = 360 * std::floor((e.west + 180) / 360);
    e.west -= cycle;
    e.east -= cycle;

    // The last row of a grid may pass a pole when the increments of the grid are rounded

    e.south = std::max(e.south,-90.0);
    e.north = std::min(e.north,90.0);

    // All the longitudes meet at a pole in the grid

    const bool northPole = isPoleInGrid(grid,90);
    const bool southPole = isPoleInGrid(grid,-90);
    if (northPole || southPole)
    {
      e.west = -180;
      e.east = 180;
      if (northPole)
        e.north = 90;
      if (southPole)
        e.south = -90;
    }

    e.available = true;
    return e;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}

}  // namespace





bool getGridLatLonEnvelope(const GridDefinition& grid,double& west,double& south,double& east,double& north)
{
  try
  {
    Envelope envelope;
    bool cached = false;

    // The geometry tells everything the coordinates of the grid points are counted from
    const std::string geometry = grid.getGridGeometryString();

    if (!geometry.empty())
    {
      std::lock_guard<std::mutex> lock(envelopeMutex);
      const auto pos = envelopes.find(geometry);
      if (pos != envelopes.end())
      {
        envelope = pos->second;
        cached = true;
      }
    }

    if (!cached)
    {
      try
      {
        envelope = getEdgeEnvelope(grid);
      }
      catch (...)
      {
        // The coordinates of the grid points could not be counted now, which is not cached
        return false;
      }

      if (!geometry.empty())
      {
        std::lock_guard<std::mutex> lock(envelopeMutex);
        if (envelopes.size() >= maxEnvelopes)
          envelopes.clear();
        envelopes.emplace(geometry,envelope);
      }
    }

    if (!envelope.available)
      return false;

    west = envelope.west;
    south = envelope.south;
    east = envelope.east;
    north = envelope.north;
    return true;
  }
  catch (...)
  {
    throw Fmi::Exception(BCP,"Operation failed!",nullptr);
  }
}

}
}
