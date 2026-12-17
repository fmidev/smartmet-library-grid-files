#pragma once

#include "GridDefinition.h"


namespace SmartMet
{
namespace GRIB2
{

// ====================================================================================
/*! \brief Returns the envelope of a grid in longitudes and latitudes.
 *
 *  The envelope is counted from all the grid points of the edges of the grid. The corners
 *  returned by getGridLatLonArea() do not span it: the edges of a projected or a rotated
 *  grid reach beyond its corners (for example the northern edge of a polar stereographic
 *  grid is closest to the pole in the middle), and a grid around a pole covers all the
 *  longitudes up to the pole even though none of its edges does.
 *
 *  The western edge is in the range [-180,180) and the eastern edge is east of it: the
 *  eastern edge of a grid across the antimeridian is greater than 180. A grid around a pole
 *  gets the longitudes -180...180 and the latitude of the pole.
 *
 *  The envelopes are cached by the geometries of the grids.
 *
 *  \param[in]  grid   The grid definition.
 *  \param[out] west   The western edge of the envelope.
 *  \param[out] south  The southern edge of the envelope.
 *  \param[out] east   The eastern edge of the envelope.
 *  \param[out] north  The northern edge of the envelope.
 *  \return     False if the coordinates of the edges of the grid are not available. */
// ====================================================================================

bool getGridLatLonEnvelope(const GridDefinition& grid,double& west,double& south,double& east,double& north);

}
}
