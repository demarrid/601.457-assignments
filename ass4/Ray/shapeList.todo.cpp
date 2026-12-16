#include "shapeList.h"
#include "triangle.h"
#include <Util/MultiThreading.h>
#include <Util/exceptions.h>
#include <algorithm>
#include <deque>

using namespace Ray;
using namespace Util;

namespace {
bool Overlaps(const BoundingBox1D &range, const BoundingBox1D &span) {
  if (span.isEmpty() || range.isEmpty())
    return false;
  return span[0][0] <= range[1][0] && span[1][0] >= range[0][0];
}

struct HitStack {
  std::deque<std::vector<ShapeBoundingBoxHit>> pool;
  int top = 0;
  int acquire(void) {
    if (top == (int)pool.size())
      pool.emplace_back();
    int idx = top++;
    pool[idx].clear();
    return idx;
  }
  void release(void) { --top; }
  std::vector<ShapeBoundingBoxHit> &operator[](int idx) { return pool[idx]; }
};

HitStack &Hits(void) {
  thread_local HitStack stack;
  return stack;
}

struct HitScope {
  int idx;
  HitScope(void) { idx = Hits().acquire(); }
  ~HitScope(void) { Hits().release(); }
  std::vector<ShapeBoundingBoxHit> &get(void) { return Hits()[idx]; }
};

struct ClosestHit {
  bool hit;
  double t;
  RayShapeIntersectionInfo info;
  Shape::ShapeProcessingInfo spInfo;
  ClosestHit(double tMax) : hit(false), t(tMax) {}
};

void ConsiderShape(const Shape *shape, const Ray3D &ray,
                   const BoundingBox1D &range,
                   const Shape::RayIntersectionFilter &filter,
                   const Shape::ShapeProcessingInfo &spInfo, unsigned int tIdx,
                   ClosestHit &best, bool flipNormal) {
  if (!shape)
    return;
  BoundingBox1D span = shape->boundingBox().intersect(ray);
  if (!Overlaps(range, span) || span[0][0] >= best.t)
    return;
  double tMax = best.t < range[1][0] ? best.t : range[1][0];
  if (!(range[0][0] < tMax))
    return;
  BoundingBox1D narrowed(range[0][0], tMax);
  Shape::RayIntersectionKernel kernel =
      [&](const Shape::ShapeProcessingInfo &sp,
          const RayShapeIntersectionInfo &info) {
        if (info.t < best.t) {
          best.hit = true;
          best.t = info.t;
          best.info = info;
          best.spInfo = sp;
          if (flipNormal)
            best.info.normal *= -1.;
        }
        return true;
      };
  shape->processFirstIntersection(ray, narrowed, filter, kernel, spInfo, tIdx);
}
} // namespace

////////////////
// Difference //
////////////////
void Difference::updateBoundingBox(void) {
  _shape0->updateBoundingBox();
  _shape1->updateBoundingBox();
  _bBox = _shape0->boundingBox();
}

bool Difference::processFirstIntersection(const Ray3D &ray,
                                          const BoundingBox1D &range,
                                          const RayIntersectionFilter &rFilter,
                                          const RayIntersectionKernel &rKernel,
                                          ShapeProcessingInfo spInfo,
                                          unsigned int tIdx) const {
  ClosestHit best(range[1][0]);
  RayIntersectionFilter filter0 = [&](double t) {
    if (!rFilter(t))
      return false;
    return !_shape1->isInside(ray(t));
  };
  RayIntersectionFilter filter1 = [&](double t) {
    if (!rFilter(t))
      return false;
    return _shape0->isInside(ray(t));
  };
  ConsiderShape(_shape0, ray, range, filter0, spInfo, tIdx, best, false);
  ConsiderShape(_shape1, ray, range, filter1, spInfo, tIdx, best, true);
  if (!best.hit)
    return false;
  rKernel(best.spInfo, best.info);
  return true;
}

