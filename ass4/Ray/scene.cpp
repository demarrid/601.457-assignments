#include "scene.h"
#include "fileInstance.h"
#include "shapeList.h"
#include <Image/bmp.h>
#include <Util/MultiThreading.h>
#include <Util/ProgressBar.h>
#include <Util/cmdLineParser.h>
#include <Util/exceptions.h>
#include <cctype>
#include <cmath>
#include <fstream>
#include <random>
#include <sstream>

using namespace std;
using namespace Ray;
using namespace Util;
using namespace Image;

Scene::TraceOptions Scene::traceOptions = { 1u , 1u , 0.0 , 0.0 };
int Scene::renderPass = 0;
Point3D Scene::shadowLightPosition = Point3D();
bool Scene::shadowLightValid = false;
static Point3D MirrorNormal;
static double MirrorPlaneD = 0;
static bool MirrorReady = false;

bool Scene::drawShape( const Material *material )
{
	bool mirror = material && material->foo.size()>=6 && material->foo.compare( 0 , 6 , "mirror" )==0;
	bool noshadow = material && ( material->foo=="noshadow" || mirror );
	if( renderPass==1 ) return mirror;
	if( mirror ) return false;
	if( renderPass==3 && noshadow ) return false;
	return true;
}

void Scene::noteMirror( const Material *material )
{
	if( !material || MirrorReady ) return;
	std::string body = material->foo;
	for( int i=0 ; i<(int)body.size() ; i++ ) if( body[i]==',' ) body[i] = ' ';
	std::istringstream in( body );
	std::string tag;
	Point3D n;
	double d = 0;
	if( !( in >> tag >> n[0] >> n[1] >> n[2] >> d ) ) return;
	if( tag!="mirror" ) return;
	double len = sqrt( n.squareNorm() );
	if( len<=Epsilon ) return;
	MirrorNormal = n / len;
	MirrorPlaneD = d / len;
	MirrorReady = true;
}

namespace Ray {
string ReadDirective(istream &stream) {
  string directive;
  int c;
  // Ignore initial white-space
  while (isspace(c = stream.get()))
    ;
  // If the string does not start with a "#" character or "//", throw an error
  if (c == '/') {
    c = stream.get();
    if (c == '/') {
      string comment;
      std::getline(stream, comment);
      return ReadDirective(stream);
    } else
      THROW("directive must start with a \'#\' ", (char)c);
  } else if (c == '#')
    ;
  else
    THROW("directive must start with a \'#\' ", (char)c);
  // Initialize the string
  directive.resize(0);
  // Read in the characters, one by one, until the first white-space character
  // is reached
  while (!isspace(c = stream.get()))
    directive.push_back(c);
  // The last character read was not a white-space character, so put it back
  stream.unget();
  return directive;
}

void UnreadDirective(istream &stream, const string &directive) {
  // Put the characters of the directive back into the stream
  for (int i = 0; i < directive.size(); i++)
    stream.unget();
  // Put the '#' character back into the stream
  stream.unget();
}

Shape *ReadShape(std::istream &stream,
                 const std::unordered_map<std::string, BaseFactory<Shape> *>
                     &shapeFactories) {
  Shape *shape = NULL;
  string keyword;
  try {
    keyword = ReadDirective(stream);
  } catch (Util::Exception e) {
    THROW("failed to read directive: ", e.what());
  }

  std::unordered_map<std::string, BaseFactory<Shape> *>::const_iterator iter =
      shapeFactories.find(keyword);
  if (iter != shapeFactories.end()) {
    shape = iter->second->create();
    if (!shape)
      THROW("failed to allocate memory for ", keyword);
    stream >> *shape;
  } else
    THROW("unexpected shape directive: ", keyword);
  return shape;
}
} // namespace Ray

//////////////////////////////
// RayShapeIntersectionInfo //
//////////////////////////////
RayShapeIntersectionInfo::RayShapeIntersectionInfo(void) : t(Infinity) {}

bool RayShapeIntersectionInfo::operator<(
    const RayShapeIntersectionInfo &iInfo) const {
  return t < iInfo.t;
}
bool RayShapeIntersectionInfo::operator<(double t) const { return this->t < t; }

