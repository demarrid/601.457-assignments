#include "scene.h"
#include <Util/exceptions.h>
#include <cmath>

using namespace Ray;
using namespace Util;

///////////
// Scene //
///////////
Point3D Scene::Reflect(Point3D v, Point3D n) {
  if (v.squareNorm() <= Epsilon || n.squareNorm() <= Epsilon) {
    return v;
  }
  v = v.unit();
  n = n.unit();
  return v - n * (2. * Point3D::Dot(v, n));
}

bool Scene::Refract(Point3D v, Point3D n, double ir, Point3D &refract) {
  if (ir <= Epsilon || v.squareNorm() <= Epsilon || n.squareNorm() <= Epsilon) {
    return false;
  }
  v = v.unit();
  n = n.unit();
  double cosi = Point3D::Dot(v, n);
  double eta;
  if (cosi > 0) {
    eta = ir;
    n = -n;
  } else {
    eta = 1. / ir;
    cosi = -cosi;
  }
  double k = 1. - eta * eta * (1. - cosi * cosi);
  if (k < -1e-8) { // arbitrary
    return false;
  }
  if (k < 0) {
    k = 0;
  }
  refract = (v * eta + n * (eta * cosi - sqrt(k))).unit();
  return true;
}

namespace {
const double RayBias = 1e-4;

Point3D NextLimit(Point3D limit, Point3D factor) {
  Point3D out;
  for (int c = 0; c < 3; c++)
    out[c] = factor[c] > Epsilon ? limit[c] / factor[c] : Infinity;
  return out;
}

bool Above(Point3D value, Point3D limit) {
  return value[0] > limit[0] || value[1] > limit[1] || value[2] > limit[2];
}

double Clamp01(double x) {
  if (x < 0)
    return 0;
  if (x > 1)
    return 1;
  return x;
}

double Fade(double t) { return t * t * t * (t * (t * 6.0 - 15.0) + 10.0); }

// thank you mojang
double Lerp(double a, double b, double t) { return a + t * (b - a); }

//googl3e
int LatticeHash(int x, int y, int z) {
  unsigned int h = (unsigned int)x * 374761393u + (unsigned int)y * 668265263u +
                   (unsigned int)z * 2147483647u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return (int)(h ^ (h >> 16));
}

double Grad(int hash, double x, double y, double z) {
  int h = hash & 15;
  double u = h < 8 ? x : y;
  double v = h < 4 ? y : (h == 12 || h == 14 ? x : z);
  return ((h & 1) ? -u : u) + ((h & 2) ? -v : v);
}

double Noise(Point3D p) {
  // just lerp all over the place
  int xi = (int)floor(p[0]);
  int yi = (int)floor(p[1]);
  int zi = (int)floor(p[2]);
  double xf = p[0] - xi, yf = p[1] - yi, zf = p[2] - zi;
  double u = Fade(xf), v = Fade(yf), w = Fade(zf);
  double x1 = Lerp(Grad(LatticeHash(xi, yi, zi), xf, yf, zf),
                   Grad(LatticeHash(xi + 1, yi, zi), xf - 1, yf, zf), u);
  double x2 =
      Lerp(Grad(LatticeHash(xi, yi + 1, zi), xf, yf - 1, zf),
           Grad(LatticeHash(xi + 1, yi + 1, zi), xf - 1, yf - 1, zf), u);
  double y1 = Lerp(x1, x2, v);
  double x3 =
      Lerp(Grad(LatticeHash(xi, yi, zi + 1), xf, yf, zf - 1),
           Grad(LatticeHash(xi + 1, yi, zi + 1), xf - 1, yf, zf - 1), u);
  double x4 = Lerp(
      Grad(LatticeHash(xi, yi + 1, zi + 1), xf, yf - 1, zf - 1),
      Grad(LatticeHash(xi + 1, yi + 1, zi + 1), xf - 1, yf - 1, zf - 1), u);
  double y2 = Lerp(x3, x4, v);
  return Lerp(y1, y2, w);
}

double fbm(Point3D p) {
  // genuine music theory
  double sum = 0, amp = 0.5, freq = 1;
  for (int octave = 0; octave < 5; octave++) {
    sum += amp * Noise(p * freq);
    amp *= 0.5;
    freq *= 2;
  }
  return sum;
}
} // namespace