int Difference::processAllIntersections(const Ray3D &ray,
                                        const BoundingBox1D &range,
                                        const RayIntersectionFilter &rFilter,
                                        const RayIntersectionKernel &rKernel,
                                        ShapeProcessingInfo spInfo,
                                        unsigned int tIdx) const {
  int count = 0;
  bool keep = true;
  RayIntersectionFilter filter0 = [&](double t) {
    if (!rFilter(t))
      return false;
    return !_shape1->isInside(ray(t));
  };
  RayIntersectionFilter filter1 = [&](double t) {
    if (!rFilter(t))
      return false;
    return _shape0->isInside(ray(t));
  };
  auto consume = [&](const ShapeProcessingInfo &sp,
                     const RayShapeIntersectionInfo &info, bool flip) {
    if (!keep)
      return false;
    RayShapeIntersectionInfo hit = info;
    if (flip)
      hit.normal *= -1.;
    bool cont = rKernel(sp, hit);
    count++;
    if (!cont)
      keep = false;
    return cont;
  };
  if (Overlaps(range, _shape0->boundingBox().intersect(ray))) {
    RayIntersectionKernel kernel = [&](const ShapeProcessingInfo &sp,
                                       const RayShapeIntersectionInfo &info) {
      return consume(sp, info, false);
    };
    _shape0->processAllIntersections(ray, range, filter0, kernel, spInfo, tIdx);
  }
  if (keep && Overlaps(range, _shape1->boundingBox().intersect(ray))) {
    RayIntersectionKernel kernel = [&](const ShapeProcessingInfo &sp,
                                       const RayShapeIntersectionInfo &info) {
      return consume(sp, info, true);
    };
    _shape1->processAllIntersections(ray, range, filter1, kernel, spInfo, tIdx);
  }
  return count;
}
bool Difference::isInside(Util::Point3D p) const {
  return _shape0->isInside(p) && !_shape1->isInside(p);
}

///////////////
// ShapeList //
///////////////
bool ShapeList::processFirstIntersection(const Ray3D &ray,
                                         const BoundingBox1D &range,
                                         const RayIntersectionFilter &rFilter,
                                         const RayIntersectionKernel &rKernel,
                                         ShapeProcessingInfo spInfo,
                                         unsigned int tIdx) const {
  HitScope scope;
  std::vector<ShapeBoundingBoxHit> &hits = scope.get();
  hits.reserve(shapes.size());
  for (unsigned int i = 0; i < shapes.size(); i++) {
    BoundingBox1D span = shapes[i]->boundingBox().intersect(ray);
    if (!Overlaps(range, span))
      continue;
    ShapeBoundingBoxHit hit;
    hit.t = span[0][0];
    hit.shape = shapes[i];
    hits.push_back(hit);
  }
  if (!hits.size())
    return false;
  std::sort(hits.begin(), hits.end(), ShapeBoundingBoxHit::Compare);

  bool found = false;
  double bestT = range[1][0];
  RayShapeIntersectionInfo bestInfo;
  ShapeProcessingInfo bestSp;
  for (unsigned int i = 0; i < hits.size(); i++) {
    if (hits[i].t >= bestT)
      break;
    double tMax = bestT < range[1][0] ? bestT : range[1][0];
    if (!(range[0][0] < tMax))
      break;
    BoundingBox1D narrowed(range[0][0], tMax);
    RayIntersectionKernel kernel = [&](const ShapeProcessingInfo &sp,
                                       const RayShapeIntersectionInfo &info) {
      if (info.t < bestT) {
        found = true;
        bestT = info.t;
        bestInfo = info;
        bestSp = sp;
      }
      return true;
    };
    hits[i].shape->processFirstIntersection(ray, narrowed, rFilter, kernel,
                                            spInfo, tIdx);
  }
  if (!found)
    return false;
  rKernel(bestSp, bestInfo);
  return true;
}

