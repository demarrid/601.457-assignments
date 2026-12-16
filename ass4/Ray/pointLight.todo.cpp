#include "pointLight.h"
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

Ray3D ToLight(Point3D from, Point3D to, double &dist) {
  Point3D delta = to - from;
  dist = delta.length();
  if (dist <= RayBias)
    return Ray3D(from, Point3D());
  return Ray3D(from, delta / dist);
}
} // namespace

////////////////
// PointLight //
////////////////

Point3D PointLight::getAmbient(Ray3D ray, const RayShapeIntersectionInfo &iInfo,
                               const Material &material) const {
  return _ambient * material.ambient;
}

Point3D PointLight::getDiffuse(Ray3D ray, const RayShapeIntersectionInfo &iInfo,
                               const Material &material) const {
  Point3D delta = _location - iInfo.position;
  double dist = delta.length();

  if (dist <= Epsilon) {
    return Point3D();
  }

  Point3D L = delta / dist;
  double ndotl = Point3D::Dot(iInfo.normal, L);

  if (ndotl <= 0) {
    return Point3D();
  }

  return _diffuse * material.diffuse *
         (ndotl * Attenuation(_constAtten, _linearAtten, _quadAtten, dist));
}

Point3D PointLight::getSpecular(Ray3D ray,
                                const RayShapeIntersectionInfo &iInfo,
                                const Material &material) const {
  Point3D delta = _location - iInfo.position;
  double dist = delta.length();
  if (dist <= Epsilon || ray.direction.squareNorm() <= Epsilon)
    return Point3D();
  Point3D L = delta / dist;
  double ndotl = Point3D::Dot(iInfo.normal, L);
  if (ndotl <= 0)
    return Point3D();
  Point3D V = -ray.direction.unit();
  Point3D R = iInfo.normal * (2. * ndotl) - L;
  double rdotv = Point3D::Dot(R, V);
  if (rdotv <= 0)
    return Point3D();
  return _specular * material.specular *
         (pow(rdotv, material.specularFallOff) *
          Attenuation(_constAtten, _linearAtten, _quadAtten, dist));
}

bool PointLight::isInShadow(const RayShapeIntersectionInfo &iInfo,
                            const Shape &shape, unsigned int tIdx) const {
  double dist;
  Ray3D ray = ToLight(iInfo.position, _location, dist);
  if (dist <= 2. * RayBias) {
    return false;
  }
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

Point3D PointLight::transparency(const RayShapeIntersectionInfo &iInfo,
                                 const Shape &shape, Point3D cLimit,
                                 unsigned int samples,
                                 unsigned int tIdx) const {
  double dist;
  Ray3D ray = ToLight(iInfo.position, _location, dist);
  Point3D trans(1.0, 1.0, 1.0);
  if (dist <= 2. * RayBias) {
    return trans;
  }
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

void PointLight::drawOpenGL(int index, GLSLProgram *glslProgram) const {
  GLfloat ambient[4] = {(GLfloat)_ambient[0], (GLfloat)_ambient[1], (GLfloat)_ambient[2], 1.f};
  GLfloat diffuse[4] = {(GLfloat)_diffuse[0], (GLfloat)_diffuse[1], (GLfloat)_diffuse[2], 1.f};
  GLfloat specular[4] = {(GLfloat)_specular[0], (GLfloat)_specular[1], (GLfloat)_specular[2], 1.f};
  GLfloat position[4] = {(GLfloat)_location[0], (GLfloat)_location[1], (GLfloat)_location[2], 1.f};
  GLenum light = GL_LIGHT0 + index;
  glLightfv(light, GL_AMBIENT, ambient);
  glLightfv(light, GL_DIFFUSE, diffuse);
  glLightfv(light, GL_SPECULAR, specular);
  glLightfv(light, GL_POSITION, position);
  glLightf(light, GL_SPOT_CUTOFF, 180.f);
  glLightf(light, GL_CONSTANT_ATTENUATION, (GLfloat)_constAtten);
  glLightf(light, GL_LINEAR_ATTENUATION, (GLfloat)_linearAtten);
  glLightf(light, GL_QUADRATIC_ATTENUATION, (GLfloat)_quadAtten);
  if (Scene::renderPass == 0 && !Scene::shadowLightValid) {
    Scene::shadowLightPosition = _location;
    Scene::shadowLightValid = true;
  }
  glEnable(light);

  // Sanity check to make sure that OpenGL state is good
  ASSERT_OPEN_GL_STATE();
}