////////////
// Vertex //
////////////
namespace Ray {
istream &operator>>(istream &stream, Vertex &vertex) {
  stream >> vertex.position >> vertex.normal >> vertex.texCoordinate;
  if (!stream)
    THROW("Failed to parse vertex");
  double sz = vertex.normal.length();
  if (!sz)
    WARN("No normal specified for vertex");
  else
    vertex.normal /= sz;
  return stream;
}

ostream &operator<<(ostream &stream, const Vertex &vertex) {
  return stream << "#vertex  " << vertex.position << "  " << vertex.normal
                << "  " << vertex.texCoordinate;
}
} // namespace Ray

/////////////////////
// GlobalSceneData //
/////////////////////
unordered_map<string, BaseFactory<Light> *> GlobalSceneData::LightFactories;

GlobalSceneData::GlobalSceneData(void) : shader(NULL) {}

GlobalSceneData::~GlobalSceneData(void) {
  if (shader)
    delete shader;
}

namespace Ray {
ostream &operator<<(ostream &stream, const GlobalSceneData &data) {
  stream << data.camera << endl;
  if (data.shader)
    stream << *data.shader << endl;
  for (int i = 0; i < data.lights.size(); i++)
    stream << *data.lights[i] << endl;
  return stream;
}

istream &operator>>(istream &stream, GlobalSceneData &data) {
  while (true) {
    string keyword;
    try {
      keyword = ReadDirective(stream);
    } catch (Util::Exception e) {
      THROW("failed to read directive: ", e.what());
    }

    // Reading the camera
    if (keyword == "camera")
      stream >> data.camera;

    // Reading in the lights
    else if (GlobalSceneData::LightFactories.find(keyword) !=
             GlobalSceneData::LightFactories.end()) {
      Light *light = GlobalSceneData::LightFactories[keyword]->create();
      if (!light)
        THROW("failed to allocate memory for ", keyword);
      stream >> *light;
      data.lights.push_back(light);
    }

    // Reading in the shader
    else if (keyword == "shader") {
      if (data.shader)
        delete data.shader;
      data.shader = new Shader();
      if (!data.shader)
        THROW("failed to allocate memory for ", keyword);
      stream >> *data.shader;
    }

    // Otherwise we are reading beyond the local data
    else {
      UnreadDirective(stream, keyword);
      return stream;
    }
  }
  return stream;
}
} // namespace Ray

////////////////////
// LocalSceneData //
////////////////////
LocalSceneData::LocalSceneData(void) : keyFrameFile(NULL) {}

LocalSceneData::~LocalSceneData(void) {
  if (keyFrameFile)
    delete keyFrameFile;
}

void LocalSceneData::setCurrentTime(double t, int curveFit) {
  if (keyFrameFile) {
    double tt = t / keyFrameFile->keyFrameMatrices.duration();
    tt -= (int)tt;
    keyFrameFile->keyFrameMatrices.setCurrentValues(tt, curveFit);
  }
}

namespace Ray {
ostream &operator<<(ostream &stream, const LocalSceneData &data) {
  for (int i = 0; i < data.textures.size(); i++)
    stream << data.textures[i] << endl;
  for (int i = 0; i < data.materials.size(); i++)
    stream << data.materials[i] << endl;
  for (int i = 0; i < data.files.size(); i++)
    stream << data.files[i] << endl;
  for (int i = 0; i < data.vertices.size(); i++)
    stream << data.vertices[i] << endl;
  if (data.keyFrameFile)
    stream << *data.keyFrameFile << endl;
  return stream;
}

istream &operator>>(istream &stream, LocalSceneData &data) {
  while (true) {
    string keyword;
    try {
      keyword = ReadDirective(stream);
    } catch (Util::Exception e) {
      THROW("failed to read directive: ", e.what());
    }

    // Reading the textures
    if (keyword == "texture") {
      Texture texture;
      stream >> texture;
      data.textures.push_back(texture);
    }

    // Reading the materials
    else if (keyword == "material") {
      Material material;
      stream >> material;
      data.materials.push_back(material);
    }

    // Reading the vertices
    else if (keyword == "vertex") {
      Vertex vertex;
      stream >> vertex;
      data.vertices.push_back(vertex);
    }

    // Reading the included ray files
    else if (keyword == "ray_file") {
      File file;
      stream >> file;
      data.files.push_back(file);
    }

    // Reading the key-frame files
    else if (keyword == "key_file") {
      if (data.keyFrameFile)
        delete data.keyFrameFile;
      data.keyFrameFile = new KeyFrameFile();
      if (!data.keyFrameFile)
        THROW("failed to allocate KeyFrameFile");
      stream >> *data.keyFrameFile;
    }

    // Otherwise we are reading beyond the global data
    else {
      UnreadDirective(stream, keyword);
      return stream;
    }
  }
  return stream;
}
} // namespace Ray

