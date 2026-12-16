#include "torus.h"
#include "scene.h"
#include <Util/exceptions.h>
#include <cmath>
#include <vector>


using namespace Ray;
using namespace Util;

namespace {
struct Hit {
  double t;
  Point3D n;
};

void AddHit(Hit *hits, int &n, double t, Point3D normal) {
  if (!(t == t))
    return;
  for (int i = 0; i < n; i++)
    if (fabs(hits[i].t - t) < 1e-5)
      return;
  if (n >= 4)
    return;
  hits[n].t = t;
  double len2 = normal.squareNorm();
  hits[n].n = len2 > Epsilon ? normal / sqrt(len2) : Point3D(0., 1., 0.);
  n++;
  for (int i = 1; i < n; i++) {
    Hit key = hits[i];
    int j = i - 1;
    while (j >= 0 && hits[j].t > key.t) {
      hits[j + 1] = hits[j];
      j--;
    }
    hits[j + 1] = key;
  }
}

int TorusHits(Point3D center, double R, double r, const Ray3D &ray, Hit *hits) {
  Point3D o = ray.position - center;
  Point3D d = ray.direction;
  double RR = R * R, rr = r * r;
  double a2 = d.squareNorm();
  double a1 = 2. * Point3D::Dot(o, d);
  double a0 = o.squareNorm() + RR - rr;
  double b2 = d[0] * d[0] + d[2] * d[2];
  double b1 = 2. * (o[0] * d[0] + o[2] * d[2]);
  double b0 = o[0] * o[0] + o[2] * o[2];
  double four = 4. * RR;
  Polynomial1D<4> poly(a0 * a0 - four * b0, 2. * a1 * a0 - four * b1,
                       2. * a2 * a0 + a1 * a1 - four * b2, 2. * a2 * a1,
                       a2 * a2);
  double roots[4];
  unsigned int nRoots = poly.roots(roots);
  if (nRoots > 4)
    nRoots = 4;
  int n = 0;
  double tol = 1e-2 * (rr > 1 ? rr : 1);
  for (unsigned int i = 0; i < nRoots; i++) {
    double t = roots[i];
    if (!(t == t))
      continue;
    Point3D q = o + d * t;
    double sum = q.squareNorm() + RR - rr;
    double f = sum * sum - four * (q[0] * q[0] + q[2] * q[2]);
    if (fabs(f) > tol * (fabs(sum) + four + 1.))
      continue;
    Point3D normal(q[0] * (sum - 2. * RR), q[1] * sum, q[2] * (sum - 2. * RR));
    AddHit(hits, n, t, normal);
  }
  return n;
}
} // namespace

///////////
// Torus //
///////////

void Torus::init(const LocalSceneData &data) {
  if (_materialIndex < 0)
    THROW("negative material index: ", _materialIndex);
  else if (_materialIndex >= data.materials.size())
    THROW("material index out of bounds: ", _materialIndex,
          " <= ", data.materials.size());
  else
    _material = &data.materials[_materialIndex];
  _primitiveNum = 1;
}
void Torus::updateBoundingBox(void) {
  double R = fabs(iRadius) + fabs(oRadius);
  Point3D h(R, fabs(oRadius), R);
  _bBox = BoundingBox3D(center - h, center + h);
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

void Torus::initOpenGL(void) {
  int n = (int)OpenGLTessellationComplexity;
  if (n < 3) n = 3;
  double R = fabs(iRadius);
  double r = fabs(oRadius);
  std::vector<GLfloat> pos, nrm, tex;
  std::vector<GLuint> idx;
  for (int i = 0; i <= n; i++) {
    double theta = 2.0 * Pi * i / n;
    for (int j = 0; j <= n; j++) {
      double phi = 2.0 * Pi * j / n;
      double cp = cos(phi), sp = sin(phi), ct = cos(theta), st = sin(theta);
      double nx = cp * ct, ny = sp, nz = cp * st;
      pos.push_back((GLfloat)(center[0] + (R + r * cp) * ct));
      pos.push_back((GLfloat)(center[1] + r * sp));
      pos.push_back((GLfloat)(center[2] + (R + r * cp) * st));
      nrm.push_back((GLfloat)nx);
      nrm.push_back((GLfloat)ny);
      nrm.push_back((GLfloat)nz);
      tex.push_back((GLfloat)i / n);
      tex.push_back((GLfloat)j / n);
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

bool Torus::processFirstIntersection(const Ray3D &ray,
                                     const BoundingBox1D &range,
                                     const RayIntersectionFilter &rFilter,
                                     const RayIntersectionKernel &rKernel,
                                     ShapeProcessingInfo spInfo,
                                     unsigned int tIdx) const {
  RayTracingStats::IncrementRayPrimitiveIntersectionNum();
  spInfo.material = _material;

  Hit hits[4];
  int n = TorusHits(center, iRadius, oRadius, ray, hits);
  for (int i = 0; i < n; i++) {
    if (!range.isInside(Point1D(hits[i].t)) || !rFilter(hits[i].t))
      continue;
    RayShapeIntersectionInfo info;
    info.t = hits[i].t;
    info.position = ray(hits[i].t);
    info.normal = hits[i].n;
    rKernel(spInfo, info);
    return true;
  }
  return false;
}

int Torus::processAllIntersections(const Ray3D &ray, const BoundingBox1D &range,
                                   const RayIntersectionFilter &rFilter,
                                   const RayIntersectionKernel &rKernel,
                                   ShapeProcessingInfo spInfo,
                                   unsigned int tIdx) const {
  RayTracingStats::IncrementRayPrimitiveIntersectionNum();
  spInfo.material = _material;

  Hit hits[4];
  int n = TorusHits(center, iRadius, oRadius, ray, hits);
  int count = 0;
  for (int i = 0; i < n; i++) {
    if (!range.isInside(Point1D(hits[i].t)) || !rFilter(hits[i].t))
      continue;
    RayShapeIntersectionInfo info;
    info.t = hits[i].t;
    info.position = ray(hits[i].t);
    info.normal = hits[i].n;
    count++;
    if (!rKernel(spInfo, info))
      return count;
  }
  return count;
}

bool Torus::isInside(Point3D p) const {
  Point3D q = p - center;
  double rho = sqrt(q[0] * q[0] + q[2] * q[2]);
  double dx = rho - iRadius;
  return dx * dx + q[1] * q[1] <= oRadius * oRadius;
}

void Torus::drawOpenGL(GLSLProgram *glslProgram) const {
  if (!Scene::drawShape(_material)) return;
  if (_material)
    _material->drawOpenGL(glslProgram);
  DrawMesh(_vertexBufferID, _elementBufferID);
  ASSERT_OPEN_GL_STATE();
}
