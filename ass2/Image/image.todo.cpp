#include "image.h"
#include <Util/exceptions.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

using namespace Util;
using namespace Image;

static inline int clampi(int v, int lo, int hi) {
  return std::max(lo, std::min(hi, v));
}

static inline unsigned char clampByte(double v) {
  return (unsigned char)clampi((int)(v + 0.5), 0, 255);
}

static inline Pixel32 makePixel(double r, double g, double b, double a = 255.) {
  Pixel32 p;
  p.r = clampByte(r);
  p.g = clampByte(g);
  p.b = clampByte(b);
  p.a = clampByte(a);
  return p;
}

static Pixel32 getClamped(const Image32 &img, int x, int y) {
  return img(clampi(x, 0, img.width() - 1), clampi(y, 0, img.height() - 1));
}

static double quantizeLevel(double v, int bits) {
  const int levels = 1 << bits;
  if (levels <= 1)
    return 0.;
  const double scale = 255. / (levels - 1);
  return std::round(v / scale) * scale;
}

static Point2D rotatePoint(Point2D p, double radians) {
  return Point2D(p[0] * cos(radians) - p[1] * sin(radians),
                 p[0] * sin(radians) + p[1] * cos(radians));
}

static double gaussianWeight(double distSq, double variance) {
  return exp(-distSq / (2. * variance));
}

static void rotatedBounds(int w, int h, double radians, int &outW, int &outH) {
  const Point2D c((w - 1) * 0.5, (h - 1) * 0.5);
  Point2D corners[4] = {Point2D(0, 0), Point2D(w - 1, 0), Point2D(0, h - 1),
                        Point2D(w - 1, h - 1)};
  double minX = Infinity, maxX = -Infinity, minY = Infinity, maxY = -Infinity;
  for (int i = 0; i < 4; i++) {
    const Point2D r = rotatePoint(corners[i] - c, radians) + c;
    minX = std::min(minX, r[0]);
    maxX = std::max(maxX, r[0]);
    minY = std::min(minY, r[1]);
    maxY = std::max(maxY, r[1]);
  }
  outW = std::max(1, (int)std::round(maxX - minX) + 1);
  outH = std::max(1, (int)std::round(maxY - minY) + 1);
}

static Point2D inverseRotateSamplePoint(int x, int y, int outW, int outH,
                                         int inW, int inH, double radians) {
  const Point2D outC((outW - 1) * 0.5, (outH - 1) * 0.5);
  const Point2D inC((inW - 1) * 0.5, (inH - 1) * 0.5);
  Point2D p(x, y);
  p = p - outC;
  p = rotatePoint(p, -radians);
  p = p + inC;
  return p;
}
// really no util class i can add these to specifically ??
/////////////
// Image32 //
/////////////
Image32 Image32::addRandomNoise(double noise) const {
  Image32 result(*this);
  for (int y = 0; y < height(); y++)
    for (int x = 0; x < width(); x++) {
      const Pixel32 &in = (*this)(x, y);
      const double n = noise * (2. * (rand() / (double)RAND_MAX) - 1.) * 255.;
      result(x, y) = makePixel(in.r + n, in.g + n, in.b + n, in.a);
    }
  return result;
}

Image32 Image32::brighten(double brightness) const {
  Image32 result(*this);
  for (int y = 0; y < height(); y++)
    for (int x = 0; x < width(); x++) {
      const Pixel32 &in = (*this)(x, y);
      result(x, y) = makePixel(in.r * brightness, in.g * brightness,
                               in.b * brightness, in.a);
    }
  return result;
}

Image32 Image32::luminance(void) const {
  Image32 result;
  result.setSize(width(), height());
  for (int y = 0; y < height(); y++)
    for (int x = 0; x < width(); x++) {
      const Pixel32 &in = (*this)(x, y);
      const double lum = in.r * 0.2126 + in.g * 0.7152 + in.b * 0.0722;
      result(x, y) = makePixel(lum, lum, lum, in.a);
    }
  return result;
}