//////////////
// Material //
//////////////
Material::Material(void) : _texIndex(-1), specularFallOff(0), ir(1), tex(NULL) {
  foo[0] = 0;
}

namespace Ray {
istream &operator>>(istream &stream, Material &material) {
  stream >> material.emissive >> material.ambient >> material.diffuse >>
      material.specular >> material.specularFallOff >> material.transparent >>
      material.ir;
  if (!stream)
    THROW("Failed to parse material");
  if (!(stream >> material._texIndex))
    THROW("failed to read texture index");
  if (!(stream >> material.foo))
    THROW("failed to parse material string");
  if (material.foo[0] != '!' || material.foo.back() != '!')
    THROW("poorly formed material string: ", material.foo);
  else
    material.foo = material.foo.substr(1, material.foo.size() - 2);
  return stream;
}

ostream &operator<<(ostream &stream, const Material &material) {
  stream << "#material  " << material.emissive << "  " << material.ambient
         << "  " << material.diffuse << "  " << material.specular << " "
         << material.specularFallOff << "  " << material.transparent << "  "
         << material.ir << "  " << material._texIndex << "  " << "!"
         << material.foo << "!";
  return stream;
}
} // namespace Ray

/////////////
// Texture //
/////////////
namespace Ray {
istream &operator>>(istream &stream, Texture &texture) {
  if (!(stream >> texture._filename))
    THROW("Failed to parse texture");
  std::string fileName = GetFileName(Scene::BaseDir, texture._filename);
  texture._image.read(fileName);
  return stream;
}

ostream &operator<<(ostream &stream, const Texture &texture) {
  return stream << "#texture  " << texture._filename;
}
} // namespace Ray

////////////
// Shader //
////////////
Shader::Shader(void) : glslProgram(NULL) {}

Shader::~Shader(void) {
  if (glslProgram)
    delete glslProgram;
}

namespace Ray {
istream &operator>>(istream &stream, Shader &shader) {
  if (!(stream >> shader.vertexShaderFilename >> shader.fragmentShaderFilename))
    THROW("Failed to parse shader");
  std::string vertexShaderFilename =
      GetFileName(Scene::BaseDir, shader.vertexShaderFilename);
  std::string fragmentShaderFilename =
      GetFileName(Scene::BaseDir, shader.fragmentShaderFilename);
  shader.glslProgram = new GLSLProgram(vertexShaderFilename.c_str(),
                                       fragmentShaderFilename.c_str());
  if (!shader.glslProgram)
    THROW("Failed to construct shader");
  return stream;
}

ostream &operator<<(ostream &stream, const Shader &shader) {
  return stream << "#shader  " << shader.vertexShaderFilename << "  "
                << shader.fragmentShaderFilename;
}
} // namespace Ray

//////////
// File //
//////////
namespace Ray {
istream &operator>>(istream &stream, File &file) {
  if (!(stream >> file.filename))
    THROW("Failed to parse ray_file");
  ifstream _stream;
  std::string filename = GetFileName(Scene::BaseDir, file.filename);
  _stream.open(filename);
  if (!_stream)
    THROW("Failed to open file for reading: ", filename);
  try {
    _stream >> (SceneGeometry &)file;
  } catch (Util::Exception e) {
    THROW("failed to read ray-file ", filename, ": ", e.what());
  }
  return stream;
}

ostream &operator<<(ostream &stream, const File &file) {
  return stream << "#ray_file  " << file.filename;
}
} // namespace Ray

//////////////////
// KeyFrameFile //
//////////////////
namespace Ray {
istream &operator>>(istream &stream, KeyFrameFile &keyFrameFile) {
  if (!(stream >> keyFrameFile.filename))
    THROW("Failed to parse key_file");
  ifstream _stream;
  std::string filename = GetFileName(Scene::BaseDir, keyFrameFile.filename);
  _stream.open(filename);
  if (!_stream)
    THROW("Failed to open file for reading: ", filename);
  _stream >> keyFrameFile.keyFrameMatrices;
  return stream;
}

ostream &operator<<(ostream &stream, const KeyFrameFile &keyFrameFile) {
  return stream << "#key_file  " << keyFrameFile.filename;
}
} // namespace Ray

