#include "spotLight.h"
#include "scene.h"
#include <Util/exceptions.h>
#include <cmath>

using namespace Ray;
using namespace Util;

namespace {
const double RayBias = 1e-4;

double Attenuation(double c, double l, double q, double d) {
  double denom = c + l * d + q * d * d;
  return denom > Epsilon ? 1. / denom : 1.;
}

double SpotFactor(Point3D direction, Point3D fromLight, double cutOff,
                  double dropOff) {
  double len = fromLight.length();
  if (len <= Epsilon)
    return 0;
  double cosAngle = Point3D::Dot(direction, fromLight / len);
  if (cosAngle < cos(cutOff))
    return 0;
  if (cosAngle < 0)
    cosAngle = 0;
  return pow(cosAngle, dropOff);
}
} // namespace

///////////////
// SpotLight //
///////////////
Point3D SpotLight::getAmbient(Ray3D ray, const RayShapeIntersectionInfo &iInfo,
                              const Material &material) const {
  return _ambient * material.ambient;
}

Point3D SpotLight::getDiffuse(Ray3D ray, const RayShapeIntersectionInfo &iInfo,
                              const Material &material) const {
  Point3D delta = _location - iInfo.position;
  double dist = delta.length();
  if (dist <= Epsilon)
    return Point3D();
  double spot = SpotFactor(_direction, -delta, _cutOffAngle, _dropOffRate);
  if (spot <= 0)
    return Point3D();
  Point3D L = delta / dist;
  double ndotl = Point3D::Dot(iInfo.normal, L);
  if (ndotl <= 0)
    return Point3D();
  return _diffuse * material.diffuse *
         (ndotl * spot *
          Attenuation(_constAtten, _linearAtten, _quadAtten, dist));
}

Point3D SpotLight::getSpecular(Ray3D ray, const RayShapeIntersectionInfo &iInfo,
                               const Material &material) const {
  Point3D delta = _location - iInfo.position;
  double dist = delta.length();
  if (dist <= Epsilon || ray.direction.squareNorm() <= Epsilon) {
    return Point3D();
  }
  double spot = SpotFactor(_direction, -delta, _cutOffAngle, _dropOffRate);
  if (spot <= 0) {
    return Point3D();
  }
  Point3D L = delta / dist;
  double ndotl = Point3D::Dot(iInfo.normal, L);
  if (ndotl <= 0) {
    return Point3D();
  }
  Point3D V = -ray.direction.unit();
  Point3D R = iInfo.normal * (2. * ndotl) - L;
  double rdotv = Point3D::Dot(R, V);
  if (rdotv <= 0) {
    return Point3D();
  }
  return _specular * material.specular *
         (pow(rdotv, material.specularFallOff) * spot *
          Attenuation(_constAtten, _linearAtten, _quadAtten, dist));
}

bool SpotLight::isInShadow(const RayShapeIntersectionInfo &iInfo,
                           const Shape &shape, unsigned int tIdx) const {
  Point3D delta = _location - iInfo.position;
  double dist = delta.length();
  if (dist <= 2. * RayBias) {
    return false;
  }
  Ray3D ray(iInfo.position, delta / dist);
  bool blocked = false;
  Shape::RayIntersectionKernel kernel = [&](const Shape::ShapeProcessingInfo &,
                                            const RayShapeIntersectionInfo &) {
    blocked = true;
    return true;
  };
  shape.processFirstIntersection(
      ray, BoundingBox1D(RayBias, dist - RayBias), [](double) { return true; },
      kernel, Shape::ShapeProcessingInfo(), tIdx);
  return blocked;
}

Point3D SpotLight::transparency(const RayShapeIntersectionInfo &iInfo,
                                const Shape &shape, Point3D cLimit,
                                unsigned int samples, unsigned int tIdx) const {
  Point3D delta = _location - iInfo.position;
  double dist = delta.length();
  Point3D trans(1.0, 1.0, 1.0);
  if (dist <= 2. * RayBias) {
    return trans;
  }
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
      ray, BoundingBox1D(RayBias, dist - RayBias), [](double) { return true; },
      kernel, Shape::ShapeProcessingInfo(), tIdx);
  return trans;
}

void SpotLight::drawOpenGL(int index, GLSLProgram *glslProgram) const {
  GLfloat ambient[4] = {(GLfloat)_ambient[0], (GLfloat)_ambient[1], (GLfloat)_ambient[2], 1.f};
  GLfloat diffuse[4] = {(GLfloat)_diffuse[0], (GLfloat)_diffuse[1], (GLfloat)_diffuse[2], 1.f};
  GLfloat specular[4] = {(GLfloat)_specular[0], (GLfloat)_specular[1], (GLfloat)_specular[2], 1.f};
  GLfloat position[4] = {(GLfloat)_location[0], (GLfloat)_location[1], (GLfloat)_location[2], 1.f};
  GLfloat direction[3] = {(GLfloat)_direction[0], (GLfloat)_direction[1], (GLfloat)_direction[2]};
  float cutoff = (float)(_cutOffAngle * 180.0 / Pi);
  if (cutoff < 0.f) cutoff = 0.f;
  if (cutoff > 90.f) cutoff = 90.f;
  float exponent = (float)_dropOffRate;
  if (exponent < 0.f) exponent = 0.f;
  if (exponent > 128.f) exponent = 128.f;
  GLenum light = GL_LIGHT0 + index;
  glLightfv(light, GL_AMBIENT, ambient);
  glLightfv(light, GL_DIFFUSE, diffuse);
  glLightfv(light, GL_SPECULAR, specular);
  glLightfv(light, GL_POSITION, position);
  glLightfv(light, GL_SPOT_DIRECTION, direction);
  glLightf(light, GL_SPOT_CUTOFF, cutoff);
  glLightf(light, GL_SPOT_EXPONENT, exponent);
  glLightf(light, GL_CONSTANT_ATTENUATION, (GLfloat)_constAtten);
  glLightf(light, GL_LINEAR_ATTENUATION, (GLfloat)_linearAtten);
  glLightf(light, GL_QUADRATIC_ATTENUATION, (GLfloat)_quadAtten);
  glEnable(light);

  ASSERT_OPEN_GL_STATE();
}