Image32 Image32::contrast(double contrast) const {
  Image32 result;
  result.setSize(width(), height());
  double avgR = 0, avgG = 0, avgB = 0;
  const int n = width() * height();
  for (int y = 0; y < height(); y++)
    for (int x = 0; x < width(); x++) {
      const Pixel32 &in = (*this)(x, y);
      avgR += in.r;
      avgG += in.g;
      avgB += in.b;
    }
  avgR /= n;
  avgG /= n;
  avgB /= n;

  for (int y = 0; y < height(); y++)
    for (int x = 0; x < width(); x++) {
      const Pixel32 &in = (*this)(x, y);
      result(x, y) = makePixel((in.r - avgR) * contrast + avgR,
                               (in.g - avgG) * contrast + avgG,
                               (in.b - avgB) * contrast + avgB, in.a);
    }
  return result;
}

Image32 Image32::saturate(double saturation) const {
  Image32 result;
  result.setSize(width(), height());
  for (int y = 0; y < height(); y++)
    for (int x = 0; x < width(); x++) {
      const Pixel32 &in = (*this)(x, y);
      const double lum = in.r * 0.2126 + in.g * 0.7152 + in.b * 0.0722;
      result(x, y) = makePixel(lum + saturation * (in.r - lum),
                               lum + saturation * (in.g - lum),
                               lum + saturation * (in.b - lum), in.a);
    }
  return result;
}

Image32 Image32::quantize(int bits) const {
  Image32 result;
  result.setSize(width(), height());
  for (int y = 0; y < height(); y++)
    for (int x = 0; x < width(); x++) {
      const Pixel32 &in = (*this)(x, y);
      result(x, y) =
          makePixel(quantizeLevel(in.r, bits), quantizeLevel(in.g, bits),
                    quantizeLevel(in.b, bits), in.a);
    }
  return result;
}

Image32 Image32::randomDither(int bits) const {
  Image32 result;
  result.setSize(width(), height());
  const int levels = 1 << bits;
  const double scale = 255. / (levels - 1);
  for (int y = 0; y < height(); y++)
    for (int x = 0; x < width(); x++) {
      const Pixel32 &in = (*this)(x, y);
      const double threshold = (rand() / (double)RAND_MAX) * scale;
      auto ditherChannel = [&](double v) {
        const double q = floor(v / scale + (threshold / scale)) * scale;
        return clampByte(std::min(q, 255.));
      };
      result(x, y) = makePixel(ditherChannel(in.r), ditherChannel(in.g),
                               ditherChannel(in.b), in.a);
    }
  return result;
}

Image32 Image32::orderedDither2X2(int bits) const {
  Image32 result;
  result.setSize(width(), height());
  const int mask[2][2] = {{1, 3}, {4, 2}};
  const int levels = 1 << bits;
  const double scale = 255. / (levels - 1);
  for (int y = 0; y < height(); y++)
    for (int x = 0; x < width(); x++) {
      const Pixel32 &in = (*this)(x, y);
      const double threshold = (mask[x % 2][y % 2] + 0.5) / 4. * scale;
      auto ditherChannel = [&](double v) {
        const double q = floor(v / scale + (threshold / scale)) * scale;
        return clampByte(std::min(q, 255.));
      };
      result(x, y) = makePixel(ditherChannel(in.r), ditherChannel(in.g),
                               ditherChannel(in.b), in.a);
    }
  return result;
}

