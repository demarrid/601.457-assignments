#include "sphere.h"
#include "scene.h"
#include <Util/exceptions.h>
#include <cmath>
#include <vector>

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
namespace {
void UploadMesh(GLuint &vbo, GLuint &ebo, const std::vector<GLfloat> &pos, const std::vector<GLfloat> &nrm, const std::vector<GLfloat> &tex, const std::vector<GLuint> &idx) {
  GLsizei vNum = (GLsizei)(pos.size() / 3);
  std::vector<GLfloat> data((size_t)vNum * 8);
  for (GLsizei i = 0; i < vNum; i++) {
    data[(size_t)i * 3 + 0] = pos[(size_t)i * 3 + 0];
    data[(size_t)i * 3 + 1] = pos[(size_t)i * 3 + 1];
    data[(size_t)i * 3 + 2] = pos[(size_t)i * 3 + 2];
    data[(size_t)vNum * 3 + (size_t)i * 3 + 0] = nrm[(size_t)i * 3 + 0];
    data[(size_t)vNum * 3 + (size_t)i * 3 + 1] = nrm[(size_t)i * 3 + 1];
    data[(size_t)vNum * 3 + (size_t)i * 3 + 2] = nrm[(size_t)i * 3 + 2];
    data[(size_t)vNum * 6 + (size_t)i * 2 + 0] = tex[(size_t)i * 2 + 0];
    data[(size_t)vNum * 6 + (size_t)i * 2 + 1] = tex[(size_t)i * 2 + 1];
  }
  if (!vbo) glGenBuffers(1, &vbo);
  glBindBuffer(GL_ARRAY_BUFFER, vbo);
  glBufferData(GL_ARRAY_BUFFER, data.size() * sizeof(GLfloat), data.empty() ? NULL : &data[0], GL_STATIC_DRAW);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
  if (!ebo) glGenBuffers(1, &ebo);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
  glBufferData(GL_ELEMENT_ARRAY_BUFFER, idx.size() * sizeof(GLuint), idx.empty() ? NULL : &idx[0], GL_STATIC_DRAW);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
}
void DrawMesh(GLuint vbo, GLuint ebo) {
  if (!vbo || !ebo) return;
  glBindBuffer(GL_ARRAY_BUFFER, vbo);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
  GLint vBytes = 0, eBytes = 0;
  glGetBufferParameteriv(GL_ARRAY_BUFFER, GL_BUFFER_SIZE, &vBytes);
  glGetBufferParameteriv(GL_ELEMENT_ARRAY_BUFFER, GL_BUFFER_SIZE, &eBytes);
  if (vBytes <= 0 || eBytes <= 0) return;
  GLsizei vNum = vBytes / (GLsizei)(8 * sizeof(GLfloat));
  glEnableClientState(GL_VERTEX_ARRAY);
  glEnableClientState(GL_NORMAL_ARRAY);
  glEnableClientState(GL_TEXTURE_COORD_ARRAY);
  glVertexPointer(3, GL_FLOAT, 0, (GLvoid *)0);
  glNormalPointer(GL_FLOAT, 0, (GLvoid *)(sizeof(GLfloat) * vNum * 3));
  glTexCoordPointer(2, GL_FLOAT, 0, (GLvoid *)(sizeof(GLfloat) * vNum * 6));
  glDrawElements(GL_TRIANGLES, eBytes / (GLsizei)sizeof(GLuint), GL_UNSIGNED_INT, (GLvoid *)0);
  glDisableClientState(GL_VERTEX_ARRAY);
  glDisableClientState(GL_NORMAL_ARRAY);
  glDisableClientState(GL_TEXTURE_COORD_ARRAY);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
}
}

void Sphere::initOpenGL(void) {
  int n = (int)OpenGLTessellationComplexity;
  if (n < 3) n = 3;
  double rad = fabs(radius);
  std::vector<GLfloat> pos, nrm, tex;
  std::vector<GLuint> idx;
  for (int i = 0; i <= n; i++) {
    double phi = Pi * i / n;
    for (int j = 0; j <= n; j++) {
      double theta = 2.0 * Pi * j / n;
      double nx = sin(phi) * cos(theta), ny = cos(phi), nz = sin(phi) * sin(theta);
      pos.push_back((GLfloat)(center[0] + rad * nx));
      pos.push_back((GLfloat)(center[1] + rad * ny));
      pos.push_back((GLfloat)(center[2] + rad * nz));
      nrm.push_back((GLfloat)nx);
      nrm.push_back((GLfloat)ny);
      nrm.push_back((GLfloat)nz);
      tex.push_back((GLfloat)j / n);
      tex.push_back((GLfloat)i / n);
    }
  }
  for (int i = 0; i < n; i++) {
    for (int j = 0; j < n; j++) {
      GLuint a = (GLuint)(i * (n + 1) + j);
      GLuint b = a + 1;
      GLuint c = a + (GLuint)(n + 1);
      GLuint d = c + 1;
      idx.push_back(a); idx.push_back(b); idx.push_back(d);
      idx.push_back(a); idx.push_back(d); idx.push_back(c);
    }
  }
  UploadMesh(_vertexBufferID, _elementBufferID, pos, nrm, tex, idx);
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
  if (!Scene::drawShape(_material)) return;
  if (_material)
    _material->drawOpenGL(glslProgram);
  DrawMesh(_vertexBufferID, _elementBufferID);
  ASSERT_OPEN_GL_STATE();
}
