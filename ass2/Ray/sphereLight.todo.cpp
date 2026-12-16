#include "sphereLight.h"
#include "scene.h"
#include <Util/exceptions.h>
#include <cmath>
#include <random>

using namespace Ray;
using namespace Util;

namespace {
const double RayBias = 1e-4;

Point3D RandomUnitSphere(unsigned int tIdx) {
  thread_local std::mt19937 gen;
  thread_local bool seeded = false;
  if (!seeded) {
    gen.seed(0x1234567u ^ (tIdx * 0x9e3779b9u));
    seeded = true;
  }
  std::uniform_real_distribution<double> dist(-1.0, 1.0);
  while (true) {
    Point3D p(dist(gen), dist(gen), dist(gen));
    double s = p.squareNorm();
    if (s <= 1. && s > 1e-12) {
      return p / sqrt(s);
    }
  }
}
} // namespace

/////////////////
// SphereLight //
/////////////////
Point3D SphereLight::transparency(const RayShapeIntersectionInfo &iInfo,
                                  const Shape &shape, Point3D cLimit,
                                  unsigned int samples,
                                  unsigned int tIdx) const {
  if (samples == 0) {
    return Point3D(1.0, 1.0, 1.0);
  }
  Point3D sum;
  unsigned int n = samples;
  for (unsigned int s = 0; s < n; s++) {
    Point3D target = _location + RandomUnitSphere(tIdx) * _radius;
    Point3D delta = target - iInfo.position;
    double dist = delta.length();
    Point3D trans(1.0, 1.0, 1.0);
    if (dist > 2. * RayBias) {
      Ray3D ray(iInfo.position, delta / dist);
      Shape::RayIntersectionKernel kernel =
          [&](const Shape::ShapeProcessingInfo &spInfo,
              const RayShapeIntersectionInfo &) {
            if (spInfo.material) {
              trans *= spInfo.material->transparent;
            }
            if (trans[0] <= cLimit[0] && trans[1] <= cLimit[1] &&
                trans[2] <= cLimit[2]) {
              return false;
            }
            return true;
          };
      shape.processAllIntersections(
          ray, BoundingBox1D(RayBias, dist - RayBias),
          [](double) { return true; }, kernel, Shape::ShapeProcessingInfo(),
          tIdx);
    }
    sum += trans;
  }
  return sum / (double)n;
}