///////////////////
// SceneGeometry //
///////////////////
void SceneGeometry::drawOpenGL(GLSLProgram *glslProgram) const {
  _shapeList.drawOpenGL(glslProgram);
}

bool SceneGeometry::isInside(Point3D p) const { return _shapeList.isInside(p); }

bool SceneGeometry::processFirstIntersection(
    const Ray3D &ray, const BoundingBox1D &range,
    const RayIntersectionFilter &rFilter, const RayIntersectionKernel &rKernel,
    ShapeProcessingInfo spInfo, unsigned int tIdx) const {
  return _shapeList.processFirstIntersection(ray, range, rFilter, rKernel,
                                             spInfo, tIdx);
}

int SceneGeometry::processAllIntersections(const Ray3D &ray,
                                           const BoundingBox1D &range,
                                           const RayIntersectionFilter &rFilter,
                                           const RayIntersectionKernel &rKernel,
                                           ShapeProcessingInfo spInfo,
                                           unsigned int tIdx) const {
  return _shapeList.processAllIntersections(ray, range, rFilter, rKernel,
                                            spInfo, tIdx);
}

void SceneGeometry::init(void) {
  // Set the material / vertex pointers
  for (int i = 0; i < _localData.files.size(); i++)
    _localData.files[i].init();
  // Set the texture pointers in the materials
  for (int i = 0; i < _localData.materials.size(); i++) {
    size_t index = _localData.materials[i]._texIndex;
    if (index == -1)
      _localData.materials[i].tex = NULL;
    else if (index >= _localData.textures.size())
      THROW("material specifies a texture out of texture bounds: ", index,
            " <= ", _localData.textures.size());
    else
      _localData.materials[i].tex = &_localData.textures[index];
  }
  init(_localData);
  _primitiveNum = _shapeList.primitiveNum();
}

void SceneGeometry::init(const LocalSceneData &localData) {
  // Set the material / vertex pointers
  _shapeList.init(localData);
  _primitiveNum = _shapeList.primitiveNum();
}

void SceneGeometry::updateBoundingBox(void) {
  for (int i = 0; i < _localData.files.size(); i++)
    _localData.files[i].updateBoundingBox();
  _shapeList.updateBoundingBox();
  _bBox = _shapeList.boundingBox();
}

void SceneGeometry::initOpenGL(void) {
  for (int i = 0; i < _localData.files.size(); i++)
    _localData.files[i].initOpenGL();
  _shapeList.initOpenGL();

  for (int i = 0; i < _localData.textures.size(); i++)
    _localData.textures[i].initOpenGL();

  // Sanity check to make sure that OpenGL state is good
  ASSERT_OPEN_GL_STATE();
}

void SceneGeometry::setCurrentTime(double t, int curveFit) {
  _localData.setCurrentTime(t, curveFit);
  for (int i = 0; i < _localData.files.size(); i++)
    _localData.files[i].setCurrentTime(t, curveFit);
}

void SceneGeometry::_write(ostream &stream) const {
  stream << _localData << std::endl;
  for (int i = 0; i < _shapeList.shapes.size(); i++)
    stream << *_shapeList.shapes[i] << endl;
}

void SceneGeometry::_read(istream &stream) {
  GlobalSceneData globalData;
  // Try to read in the global data first
  stream >> globalData;

  // Then read in the local data
  stream >> _localData;

  // And finally read in the shapes
  string keyword;
  while (stream >> keyword) {
    if (keyword.size() >= 1 && keyword[0] == '#') {
      keyword = keyword.substr(1, keyword.size() - 1);
      if (ShapeList::ShapeFactories.find(keyword) !=
          ShapeList::ShapeFactories.end()) {
        Shape *shape = ShapeList::ShapeFactories[keyword]->create();
        if (!shape)
          THROW("failed to allocate memory for ", keyword);
        stream >> *shape;
        _shapeList.shapes.push_back(shape);
      } else
        WARN("no valid directive: %s", keyword.c_str());
    } else if (keyword.size() >= 2 && keyword[0] == '/' && keyword[1] == '/') {
      string comment;
      std::getline(stream, comment);
    }
  }
}