int ShapeList::processAllIntersections(const Ray3D &ray,
                                       const BoundingBox1D &range,
                                       const RayIntersectionFilter &rFilter,
                                       const RayIntersectionKernel &rKernel,
                                       ShapeProcessingInfo spInfo,
                                       unsigned int tIdx) const {
  HitScope scope;
  std::vector<ShapeBoundingBoxHit> &hits = scope.get();
  hits.reserve(shapes.size());
  for (unsigned int i = 0; i < shapes.size(); i++) {
    BoundingBox1D span = shapes[i]->boundingBox().intersect(ray);
    if (!Overlaps(range, span))
      continue;
    ShapeBoundingBoxHit hit;
    hit.t = span[0][0];
    hit.shape = shapes[i];
    hits.push_back(hit);
  }
  if (!hits.size())
    return 0;
  std::sort(hits.begin(), hits.end(), ShapeBoundingBoxHit::Compare);

  int count = 0;
  bool keep = true;
  for (unsigned int i = 0; i < hits.size() && keep; i++) {
    RayIntersectionKernel kernel = [&](const ShapeProcessingInfo &sp,
                                       const RayShapeIntersectionInfo &info) {
      if (!keep)
        return false;
      bool cont = rKernel(sp, info);
      count++;
      if (!cont)
        keep = false;
      return cont;
    };
    hits[i].shape->processAllIntersections(ray, range, rFilter, kernel, spInfo,
                                           tIdx);
  }
  return count;
}
bool ShapeList::isInside(Point3D p) const {
  for (unsigned int i = 0; i < shapes.size(); i++)
    if (shapes[i]->isInside(p))
      return true;
  return false;
}

void ShapeList::init(const LocalSceneData &data) {
  for (int i = 0; i < shapes.size(); i++)
    shapes[i]->init(data);
  _primitiveNum = 0;
  for (int i = 0; i < shapes.size(); i++)
    _primitiveNum += shapes[i]->primitiveNum();
}

void ShapeList::updateBoundingBox(void) {
  _bBox = BoundingBox3D();
  for (int i = 0; i < (int)shapes.size(); i++) {
    shapes[i]->updateBoundingBox();
    _bBox += shapes[i]->boundingBox();
  }
}

void ShapeList::initOpenGL(void) {
  // Initialize the children
  for (int i = 0; i < shapes.size(); i++)
    shapes[i]->initOpenGL();
}

void ShapeList::drawOpenGL(GLSLProgram *glslProgram) const {
  for (int i = 0; i < (int)shapes.size(); i++)
    shapes[i]->drawOpenGL(glslProgram);

  // Sanity check to make sure that OpenGL state is good
  ASSERT_OPEN_GL_STATE();
}

/////////////////
// AffineShape //
/////////////////

bool AffineShape::isInside(Point3D p) const {
  return _shape->isInside(getInverseMatrix() * p);
}

void AffineShape::updateBoundingBox(void) {
  _shape->updateBoundingBox();
  BoundingBox3D child = _shape->boundingBox();
  _bBox = getMatrix() * child;
  if (child.isEmpty())
    return;
  for (int d = 0; d < 3; d++) {
    double ext = _bBox[1][d] - _bBox[0][d];
    double pad = ext > 1e-4 ? ext * 1e-4 : 1e-4;
    _bBox[0][d] -= pad;
    _bBox[1][d] += pad;
  }
}

void AffineShape::drawOpenGL(GLSLProgram *glslProgram) const {
  Matrix4D m = getMatrix().transpose();
  glPushMatrix();
  glMultMatrixd(&m(0, 0));
  _shape->drawOpenGL(glslProgram);
  glPopMatrix();

  // Sanity check to make sure that OpenGL state is good
  ASSERT_OPEN_GL_STATE();
}

///////////////////////
// StaticAffineShape //
///////////////////////
void StaticAffineShape::init(const LocalSceneData &data) {
  _inverseTransform = _localTransform.inverse();
  _normalTransform = Matrix3D(_inverseTransform.transpose());
  _shape->init(data);
  _primitiveNum = _shape->primitiveNum();
}

//////////////////
// TriangleList //
//////////////////

void TriangleList::drawOpenGL(GLSLProgram *glslProgram) const {
  if (!Scene::drawShape(_material)) return;
  if (Scene::renderPass == 1) Scene::noteMirror(_material);
  if (_material)
    _material->drawOpenGL(glslProgram);
  glBindBuffer(GL_ARRAY_BUFFER, _vertexBufferID);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, _elementBufferID);
  glEnableClientState(GL_VERTEX_ARRAY);
  glEnableClientState(GL_NORMAL_ARRAY);
  glEnableClientState(GL_TEXTURE_COORD_ARRAY);
  glVertexPointer(3, GL_FLOAT, 0, (GLvoid *)0);
  glNormalPointer(GL_FLOAT, 0, (GLvoid *)(sizeof(GLfloat) * _vNum * 3));
  glTexCoordPointer(2, GL_FLOAT, 0, (GLvoid *)(sizeof(GLfloat) * _vNum * 6));
  glDrawElements(GL_TRIANGLES, _tNum * 3, GL_UNSIGNED_INT, (GLvoid *)0);
  glDisableClientState(GL_VERTEX_ARRAY);
  glDisableClientState(GL_NORMAL_ARRAY);
  glDisableClientState(GL_TEXTURE_COORD_ARRAY);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);

  // Sanity check to make sure that OpenGL state is good
  ASSERT_OPEN_GL_STATE();
}

