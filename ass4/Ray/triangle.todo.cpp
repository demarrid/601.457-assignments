#include "triangle.h"
#include <Util/exceptions.h>
#include <cmath>

using namespace Ray;
using namespace Util;

//////////////
// Triangle //
//////////////

void Triangle::init(const LocalSceneData &data) {
  _primitiveNum = 1;
  for (int i = 0; i < 3; i++) {
    if (_vIndices[i] == -1)
      THROW("negative vertex index:", _vIndices[i]);
    else if (_vIndices[i] >= data.vertices.size())
      THROW("vertex index out of bounds: ", _vIndices[i],
            " <= ", data.vertices.size());
    else
      _v[i] = &data.vertices[_vIndices[i]];
  }

  _e1 = _v[1]->position - _v[0]->position;
  _e2 = _v[2]->position - _v[0]->position;
  _n = Point3D::CrossProduct(_e1, _e2);
  double len = _n.length();
  if (len > Epsilon)
    _n /= len;
  else
    _n = Point3D();
}

void Triangle::updateBoundingBox(void) {
  Point3D p[3] = {_v[0]->position, _v[1]->position, _v[2]->position};
  _bBox = BoundingBox3D(p, 3);
  for (int d = 0; d < 3; d++) {
    double ext = _bBox[1][d] - _bBox[0][d];
    double pad = ext > 1e-4 ? ext * 1e-4 : 1e-4;
    _bBox[0][d] -= pad;
    _bBox[1][d] += pad;
  }
}

void Triangle::initOpenGL(void) {
  ///////////////////////////
  // Do OpenGL set-up here //
  ///////////////////////////
  WARN_ONCE("method undefined");

  // Sanity check to make sure that OpenGL state is good
  ASSERT_OPEN_GL_STATE();
}

bool Triangle::processFirstIntersection(const Util::Ray3D &ray,
                                        const Util::BoundingBox1D &range,
                                        const RayIntersectionFilter &rFilter,
                                        const RayIntersectionKernel &rKernel,
                                        ShapeProcessingInfo spInfo,
                                        unsigned int tIdx) const {
  RayTracingStats::IncrementRayPrimitiveIntersectionNum();

  Point3D pvec = Point3D::CrossProduct(ray.direction, _e2);
  double det = Point3D::Dot(_e1, pvec);
  double scale = _e1.length() * _e2.length();

  if (scale < 1) {
    scale = 1;
  }

  if (fabs(det) <= 1e-8 * scale) {
    return false;
  }

  double invDet = 1. / det;
  Point3D tvec = ray.position - _v[0]->position;
  double u = Point3D::Dot(tvec, pvec) * invDet;
  const double eps = 1e-8;

  if (u < -eps || u > 1. + eps) {
    return false;
  }

  Point3D qvec = Point3D::CrossProduct(tvec, _e1);
  double v = Point3D::Dot(ray.direction, qvec) * invDet;

  if (v < -eps || u + v > 1. + eps) {
    return false;
  }

  double t = Point3D::Dot(_e2, qvec) * invDet;

  if (!range.isInside(Point1D(t)) || !rFilter(t)) {
    return false;
  }

  if (u < 0) {
    u = 0;
  }

  if (v < 0) {
    v = 0;
  }

  if (u + v > 1) {
    double s = u + v;
    u /= s;
    v /= s;
  }

  double w = 1. - u - v;
  Point3D normal = _v[0]->normal * w + _v[1]->normal * u + _v[2]->normal * v;

  if (normal.squareNorm() <= Epsilon) {
    normal = _n;
  } else {
    normal = normal.unit();
  }

  RayShapeIntersectionInfo info;
  info.t = t;
  info.position = ray(t);
  info.normal = normal;
  info.texture = _v[0]->texCoordinate * w + _v[1]->texCoordinate * u +
                 _v[2]->texCoordinate * v;
  rKernel(spInfo, info);
  return true;
}

void Triangle::drawOpenGL(GLSLProgram *glslProgram) const {
  glBegin(GL_TRIANGLES);
  for (int i = 0; i < 3; i++) {
    glTexCoord2d(_v[i]->texCoordinate[0], _v[i]->texCoordinate[1]);
    glNormal3d(_v[i]->normal[0], _v[i]->normal[1], _v[i]->normal[2]);
    glVertex3d(_v[i]->position[0], _v[i]->position[1], _v[i]->position[2]);
  }
  glEnd();

  // Sanity check to make sure that OpenGL state is good
  ASSERT_OPEN_GL_STATE();
}