void SceneGeometry::processOverlapping(const Filter &filter,
                                       const Kernel &kernel,
                                       ShapeProcessingInfo spInfo) const {
  _shapeList.processOverlapping(filter, kernel, spInfo);
}

///////////
// Scene //
///////////
std::string Scene::BaseDir = "." + std::string(1, Util::FileSeparator);

void Scene::initOpenGL(void) {
  if (_globalData.shader && _globalData.shader->glslProgram)
    _globalData.shader->glslProgram->init();
  // Sanity check to make sure that OpenGL state is good

  SceneGeometry::initOpenGL();
  ASSERT_OPEN_GL_STATE();
}

namespace Ray {
ostream &operator<<(ostream &stream, const Scene &scene) {
  stream << scene._globalData << std::endl;
  stream << (const SceneGeometry &)scene;
  return stream;
}

istream &operator>>(istream &stream, Scene &scene) {
  stream >> scene._globalData;
  stream >> (SceneGeometry &)scene;

  scene.init();
  return stream;
}
} // namespace Ray

static void ShadowMatrix(const Point3D &light, GLfloat m[16]) {
  GLfloat plane[4] = {0.f, 1.f, 0.f, -0.03f};
  GLfloat L[4] = {(GLfloat)light[0], (GLfloat)light[1], (GLfloat)light[2], 1.f};
  GLfloat dot = plane[0] * L[0] + plane[1] * L[1] + plane[2] * L[2] + plane[3] * L[3];
  m[0] = dot - L[0] * plane[0];
  m[4] = -L[0] * plane[1];
  m[8] = -L[0] * plane[2];
  m[12] = -L[0] * plane[3];
  m[1] = -L[1] * plane[0];
  m[5] = dot - L[1] * plane[1];
  m[9] = -L[1] * plane[2];
  m[13] = -L[1] * plane[3];
  m[2] = -L[2] * plane[0];
  m[6] = -L[2] * plane[1];
  m[10] = dot - L[2] * plane[2];
  m[14] = -L[2] * plane[3];
  m[3] = -L[3] * plane[0];
  m[7] = -L[3] * plane[1];
  m[11] = -L[3] * plane[2];
  m[15] = dot - L[3] * plane[3];
}

static void ReflectionMatrix(const Point3D &n, double d, GLdouble m[16]) {
  for (int i = 0; i < 16; i++) m[i] = 0;
  m[0] = 1 - 2 * n[0] * n[0];
  m[4] = -2 * n[0] * n[1];
  m[8] = -2 * n[0] * n[2];
  m[12] = 2 * d * n[0];
  m[1] = -2 * n[1] * n[0];
  m[5] = 1 - 2 * n[1] * n[1];
  m[9] = -2 * n[1] * n[2];
  m[13] = 2 * d * n[1];
  m[2] = -2 * n[2] * n[0];
  m[6] = -2 * n[2] * n[1];
  m[10] = 1 - 2 * n[2] * n[2];
  m[14] = 2 * d * n[2];
  m[15] = 1;
}

