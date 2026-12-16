#include "sphere.h"
#include "scene.h"
#include <Util/exceptions.h>
#include <cmath>

using namespace Ray;
using namespace Util;

////////////
// Sphere //
////////////

void Sphere::init(const LocalSceneData &data) {
  if (_materialIndex < 0)
    THROW("negative material index: ", _materialIndex);
  else if (_materialIndex >= data.materials.size())
    THROW("material index out of bounds: ", _materialIndex,
          " <= ", data.materials.size());
  else
    _material = &data.materials[_materialIndex];
  _primitiveNum = 1;

  _f = Polynomial3D<2>();
  _f.coefficient(2u, 0u, 0u) = 1;
  _f.coefficient(0u, 2u, 0u) = 1;
  _f.coefficient(0u, 0u, 2u) = 1;
  _f.coefficient(1u, 0u, 0u) = -2. * center[0];
  _f.coefficient(0u, 1u, 0u) = -2. * center[1];
  _f.coefficient(0u, 0u, 1u) = -2. * center[2];
  _f.coefficient(0u, 0u, 0u) = center.squareNorm() - radius * radius;
  _gx = _f.d(0);
  _gy = _f.d(1);
  _gz = _f.d(2);
}
void Sphere::updateBoundingBox(void) {
  Point3D r(radius, radius, radius);
  _bBox = BoundingBox3D(center - r, center + r);
  const double pad = 1e-5;
  for (int d = 0; d < 3; d++) {
    _bBox[0][d] -= pad;
    _bBox[1][d] += pad;
  }
}
void Sphere::initOpenGL(void) {
  ///////////////////////////
  // Do OpenGL set-up here //
  ///////////////////////////
  WARN_ONCE("method undefined");

  // Sanity check to make sure that OpenGL state is good
  ASSERT_OPEN_GL_STATE();
}

namespace {
void SphereRoots(const Polynomial3D<2> &f, const Ray3D &ray, double roots[2],
                 unsigned int &n) {
  Polynomial1D<2> poly = f(ray);
  n = poly.roots(roots);
  if (n > 2) {
    n = 2;
  }
  if (n == 2 && roots[1] < roots[0]) {
    double tmp = roots[0];
    roots[0] = roots[1];
    roots[1] = tmp;
  }
}
} // namespace

bool Sphere::processFirstIntersection(const Ray3D &ray,
                                      const BoundingBox1D &range,
                                      const RayIntersectionFilter &rFilter,
                                      const RayIntersectionKernel &rKernel,
                                      ShapeProcessingInfo spInfo,
                                      unsigned int tIdx) const {
  RayTracingStats::IncrementRayPrimitiveIntersectionNum();
  spInfo.material = _material;

  double roots[2];
  unsigned int n = 0;
  SphereRoots(_f, ray, roots, n);
  for (unsigned int i = 0; i < n; i++) {
    double t = roots[i];

    if (!(t == t) || !range.isInside(Point1D(t)) || !rFilter(t)) {
      continue;
    }

    Point3D p = ray(t);
    Point3D normal(_gx(p), _gy(p), _gz(p));

    double len2 = normal.squareNorm();
    if (len2 > Epsilon) {
      normal /= sqrt(len2);
    }

    RayShapeIntersectionInfo info;
    info.t = t;
    info.position = p;
    info.normal = normal;
    Point3D dir = p - center;

    double len = dir.length();

    if (len > Epsilon) {
      dir /= len;
    }

    double u = 0.5 + atan2(dir[0], dir[2]) / (2. * Pi);
    double yy = dir[1];

    if (yy > 1) {
      yy = 1;
    }

    if (yy < -1) {
      yy = -1;
    }

    info.texture = Point2D(u, acos(yy) / Pi);
    rKernel(spInfo, info);
    return true;
  }

  return false;
}

int Sphere::processAllIntersections(const Ray3D &ray,
                                    const BoundingBox1D &range,
                                    const RayIntersectionFilter &rFilter,
                                    const RayIntersectionKernel &rKernel,
                                    ShapeProcessingInfo spInfo,
                                    unsigned int tIdx) const {
  RayTracingStats::IncrementRayPrimitiveIntersectionNum();
  spInfo.material = _material;

  double roots[2];
  unsigned int n = 0;
  SphereRoots(_f, ray, roots, n);
  int count = 0;
  double prev = -Infinity;
  for (unsigned int i = 0; i < n; i++) {
    double t = roots[i];
    if (!(t == t) || t - prev < 1e-6 || !range.isInside(Point1D(t)) ||
        !rFilter(t)) {
      continue;
    }
    prev = t;
    Point3D p = ray(t);

    Point3D normal(_gx(p), _gy(p), _gz(p));
    double len2 = normal.squareNorm();

    if (len2 > Epsilon) {
      normal /= sqrt(len2);
    }
    RayShapeIntersectionInfo info;
    info.t = t;
    info.position = p;
    info.normal = normal;
    Point3D dir = p - center;
    double len = dir.length();

    if (len > Epsilon) {
      dir /= len;
    }

    double u = 0.5 + atan2(dir[0], dir[2]) / (2. * Pi);
    double yy = dir[1];

    if (yy > 1) {
      yy = 1;
    }

    if (yy < -1) {
      yy = -1;
    }

    info.texture = Point2D(u, acos(yy) / Pi);
    count++;
    if (!rKernel(spInfo, info)) {
      return count;
    }
  }
  return count;
}

bool Sphere::isInside(Point3D p) const {
  return (p - center).squareNorm() <= radius * radius;
}

void Sphere::drawOpenGL(GLSLProgram *glslProgram) const {
  //////////////////////////////
  // Do OpenGL rendering here //
  //////////////////////////////
  WARN_ONCE("method undefined");

  // Sanity check to make sure that OpenGL state is good
  ASSERT_OPEN_GL_STATE();
}
