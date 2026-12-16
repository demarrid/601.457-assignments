#include "cone.h"
#include "scene.h"
#include <Util/exceptions.h>
#include <Util/polynomial.h>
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
  for (int i = 0; i < n; i++)
    if (fabs(hits[i].t - t) < 1e-6)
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

int ConeHits(Point3D center, double radius, double height, const Ray3D &ray,
             Hit *hits) {
  double h = fabs(height);
  if (h <= Epsilon)
    return 0;
  double ox = ray.position[0] - center[0];
  double oy = ray.position[1] - center[1];
  double oz = ray.position[2] - center[2];
  double dx = ray.direction[0], dy = ray.direction[1], dz = ray.direction[2];
  double yTip = h * 0.5, yBase = -h * 0.5;
  double k = radius / h;
  double k2 = k * k;
  int n = 0;
  double A = dx * dx + dz * dz - k2 * dy * dy;
  double B = 2. * (ox * dx + oz * dz + k2 * (yTip - oy) * dy);
  double C = ox * ox + oz * oz - k2 * (yTip - oy) * (yTip - oy);
  auto onSide = [&](double t) {
    double y = oy + t * dy;
    if (y < yBase - 1e-6 || y > yTip + 1e-6)
      return;
    double x = ox + t * dx, z = oz + t * dz;
    double ny = k2 * (yTip - y);
    AddHit(hits, n, t, Point3D(x, ny, z));
  };
  if (fabs(A) < 1e-12) {
    if (fabs(B) > 1e-12)
      onSide(-C / B);
  } else {
    double disc = B * B - 4. * A * C;
    if (disc >= 0) {
      double s = sqrt(disc);
      onSide((-B - s) / (2. * A));
      if (disc > 0)
        onSide((-B + s) / (2. * A));
    }
  }
  if (fabs(dy) > 1e-12) {
    double t = (yBase - oy) / dy;
    double x = ox + t * dx, z = oz + t * dz;
    if (x * x + z * z <= radius * radius + 1e-8)
      AddHit(hits, n, t, Point3D(0., -1., 0.));
  }
  return n;
}
} // namespace

//////////
// Cone //
//////////

void Cone::init(const LocalSceneData &data) {
  if (_materialIndex < 0)
    THROW("negative material index: ", _materialIndex);
  else if (_materialIndex >= data.materials.size())
    THROW("material index out of bounds: ", _materialIndex,
          " <= ", data.materials.size());
  else
    _material = &data.materials[_materialIndex];
  _primitiveNum = 1;
}

void Cone::updateBoundingBox(void) {
  double h = fabs(height) * 0.5, r = fabs(radius);
  _bBox =
      BoundingBox3D(center + Point3D(-r, -h, -r), center + Point3D(r, h, r));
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

void Cone::initOpenGL(void) {
  int n = (int)OpenGLTessellationComplexity;
  if (n < 3) n = 3;
  double r = fabs(radius);
  double h = fabs(height);
  double yTip = center[1] + h * 0.5;
  double yBase = center[1] - h * 0.5;
  double nl = sqrt(h * h + r * r);
  if (nl <= Epsilon) nl = 1;
  std::vector<GLfloat> pos, nrm, tex;
  std::vector<GLuint> idx;
  auto add = [&](double x, double y, double z, double nx, double ny, double nz, double u, double v) {
    pos.push_back((GLfloat)x); pos.push_back((GLfloat)y); pos.push_back((GLfloat)z);
    nrm.push_back((GLfloat)nx); nrm.push_back((GLfloat)ny); nrm.push_back((GLfloat)nz);
    tex.push_back((GLfloat)u); tex.push_back((GLfloat)v);
  };
  for (int i = 0; i < n; i++) {
    double t0 = 2.0 * Pi * i / n;
    double t1 = 2.0 * Pi * (i + 1) / n;
    double c0 = cos(t0), s0 = sin(t0), c1 = cos(t1), s1 = sin(t1);
    double n0x = h * c0 / nl, n0z = h * s0 / nl, ny = r / nl;
    double n1x = h * c1 / nl, n1z = h * s1 / nl;
    GLuint base = (GLuint)(pos.size() / 3);
    add(center[0], yTip, center[2], n0x, ny, n0z, (double)i / n, 1);
    add(center[0] + r * c1, yBase, center[2] + r * s1, n1x, ny, n1z, (double)(i + 1) / n, 0);
    add(center[0] + r * c0, yBase, center[2] + r * s0, n0x, ny, n0z, (double)i / n, 0);
    idx.push_back(base); idx.push_back(base + 1); idx.push_back(base + 2);
  }
  GLuint botCenter = (GLuint)(pos.size() / 3);
  add(center[0], yBase, center[2], 0, -1, 0, 0.5, 0.5);
  for (int i = 0; i <= n; i++) {
    double t = 2.0 * Pi * i / n;
    add(center[0] + r * cos(t), yBase, center[2] + r * sin(t), 0, -1, 0, 0.5 + 0.5 * cos(t), 0.5 + 0.5 * sin(t));
  }
  for (int i = 0; i < n; i++) {
    idx.push_back(botCenter);
    idx.push_back(botCenter + 1 + (GLuint)i);
    idx.push_back(botCenter + 1 + (GLuint)i + 1);
  }
  UploadMesh(_vertexBufferID, _elementBufferID, pos, nrm, tex, idx);
  ASSERT_OPEN_GL_STATE();
}

bool Cone::processFirstIntersection(const Ray3D &ray,
                                    const BoundingBox1D &range,
                                    const RayIntersectionFilter &rFilter,
                                    const RayIntersectionKernel &rKernel,
                                    ShapeProcessingInfo spInfo,
                                    unsigned int tIdx) const {
  RayTracingStats::IncrementRayPrimitiveIntersectionNum();
  spInfo.material = _material;

  Hit hits[4];
  int n = ConeHits(center, radius, height, ray, hits);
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

int Cone::processAllIntersections(const Ray3D &ray, const BoundingBox1D &range,
                                  const RayIntersectionFilter &rFilter,
                                  const RayIntersectionKernel &rKernel,
                                  ShapeProcessingInfo spInfo,
                                  unsigned int tIdx) const {
  RayTracingStats::IncrementRayPrimitiveIntersectionNum();
  spInfo.material = _material;

  Hit hits[4];
  int n = ConeHits(center, radius, height, ray, hits);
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
bool Cone::isInside(Point3D p) const {
  double h = fabs(height);
  if (h <= Epsilon)
    return false;
  double y = p[1] - center[1];
  double yTip = h * 0.5, yBase = -h * 0.5;
  if (y < yBase || y > yTip)
    return false;
  double rad = radius * (yTip - y) / h;
  double x = p[0] - center[0], z = p[2] - center[2];
  return x * x + z * z <= rad * rad;
}

void Cone::drawOpenGL(GLSLProgram *glslProgram) const {
  if (!Scene::drawShape(_material)) return;
  if (_material)
    _material->drawOpenGL(glslProgram);
  DrawMesh(_vertexBufferID, _elementBufferID);
  ASSERT_OPEN_GL_STATE();
}