void Scene::drawOpenGL(void) const {
  GLSLProgram *prog = _globalData.shader ? _globalData.shader->glslProgram : NULL;
  auto drawLights = [&]() {
    for (int i = 0; i < (int)_globalData.lights.size(); i++)
      _globalData.lights[i]->drawOpenGL(i, prog);
  };
  auto drawShapes = [&]() { SceneGeometry::drawOpenGL(prog); };

  _globalData.camera.drawOpenGL();
  if (prog) prog->use();
  else glUseProgram(0);

  MirrorReady = false;
  shadowLightValid = false;
  renderPass = 0;
  glEnable(GL_LIGHTING);
  drawLights();
  drawShapes();

  if (!prog) {
    glClearStencil(0);
    glClear(GL_STENCIL_BUFFER_BIT);
    glEnable(GL_STENCIL_TEST);
    glStencilMask(0xFF);
    glStencilFunc(GL_ALWAYS, 1, 0xFF);
    glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    glDepthMask(GL_FALSE);
    renderPass = 1;
    drawShapes();
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);

    if (MirrorReady) {
      glStencilFunc(GL_EQUAL, 1, 0xFF);
      glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
      glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
      glDepthFunc(GL_ALWAYS);
      glMatrixMode(GL_PROJECTION);
      glPushMatrix();
      glLoadIdentity();
      glOrtho(0, 1, 0, 1, -1, 1);
      glMatrixMode(GL_MODELVIEW);
      glPushMatrix();
      glLoadIdentity();
      glBegin(GL_QUADS);
      glVertex3d(0, 0, 1);
      glVertex3d(1, 0, 1);
      glVertex3d(1, 1, 1);
      glVertex3d(0, 1, 1);
      glEnd();
      glPopMatrix();
      glMatrixMode(GL_PROJECTION);
      glPopMatrix();
      glMatrixMode(GL_MODELVIEW);
      glDepthFunc(GL_LESS);
      glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);

      _globalData.camera.drawOpenGL();
      GLdouble reflect[16];
      ReflectionMatrix(MirrorNormal, MirrorPlaneD, reflect);
      GLint cullMode = GL_BACK;
      GLboolean culling = glIsEnabled(GL_CULL_FACE);
      glGetIntegerv(GL_CULL_FACE_MODE, &cullMode);
      glPushMatrix();
      glMultMatrixd(reflect);
      if (culling) glCullFace(cullMode == GL_BACK ? GL_FRONT : GL_BACK);
      glEnable(GL_LIGHTING);
      renderPass = 2;
      drawLights();
      drawShapes();
      if (culling) glCullFace(cullMode);
      glPopMatrix();

      _globalData.camera.drawOpenGL();
      glEnable(GL_LIGHTING);
      renderPass = 0;
      drawLights();

      glEnable(GL_BLEND);
      glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
      glDepthMask(GL_FALSE);
      renderPass = 1;
      drawShapes();
      glDepthMask(GL_TRUE);
      glDisable(GL_BLEND);
    }
    glDisable(GL_STENCIL_TEST);
    glStencilMask(0xFF);

    if (shadowLightValid) {
      GLfloat shadow[16];
      ShadowMatrix(shadowLightPosition, shadow);
      glDisable(GL_LIGHTING);
      glDisable(GL_TEXTURE_2D);
      glEnable(GL_BLEND);
      glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
      glEnable(GL_POLYGON_OFFSET_FILL);
      glPolygonOffset(-1.f, -1.f);
      glDepthMask(GL_FALSE);
      glPushMatrix();
      glMultMatrixf(shadow);
      renderPass = 3;
      drawShapes();
      glPopMatrix();
      glDepthMask(GL_TRUE);
      glDisable(GL_POLYGON_OFFSET_FILL);
      glDisable(GL_BLEND);
      glEnable(GL_LIGHTING);
    }
    renderPass = 0;
  }

  ASSERT_OPEN_GL_STATE();
}

