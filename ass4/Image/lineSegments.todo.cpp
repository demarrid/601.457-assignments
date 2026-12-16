#include "lineSegments.h"
#include <Util/exceptions.h>
#include <math.h>

using namespace Util;
using namespace Image;

////////////////////////////
// Image processing stuff //
////////////////////////////
double OrientedLineSegment::length(void) const {

  // is this not invariant under orientation ?
  Point2D p1 = endPoints[0];
  Point2D p2 = endPoints[1];
  return (p2 - p1).length();
}

double OrientedLineSegment::distance(Point2D p) const {

  // consider projection

  const Point2D e = endPoints[1] - endPoints[0];
  const double len2 = e.squareNorm();
  if (len2 <= 0)
    return (p - endPoints[0]).length();

  double t = (p - endPoints[0]).dot(e) / len2;
  if (t < 0)
    t = 0;
  else if (t > 1)
    t = 1;
  const Point2D closest = endPoints[0] + e * t;
  return (p - closest).length();
}

// returns normalized vector perpendicular to the line
Point2D OrientedLineSegment::perpendicular(void) const {
  const Point2D d = endPoints[1] - endPoints[0];
  return Point2D(-d[1], d[0]).unit();
}

// This method uses a single pair of source and target line segments
// to define the position of the source pixel, given the position of
// the target pixel. (To change the way in which the blending
// occurs, you will want to change the default values of the
// parameters Image::OrientedLineSegment::A,
// Image::OrientedLineSegment::B, and Image::OrientedLineSegment::P.)
Point2D
OrientedLineSegment::GetSourcePosition(const OrientedLineSegment &source,
                                       const OrientedLineSegment &destination,
                                       Point2D target) {
  const Point2D P = destination.endPoints[0];
  const Point2D Q = destination.endPoints[1];

  const Point2D P_ = source.endPoints[0];
  const Point2D Q_ = source.endPoints[1];

  const Point2D E = Q - P;
  const double len2 = E.squareNorm();
  const Point2D D = target - P;
  const double u = len2 > 0 ? D.dot(E) / len2 : 0.;
  const Point2D n = destination.perpendicular();
  const double v = D.dot(n);

  const Point2D E_ = Q_ - P_;
  const Point2D n_ = source.perpendicular();
  return P_ + E_ * u + n_ * v;
}