Point3D Scene::getColor(Ray3D ray, int rDepth, Point3D cLimit,
                        unsigned int lightSamples, bool binaryShadows,
                        unsigned int tIdx) {
  if (ray.direction.squareNorm() <= Epsilon) {
    return Point3D();
  }
  ray.direction = ray.direction.unit();
  Point3D color;
  RayTracingStats::IncrementRayNum();
  ShapeProcessingInfo spInfo;
  RayIntersectionFilter rFilter = [](double) { return true; };
  RayIntersectionKernel rKernel = [&](const ShapeProcessingInfo &spInfo,
                                      const RayShapeIntersectionInfo &_iInfo) {
    const Material *mat = spInfo.material;
    if (!mat) {
      return true;
    }

    RayShapeIntersectionInfo iInfo = _iInfo;
    iInfo.position = spInfo.localToGlobal * _iInfo.position;
    Point3D n = spInfo.normalLocalToGlobal * _iInfo.normal;
    if (n.squareNorm() > Epsilon) {
      n = n.unit();
    }
    iInfo.normal = n;
    iInfo.texture = _iInfo.texture;
    Point3D p = iInfo.position;
    Point3D tex(1.0, 1.0, 1.0);

    if (mat->tex) {
      const Image::Image32 &image = mat->tex->_image;
      int w = image.width(), h = image.height();
      if (w > 0 && h > 0) {
        double u = Clamp01(iInfo.texture[0]), v = Clamp01(iInfo.texture[1]);
        Image::Pixel32 pix =
            image.bilinearSample(Point2D(u * (w - 1), v * (h - 1)));
        tex = Point3D(pix.r / 255.0, pix.g / 255.0, pix.b / 255.0);
      }
    }

    if (mat->foo == "wood") {
      // credit to google search ? because wtf was very curious
      double grainNoise = fbm(p * 4.0);
      double rings = sqrt(p[0] * p[0] + p[2] * p[2]);
      double grain = fabs(sin(rings * 16.0 + 6.0 * grainNoise));
      Point3D light(0.72, 0.53, 0.30), dark(0.35, 0.18, 0.07);
      tex = light * grain + dark * (1.0 - grain);
    } else if (mat->foo == "marble") {
      double vein = fbm(p * 3.0);
      double t = 0.5 + 0.5 * sin(p[0] * 8.0 + 8.0 * vein);
      tex = Point3D(0.9, 0.9, 0.92) * t + Point3D(0.25, 0.28, 0.35) * (1.0 - t);
    }

    color = mat->emissive * tex;
    for (int i = 0; i < (int)_globalData.lights.size(); i++) {
      Light *light = _globalData.lights[i];
      color += light->getAmbient(ray, iInfo, *mat) * tex;
      Point3D diff = light->getDiffuse(ray, iInfo, *mat);
      Point3D spec = light->getSpecular(ray, iInfo, *mat);
      if (diff.squareNorm() <= Epsilon && spec.squareNorm() <= Epsilon) {
        continue;
      }
      Point3D vis(1.0, 1.0, 1.0);
      if (binaryShadows) {
        if (light->isInShadow(iInfo, *this, tIdx)) {
          vis = Point3D();
        }
      } else {
        vis = light->transparency(iInfo, *this, cLimit, lightSamples, tIdx);
      }
      color += diff * tex * vis;
      color += spec * tex * vis;
      // have done worse
    }

    bool outside = Point3D::Dot(ray.direction, n) < 0;
    if (rDepth > 0 && outside && Above(mat->specular, cLimit) &&
        n.squareNorm() > Epsilon) {
      Point3D rd = Reflect(ray.direction, n);
      if (rd.squareNorm() > Epsilon) {
        Point3D rc = getColor(Ray3D(iInfo.position, rd), rDepth - 1,
                              NextLimit(cLimit, mat->specular), lightSamples,
                              binaryShadows, tIdx);
        color += rc * mat->specular;
      }
    }
    if (rDepth > 0 && Above(mat->transparent, cLimit) &&
        n.squareNorm() > Epsilon) {
      Point3D refr;
      if (Refract(ray.direction, n, mat->ir, refr)) {
        Point3D tc = getColor(Ray3D(iInfo.position, refr), rDepth - 1,
                              NextLimit(cLimit, mat->transparent), lightSamples,
                              binaryShadows, tIdx);
        color += tc * mat->transparent;
      }
    }
    return true;
  };

  processFirstIntersection(ray, BoundingBox1D(RayBias, Infinity), rFilter,
                           rKernel, spInfo, tIdx);
  return color;
}

//////////////
// Material //
//////////////
void Material::drawOpenGL(GLSLProgram *glslProgram) const {
  if (Scene::renderPass == 3) {
    glDisable(GL_LIGHTING);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(0.f, 0.f, 0.f, 0.5f);
    return;
  }
  if (foo.size() >= 6 && foo.compare(0, 6, "mirror") == 0) {
    glDisable(GL_LIGHTING);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(0.65f, 0.7f, 0.75f, 0.35f);
    return;
  }
  GLfloat a[4] = {(GLfloat)ambient[0], (GLfloat)ambient[1], (GLfloat)ambient[2], 1.f};
  GLfloat d[4] = {(GLfloat)diffuse[0], (GLfloat)diffuse[1], (GLfloat)diffuse[2], 1.f};
  GLfloat s[4] = {(GLfloat)specular[0], (GLfloat)specular[1], (GLfloat)specular[2], 1.f};
  GLfloat e[4] = {(GLfloat)emissive[0], (GLfloat)emissive[1], (GLfloat)emissive[2], 1.f};
  float shininess = (float)specularFallOff;
  if (shininess < 0.f) shininess = 0.f;
  if (shininess > 128.f) shininess = 128.f;
  float alpha = 1.f - (float)((transparent[0] + transparent[1] + transparent[2]) / 3.0);
  if (alpha < 0.f) alpha = 0.f;
  if (alpha > 1.f) alpha = 1.f;
  a[3] = d[3] = s[3] = e[3] = alpha;
  glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT, a);
  glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, d);
  glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, s);
  glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, e);
  glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, shininess);
  if (alpha < 0.999f) {
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
  } else {
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
  }
  if (tex) {
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, tex->_openGLHandle);
  } else {
    glDisable(GL_TEXTURE_2D);
  }

  // Sanity check to make sure that OpenGL state is good
  ASSERT_OPEN_GL_STATE();
}

/////////////
// Texture //
/////////////
void Texture::initOpenGL(void) {
  glGenTextures(1, &_openGLHandle);
  glBindTexture(GL_TEXTURE_2D, _openGLHandle);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
  if (_image.width() > 0 && _image.height() > 0) {
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, _image.width(), _image.height(), 0, GL_RGBA, GL_UNSIGNED_BYTE, &_image(0, 0));
  }
  glBindTexture(GL_TEXTURE_2D, 0);

  // Sanity check to make sure that OpenGL state is good
  ASSERT_OPEN_GL_STATE();
}