Image32 Scene::rayTrace(int width, int height, int rLimit, double cLimit,
                        unsigned int lightSamples, bool binaryShadows,
                        bool showProgress) {
  Util::ProgressBar *progressBar = NULL;
  if (showProgress) {
    progressBar =
        new Util::ProgressBar(20, (size_t)(width * height), "Ray Tracing");
  }
  updateBoundingBox();
  Image32 img;

  unsigned int superSamples = traceOptions.superSamples < 1 ? 1u : traceOptions.superSamples;
  unsigned int apertureSamples = traceOptions.apertureSamples < 1 ? 1u : traceOptions.apertureSamples;
  double apertureRadius = traceOptions.apertureRadius < 0 ? 0.0 : traceOptions.apertureRadius;
  if (apertureRadius == 0.0) apertureSamples = 1u;
  double focusDistance = traceOptions.focusDistance;
  if (focusDistance <= 0.0) {
    Point3D mid = (boundingBox()[0] + boundingBox()[1]) * 0.5;
    focusDistance = sqrt((mid - _globalData.camera.position).squareNorm());
    if (focusDistance < 1e-3) focusDistance = 1.0;
  }
  if (showProgress)
    cout << "Ray trace  aa " << superSamples << "  dof-samples " << apertureSamples
         << "  aperture " << apertureRadius << "  focus " << focusDistance << endl;

  img.setSize(width, height);
  auto RayTraceFunction = [&](unsigned int threadIndex, size_t pixelIndex) {
    unsigned int i = (unsigned int)(pixelIndex % width),
                 j = (unsigned int)(pixelIndex / width);
    if (showProgress) {
      progressBar->update(threadIndex == 0);
    }
    try {
      Point3D sum;
      thread_local std::mt19937 gen;
      thread_local bool seeded = false;
      if (!seeded) {
        gen.seed(0x9e3779b9u ^ (threadIndex * 0x85ebca6bu));
        seeded = true;
      }
      std::uniform_real_distribution<double> jitterDist(-0.5, 0.5);
      std::uniform_real_distribution<double> unitDist(0.0, 1.0);
      const Camera &cam = _globalData.camera;
      Point3D f = cam.forward.unit();
      Point3D right = Point3D::CrossProduct(f, cam.up);
      double rightLen = right.length();
      Point3D upDir;
      if (rightLen > Epsilon) {
        right /= rightLen;
        upDir = Point3D::CrossProduct(right, f).unit();
      }
      double tanHalf = tan(cam.heightAngle * 0.5);
      double aspect = height > 0 ? (double)width / (double)height : 1.0;
      int jj = (int)height - (int)j - 1;
      for (unsigned int s = 0; s < superSamples; s++) {
        double jitterI = jitterDist(gen);
        double jitterJ = jitterDist(gen);

        Ray3D centerRay = cam.getRay(i, jj, width, height);
        Point3D view = centerRay.direction;

        if (rightLen > Epsilon && width > 0 && height > 0) {
          double px = (((double)i + 0.5 + jitterI) / (double)width) * 2.0 - 1.0;
          double py =
              (((double)jj + 0.5 + jitterJ) / (double)height) * 2.0 - 1.0;
          view = (f + right * (px * tanHalf * aspect) + upDir * (py * tanHalf))
                     .unit();
        }

        Point3D focal = cam.position + view * focusDistance;

        for (unsigned int a = 0; a < apertureSamples; a++) {
          double theta = 2.0 * Pi * unitDist(gen);
          double rad = apertureRadius * sqrt(unitDist(gen));
          Point3D origin = cam.position;
          if (rightLen > Epsilon) { // fix
            origin = cam.position + right * (rad * cos(theta)) +
                     upDir * (rad * sin(theta));
          }

          Point3D dir = focal - origin;
          if (dir.squareNorm() <= Epsilon) {
            dir = view;
          }
          sum += getColor(Ray3D(origin, dir.unit()), rLimit,
                          Point3D(cLimit, cLimit, cLimit), lightSamples,
                          binaryShadows, threadIndex);
        }
      }
      sum /= (double)(superSamples * apertureSamples);
      Pixel32 p;
      p.r = std::max<int>(std::min<int>((int)(sum[0] * 255), 255), 0);
      p.g = std::max<int>(std::min<int>((int)(sum[1] * 255), 255), 0);
      p.b = std::max<int>(std::min<int>((int)(sum[2] * 255), 255), 0);
      p.a = 255;
      img(i, j) = p;
    } catch (std::exception &e) {
      ERROR_OUT("failed to generate pixel ( ", i, " , ", j, " ) ", e.what());
    }
  };
#if 0
	for( size_t idx=0 ; idx<(size_t)(width*height) ; idx++ ) RayTraceFunction( 0 , idx );
#else
  MultiThreading::ThreadPool::ParallelFor(0,
                                          (size_t)(width * height), /* "try" */
                                          RayTraceFunction);
#endif

  if (showProgress) {
    delete progressBar;
  }
  return img;
}

bool Scene::processFirstIntersection(const Ray3D &ray,
                                     const BoundingBox1D &range,
                                     const RayIntersectionFilter &rFilter,
                                     const RayIntersectionKernel &rKernel,
                                     ShapeProcessingInfo spInfo,
                                     unsigned int tIdx) const {
  return SceneGeometry::processFirstIntersection(ray, range, rFilter, rKernel,
                                                 spInfo, tIdx);
}

int Scene::processAllIntersections(const Ray3D &ray, const BoundingBox1D &range,
                                   const RayIntersectionFilter &rFilter,
                                   const RayIntersectionKernel &rKernel,
                                   ShapeProcessingInfo spInfo,
                                   unsigned int tIdx) const {
  return SceneGeometry::processAllIntersections(ray, range, rFilter, rKernel,
                                                spInfo, tIdx);
}
