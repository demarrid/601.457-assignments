#include "lineSegments.h"
#include <math.h>
#include <Util/exceptions.h>

using namespace Util;
using namespace Image;

////////////////////////////
// Image processing stuff //
////////////////////////////
double OrientedLineSegment::length( void ) const
{

	// is this not invariant under orientation ?
	Point2D p1 = endPoints[0];
	Point2D p2 = endPoints[1];
	return (p2 - p1).length();

}

Point2D OrientedLineSegment::displacement( void ) const
{
	return endPoints[1] - endPoints[0];
}

double OrientedLineSegment::distance( Point2D p ) const
{

	// consider projection

	const Point2D source = endPoints[0];

	const Point2D pointDisplacement = p - source;

	// already normalized
	const Point2D perpendicular = OrientedLineSegment::perpendicular();

	const double projection_squared = pointDisplacement * perpendicular;


	return sqrt(projection_squared);
}

// returns normalized vector perpendicular to the line
Point2D OrientedLineSegment::perpendicular( void ) const
{
	displacement = displacement.normalized();
	return Point2D( displacement.y, -displacement.x );
}

// This method uses a single pair of source and target line segments
// to define the position of the source pixel, given the position of 
// the target pixel. (To change the way in which the blending 
// occurs, you will want to change the default values of the 
// parameters Image::OrientedLineSegment::A, 
// Image::OrientedLineSegment::B, and Image::OrientedLineSegment::P.)
Point2D OrientedLineSegment::GetSourcePosition( const OrientedLineSegment& source , const OrientedLineSegment& destination , Point2D target )
{
	?
}