void TriangleList::init(const LocalSceneData &data) {
  // Set the vertex and material pointers
  _vertices = &data.vertices[0];
  _vNum = (unsigned int)data.vertices.size();
  if (_materialIndex >= data.materials.size())
    THROW("shape specifies a material that is out of bounds: ", _materialIndex,
          " <= ", data.materials.size());
  else if (_materialIndex < 0)
    THROW("negative material index: ", _materialIndex);
  else
    _material = &data.materials[_materialIndex];

  ShapeList::init(data);
}

void TriangleList::initOpenGL(void) {
  ShapeList::initOpenGL();

  // Initialize the vertex and element buffer objects
  std::vector<TriangleIndex> triangles;
  addTrianglesOpenGL(triangles);
  _tNum = (unsigned int)triangles.size();

  GLfloat *vertexData = new GLfloat[_vNum * (3 + 3 + 2)];
  GLfloat *v = vertexData + _vNum * 0;
  GLfloat *n = vertexData + _vNum * 3;
  GLfloat *t = vertexData + _vNum * 6;

  for (int i = 0; i < (int)_vNum; i++) {
    for (int j = 0; j < 3; j++)
      v[3 * i + j] = (GLfloat)_vertices[i].position[j];
    for (int j = 0; j < 3; j++)
      n[3 * i + j] = (GLfloat)_vertices[i].normal[j];
    for (int j = 0; j < 2; j++)
      t[2 * i + j] = (GLfloat)_vertices[i].texCoordinate[j];
  }
  glGenBuffers(1, &_vertexBufferID);
  glBindBuffer(GL_ARRAY_BUFFER, _vertexBufferID);
  glBufferData(GL_ARRAY_BUFFER, 8 * _vNum * sizeof(GLfloat), vertexData,
               GL_STATIC_DRAW);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
  delete[] vertexData;

  glGenBuffers(1, &_elementBufferID);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, _elementBufferID);
  glBufferData(GL_ELEMENT_ARRAY_BUFFER, triangles.size() * sizeof(GLuint) * 3,
               &triangles[0][0], GL_STATIC_DRAW);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);

  // Sanity check to make sure that OpenGL state is good
  ASSERT_OPEN_GL_STATE();
}

///////////
// Union //
///////////
bool Union::processFirstIntersection(const Ray3D &ray,
                                     const BoundingBox1D &range,
                                     const RayIntersectionFilter &rFilter,
                                     const RayIntersectionKernel &rKernel,
                                     ShapeProcessingInfo spInfo,
                                     unsigned int tIdx) const {
  ClosestHit best(range[1][0]);
  const std::vector<Shape *> &shapes = _shapeList.shapes;
  for (int i = 0; i < (int)shapes.size(); i++) {
    RayIntersectionFilter filter = [&, i](double t) {
      if (!rFilter(t))
        return false;
      Point3D p = ray(t);
      for (int j = 0; j < (int)shapes.size(); j++)
        if (j != i && shapes[j]->isInside(p))
          return false;
      return true;
    };
    ConsiderShape(shapes[i], ray, range, filter, spInfo, tIdx, best, false);
  }
  if (!best.hit)
    return false;
  rKernel(best.spInfo, best.info);
  return true;
}