Image32 Image32::floydSteinbergDither(int bits) const {
  // compress to bit count
  Image32 result;
  result.setSize(width(), height());
  std::vector<double> r(width() * height()), g(width() * height()),
      b(width() * height());
  for (int y = 0; y < height(); y++)
    for (int x = 0; x < width(); x++) {
      const Pixel32 &in = (*this)(x, y);
      const int idx = x + y * width();
      r[idx] = in.r;
      g[idx] = in.g;
      b[idx] = in.b;
    }

  auto diffuse = [&](std::vector<double> &chan) {
    for (int y = 0; y < height(); y++)
      for (int x = 0; x < width(); x++) {
        const int idx = x + y * width();
        const double old = chan[idx];
        const double neu = quantizeLevel(old, bits);
        const double err = old - neu;
        chan[idx] = neu;
        if (x + 1 < width())
          chan[idx + 1] += err * 7. / 16.;
        if (x - 1 >= 0 && y + 1 < height())
          chan[idx - 1 + width()] += err * 3. / 16.;
        if (y + 1 < height())
          chan[idx + width()] += err * 5. / 16.;
        if (x + 1 < width() && y + 1 < height())
          chan[idx + 1 + width()] += err * 1. / 16.;
      }
  };
  diffuse(r);
  diffuse(g);
  diffuse(b);

  for (int y = 0; y < height(); y++)
    for (int x = 0; x < width(); x++) {
      const int idx = x + y * width();
      result(x, y) = makePixel(r[idx], g[idx], b[idx], (*this)(x, y).a);
    }
  return result;
}

Image32 Image32::blur3X3(void) const {
  Image32 result;
  result.setSize(width(), height());
  // flatten image vals via 3x3 mask
  const int mask[3][3] = {{1, 2, 1}, {2, 4, 2}, {1, 2, 1}};
  for (int y = 0; y < height(); y++)
    for (int x = 0; x < width(); x++) {
      double sr = 0, sg = 0, sb = 0;
      for (int k = 0; k < 3; k++)
        for (int l = 0; l < 3; l++) {
          const Pixel32 &p = getClamped(*this, x + k - 1, y + l - 1);
          const double w = mask[k][l];
          sr += p.r * w;
          sg += p.g * w;
          sb += p.b * w;
        }
      result(x, y) = makePixel(sr / 16., sg / 16., sb / 16., (*this)(x, y).a);
    }
  return result;
}

Image32 Image32::edgeDetect3X3(void) const {
  Image32 result;
  result.setSize(width(), height());
  // flatten image vals via 3x3 mask
  const int mask[3][3] = {{-1, -1, -1}, {-1, 8, -1}, {-1, -1, -1}};
  for (int y = 0; y < height(); y++)
    for (int x = 0; x < width(); x++) {
      double sr = 0, sg = 0, sb = 0;
      for (int k = 0; k < 3; k++)
        for (int l = 0; l < 3; l++) {
          const Pixel32 &p = getClamped(*this, x + k - 1, y + l - 1);
          const double w = mask[k][l];
          sr += p.r * w;
          sg += p.g * w;
          sb += p.b * w;
        }
      result(x, y) = makePixel(sr, sg, sb, (*this)(x, y).a);
    }
  return result;
}

Pixel32 Image32::nearestSample(Point2D p) const {
  return getClamped(*this, (int)std::round(p[0]), (int)std::round(p[1]));
}

Pixel32 Image32::bilinearSample(Point2D p) const {
  const double x = p[0];
  const double y = p[1];
  const int x0 = (int)floor(x);
  const int y0 = (int)floor(y);
  const double dx = x - x0;
  const double dy = y - y0;
  const Pixel32 p00 = getClamped(*this, x0, y0);
  const Pixel32 p10 = getClamped(*this, x0 + 1, y0);
  const Pixel32 p01 = getClamped(*this, x0, y0 + 1);
  const Pixel32 p11 = getClamped(*this, x0 + 1, y0 + 1);
  auto interp = [&](unsigned char c00, unsigned char c10, unsigned char c01,
                    unsigned char c11) {
    return (1. - dx) * (1. - dy) * c00 + dx * (1. - dy) * c10 +
           (1. - dx) * dy * c01 + dx * dy * c11;
  };
  return makePixel(
      interp(p00.r, p10.r, p01.r, p11.r), interp(p00.g, p10.g, p01.g, p11.g),
      interp(p00.b, p10.b, p01.b, p11.b), interp(p00.a, p10.a, p01.a, p11.a));
}

