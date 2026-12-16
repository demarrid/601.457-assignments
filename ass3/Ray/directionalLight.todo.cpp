#include "directionalLight.h"
#include "scene.h"
#include <Util/exceptions.h>
#include <cmath>

using namespace Ray;
using namespace Util;

namespace {
const double RayBias = 1e-4;
}

//////////////////////
// DirectionalLight //
//////////////////////

Point3D DirectionalLight::getAmbient(Ray3D ray,
                                     const RayShapeIntersectionInfo &iInfo,
                                     const Material &material) const {
  return _ambient * material.ambient;
}

Point3D DirectionalLight::getDiffuse(Ray3D ray,
                                     const RayShapeIntersectionInfo &iInfo,
                                     const Material &material) const {
  Point3D L = -_direction;
  double ndotl = Point3D::Dot(iInfo.normal, L);
  if (ndotl <= 0)
    return Point3D();
  return _diffuse * material.diffuse * ndotl;
}

Point3D DirectionalLight::getSpecular(Ray3D ray,
                                      const RayShapeIntersectionInfo &iInfo,
                                      const Material &material) const {
  if (ray.direction.squareNorm() <= Epsilon) {
    return Point3D(); // inside
  }
  Point3D L = -_direction;
  double ndotl = Point3D::Dot(iInfo.normal, L);
  if (ndotl <= 0) {
    return Point3D(); // wrong direction, obvi
  }
  Point3D V = -ray.direction.unit();
  Point3D R = iInfo.normal * (2. * ndotl) - L;
  double rdotv = Point3D::Dot(R, V);
  if (rdotv <= 0) {
    return Point3D();
  }
  return _specular * material.specular * pow(rdotv, material.specularFallOff);
}

bool DirectionalLight::isInShadow(const RayShapeIntersectionInfo &iInfo,
                                  const Shape &shape, unsigned int tIdx) const {
  Ray3D ray(iInfo.position, -_direction);
  bool blocked = false;
  Shape::RayIntersectionKernel kernel = [&](const Shape::ShapeProcessingInfo &,
                                            const RayShapeIntersectionInfo &) {
    blocked = true;
    return true;
  };
  shape.processFirstIntersection(
      ray, BoundingBox1D(RayBias, Infinity), [](double) { return true; },
      kernel, Shape::ShapeProcessingInfo(), tIdx);
  return blocked;
}

Point3D DirectionalLight::transparency(const RayShapeIntersectionInfo &iInfo,
                                       const Shape &shape, Point3D cLimit,
                                       unsigned int samples,
                                       unsigned int tIdx) const {
  Ray3D ray(iInfo.position, -_direction);
  Point3D trans(1.0, 1.0, 1.0);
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
      ray, BoundingBox1D(RayBias, Infinity), [](double) { return true; },
      kernel, Shape::ShapeProcessingInfo(), tIdx);
  return trans;
}

void DirectionalLight::drawOpenGL(int index, GLSLProgram *glslProgram) const {
  GLfloat ambient[4] = {(GLfloat)_ambient[0], (GLfloat)_ambient[1], (GLfloat)_ambient[2], 1.f};
  GLfloat diffuse[4] = {(GLfloat)_diffuse[0], (GLfloat)_diffuse[1], (GLfloat)_diffuse[2], 1.f};
  GLfloat specular[4] = {(GLfloat)_specular[0], (GLfloat)_specular[1], (GLfloat)_specular[2], 1.f};
  GLfloat direction[4] = {(GLfloat)(-_direction[0]), (GLfloat)(-_direction[1]), (GLfloat)(-_direction[2]), 0.f};
  GLenum light = GL_LIGHT0 + index;
  glLightfv(light, GL_AMBIENT, ambient);
  glLightfv(light, GL_DIFFUSE, diffuse);
  glLightfv(light, GL_SPECULAR, specular);
  glLightfv(light, GL_POSITION, direction);
  glLightf(light, GL_SPOT_CUTOFF, 180.f);
  glEnable(light);

  // Sanity check to make sure that OpenGL state is good
  ASSERT_OPEN_GL_STATE();
}