int Union::processAllIntersections(const Ray3D &ray, const BoundingBox1D &range,
                                   const RayIntersectionFilter &rFilter,
                                   const RayIntersectionKernel &rKernel,
                                   ShapeProcessingInfo spInfo,
                                   unsigned int tIdx) const {
  int count = 0;
  bool keep = true;
  const std::vector<Shape *> &shapes = _shapeList.shapes;
  for (int i = 0; i < (int)shapes.size() && keep; i++) {
    if (!Overlaps(range, shapes[i]->boundingBox().intersect(ray)))
      continue;
    RayIntersectionFilter filter = [&, i](double t) {
      if (!rFilter(t))
        return false;
      Point3D p = ray(t);
      for (int j = 0; j < (int)shapes.size(); j++)
        if (j != i && shapes[j]->isInside(p))
          return false;
      return true;
    };
    RayIntersectionKernel kernel = [&](const ShapeProcessingInfo &sp,
                                       const RayShapeIntersectionInfo &info) {
      if (!keep)
        return false;
      bool cont = rKernel(sp, info);
      count++;
      if (!cont)
        keep = false;
      return cont;
    };
    shapes[i]->processAllIntersections(ray, range, filter, kernel, spInfo,
                                       tIdx);
  }
  return count;
}
void Union::init(const LocalSceneData &data) {
  _shapeList.init(data);
  _primitiveNum = _shapeList.primitiveNum();
}

void Union::updateBoundingBox(void) {
  _shapeList.updateBoundingBox();
  _bBox = _shapeList.boundingBox();
}

bool Union::isInside(Point3D p) const {
  for (unsigned int i = 0; i < _shapeList.shapes.size(); i++)
    if (_shapeList.shapes[i]->isInside(p))
      return true;
  return false;
}

//////////////////
// Intersection //
//////////////////
bool Intersection::processFirstIntersection(
    const Ray3D &ray, const BoundingBox1D &range,
    const RayIntersectionFilter &rFilter, const RayIntersectionKernel &rKernel,
    ShapeProcessingInfo spInfo, unsigned int tIdx) const {
  ClosestHit best(range[1][0]);
  const std::vector<Shape *> &shapes = _shapeList.shapes;
  for (int i = 0; i < (int)shapes.size(); i++) {
    RayIntersectionFilter filter = [&, i](double t) {
      if (!rFilter(t))
        return false;
      Point3D p = ray(t);
      for (int j = 0; j < (int)shapes.size(); j++)
        if (j != i && !shapes[j]->isInside(p))
          return false;
      return true;
    };
    ConsiderShape(shapes[i], ray, range, filter, spInfo, tIdx, best, false);
  }
  if (!best.hit)
    return false;
  rKernel(best.spInfo, best.info);
  return true;
}

int Intersection::processAllIntersections(const Ray3D &ray,
                                          const BoundingBox1D &range,
                                          const RayIntersectionFilter &rFilter,
                                          const RayIntersectionKernel &rKernel,
                                          ShapeProcessingInfo spInfo,
                                          unsigned int tIdx) const {
  int count = 0;
  bool keep = true;
  const std::vector<Shape *> &shapes = _shapeList.shapes;
  for (int i = 0; i < (int)shapes.size() && keep; i++) {
    if (!Overlaps(range, shapes[i]->boundingBox().intersect(ray)))
      continue;
    RayIntersectionFilter filter = [&, i](double t) {
      if (!rFilter(t))
        return false;
      Point3D p = ray(t);
      for (int j = 0; j < (int)shapes.size(); j++)
        if (j != i && !shapes[j]->isInside(p))
          return false;
      return true;
    };
    RayIntersectionKernel kernel = [&](const ShapeProcessingInfo &sp,
                                       const RayShapeIntersectionInfo &info) {
      if (!keep)
        return false;
      bool cont = rKernel(sp, info);
      count++;
      if (!cont)
        keep = false;
      return cont;
    };
    shapes[i]->processAllIntersections(ray, range, filter, kernel, spInfo,
                                       tIdx);
  }
  return count;
}
void Intersection::init(const LocalSceneData &data) {
  _shapeList.init(data);
  _primitiveNum = _shapeList.primitiveNum();
}

void Intersection::updateBoundingBox(void) {
  _bBox = BoundingBox3D();
  bool first = true;
  for (int i = 0; i < (int)_shapeList.shapes.size(); i++) {
    _shapeList.shapes[i]->updateBoundingBox();
    if (first) {
      _bBox = _shapeList.shapes[i]->boundingBox();
      first = false;
    } else
      _bBox ^= _shapeList.shapes[i]->boundingBox();
  }
}

bool Intersection::isInside(Point3D p) const {
  if (!_shapeList.shapes.size())
    return false;
  for (unsigned int i = 0; i < _shapeList.shapes.size(); i++)
    if (!_shapeList.shapes[i]->isInside(p))
      return false;
  return true;
}