Pixel32 Image32::gaussianSample(Point2D p, double variance,
                                double radius) const {
  const int r = (int)ceil(radius);
  const int cx = (int)floor(p[0]);
  const int cy = (int)floor(p[1]);
  double wr = 0, wg = 0, wb = 0, wa = 0, wsum = 0;
  for (int dy = -r; dy <= r; dy++)
    for (int dx = -r; dx <= r; dx++) {
      const double px = cx + dx + 0.5;
      const double py = cy + dy + 0.5;
      const double distSq =
          (px - p[0]) * (px - p[0]) + (py - p[1]) * (py - p[1]);
      if (distSq > radius * radius)
        continue;
      const double w = gaussianWeight(distSq, variance);
      const Pixel32 &pixal = getClamped(*this, cx + dx, cy + dy);
      wr += pixal.r * w;
      wg += pixal.g * w;
      wb += pixal.b * w;
      wa += pixal.a * w;
      wsum += w;
    }
  if (wsum <= 0)
    return nearestSample(p);
  return makePixel(wr / wsum, wg / wsum, wb / wsum, wa / wsum);
}

Image32 Image32::scaleNearest(double scaleFactor) const {
  const int nw = std::max(1, (int)std::round(width() * scaleFactor));
  const int nh = std::max(1, (int)std::round(height() * scaleFactor));
  Image32 result;
  result.setSize(nw, nh);
  for (int y = 0; y < nh; y++)
    for (int x = 0; x < nw; x++) {
      const double sx = (x + 0.5) / scaleFactor - 0.5;
      const double sy = (y + 0.5) / scaleFactor - 0.5;
      result(x, y) = nearestSample(Point2D(sx, sy));
    }
  return result;
}

Image32 Image32::scaleBilinear(double scaleFactor) const {
  const int nw = std::max(1, (int)std::round(width() * scaleFactor));
  const int nh = std::max(1, (int)std::round(height() * scaleFactor));
  Image32 result;
  result.setSize(nw, nh);
  for (int y = 0; y < nh; y++)
    for (int x = 0; x < nw; x++) {
      const double sx = (x + 0.5) / scaleFactor - 0.5;
      const double sy = (y + 0.5) / scaleFactor - 0.5;
      result(x, y) = bilinearSample(Point2D(sx, sy));
    }
  return result;
}

Image32 Image32::scaleGaussian(double scaleFactor) const {
  const int nw = std::max(1, (int)std::round(width() * scaleFactor));
  const int nh = std::max(1, (int)std::round(height() * scaleFactor));
  const double variance = std::max(0.25, 1. / (scaleFactor * scaleFactor));
  const double radius = 3. * sqrt(variance);
  Image32 result;
  result.setSize(nw, nh);
  for (int y = 0; y < nh; y++)
    for (int x = 0; x < nw; x++) {
      const double sx = (x + 0.5) / scaleFactor - 0.5;
      const double sy = (y + 0.5) / scaleFactor - 0.5;
      result(x, y) = gaussianSample(Point2D(sx, sy), variance, radius);
    }
  return result;
}

Image32 Image32::rotateNearest(double angle) const {
  const double radians = angle * Pi / 180.;
  int nw, nh;
  rotatedBounds(width(), height(), radians, nw, nh);
  Image32 result;
  result.setSize(nw, nh);
  for (int y = 0; y < nh; y++)
    for (int x = 0; x < nw; x++) {
      const Point2D src =
          inverseRotateSamplePoint(x, y, nw, nh, width(), height(), radians);
      result(x, y) = nearestSample(src);
    }
  return result;
}

Image32 Image32::rotateBilinear(double angle) const {
  const double radians = angle * Pi / 180.;
  int nw, nh;
  rotatedBounds(width(), height(), radians, nw, nh);
  Image32 result;
  result.setSize(nw, nh);
  for (int y = 0; y < nh; y++)
    for (int x = 0; x < nw; x++) {
      const Point2D src =
          inverseRotateSamplePoint(x, y, nw, nh, width(), height(), radians);
      result(x, y) = bilinearSample(src);
    }
  return result;
}

Image32 Image32::rotateGaussian(double angle) const {
  const double radians = angle * Pi / 180.;
  int nw, nh;
  rotatedBounds(width(), height(), radians, nw, nh);
  const double variance = 0.5;
  const double radius = 3. * sqrt(variance);
  Image32 result;
  result.setSize(nw, nh);
  for (int y = 0; y < nh; y++)
    for (int x = 0; x < nw; x++) {
      const Point2D src =
          inverseRotateSamplePoint(x, y, nw, nh, width(), height(), radians);
      result(x, y) = gaussianSample(src, variance, radius);
    }
  return result;
}

void Image32::setAlpha(const Image32 &matte) {
  ///////////////////////////
  // Set alpha values here //
  ///////////////////////////
  WARN("method undefined");
} // no

Image32 Image32::composite(const Image32 &overlay) const {
  /////////////////////////
  // Do compositing here //
  /////////////////////////
  WARN("method undefined");
  return Image32();
}

// his static method takes in two images and a cross-disolving
// value in the range [0,1], and generates the specified blend of
//  the two images.
Image32 Image32::CrossDissolve(const Image32 &source,
                               const Image32 &destination, double blendWeight) {
  Image32 result;
  result.setSize(source.width(), source.height());
  for (int y = 0; y < source.height(); y++)
    for (int x = 0; x < source.width(); x++) {
      const Pixel32 &s = source(x, y);
      const Pixel32 &d = destination(x, y);
      result(x, y) = makePixel((1. - blendWeight) * s.r + blendWeight * d.r,
                               (1. - blendWeight) * s.g + blendWeight * d.g,
                               (1. - blendWeight) * s.b + blendWeight * d.b,
                               (1. - blendWeight) * s.a + blendWeight * d.a);
    }
  return result;
}
// This method uses a set of oriented line segment pairs
// to warp the current image. In order to implement
//  this method you will most likely want to call
//  Image::OrientedLineSegmentPairs::getSourcePosition
//   which returns the position of the source pixel
//   you want to sample at in order to compute the
//   color value at the target. (Assuming that you have
// implemented Image::OrientedLineSegment::GetSourcePosition,
// the
// Image::OrientedLineSegmentPairs::getSourcePosition
// method should not need any implementation.)
Image32 Image32::warp(const OrientedLineSegmentPairs &olsp) const {
  Image32 result;
  result.setSize(width(), height());
  for (int y = 0; y < height(); y++)
    for (int x = 0; x < width(); x++) {
      const Point2D target(x, y);
      const Point2D sourcePos = olsp.getSourcePosition(target);
      result(x, y) = bilinearSample(sourcePos);
    }
  return result;
}

Image32 Image32::funFilter(void) const {
  Image32 result;
  result.setSize(width(), height());
  const double cx = (width() - 1) * 0.5;
  const double cy = (height() - 1) * 0.5;
  const double maxR = sqrt(cx * cx + cy * cy);
  for (int y = 0; y < height(); y++)
    for (int x = 0; x < width(); x++) {
      const Point2D target = Point2D(x, y);
      // source will be reverse black hole; dist from center
      // determines radius of pixels to blend

      double dx = x - cx;
      double dy = y - cy;
      const double r = sqrt(dx * dx + dy * dy);
      const double theta = atan2(dy, dx) + 2. * exp(-r / maxR);
      const Point2D source(cx + r * cos(theta), cy + r * sin(theta));
      result(x, y) = bilinearSample(source);
    }
  return result;
}

Image32 Image32::crop(int x1, int y1, int x2, int y2) const {
  const int left = std::min(x1, x2);
  const int right = std::max(x1, x2);
  const int top = std::min(y1, y2);
  const int bottom = std::max(y1, y2);
  const int cw = std::max(0, right - left + 1);
  const int ch = std::max(0, bottom - top + 1);
  Image32 result;
  result.setSize(cw, ch);
  for (int y = 0; y < ch; y++)
    for (int x = 0; x < cw; x++)
      result(x, y) = getClamped(*this, left + x, top + y);
  return result;
}
