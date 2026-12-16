#include "camera.h"
#include "shape.h"
#include <Util/exceptions.h>
#include <cmath>

using namespace Ray;
using namespace Util;

////////////
// Camera //
////////////

Ray3D Camera::getRay(int i, int j, int width, int height) const {
  Point3D f = forward.unit();
  Point3D r = Point3D::CrossProduct(f, up);
  double rl = r.length();
  if (rl <= Epsilon || width <= 0 || height <= 0) {
    return Ray3D(position, f);
  }
  r /= rl;
  Point3D u = Point3D::CrossProduct(r, f).unit();
  double tanHalf = tan(heightAngle * 0.5);
  double aspect = (double)width / (double)height;
  double px = ((i + 0.5) / (double)width) * 2.0 - 1.0;
  double py = ((j + 0.5) / (double)height) * 2.0 - 1.0;
  Point3D dir = f + r * (px * tanHalf * aspect) + u * (py * tanHalf);
  return Ray3D(position, dir.unit());
}

void Camera::drawOpenGL(void) const {
  Point3D f = forward.unit();
  Point3D u = up.unit();
  Point3D at = position + f;
  glMatrixMode(GL_MODELVIEW);
  glLoadIdentity();
  gluLookAt(position[0], position[1], position[2], at[0], at[1], at[2], u[0], u[1], u[2]);

  // Sanity check to make sure that OpenGL state is good
  ASSERT_OPEN_GL_STATE();
}

namespace {
void Orbit(Point3D &position, Point3D &forward, Point3D &up, Point3D &right, Point3D center, Point3D axis, float degrees) {
  double len = axis.length();
  if (len <= Epsilon) return;
  axis /= len;
  double rad = degrees * Pi / 180.0;
  double c = cos(rad), s = sin(rad);
  auto rot = [&](Point3D v) {
    return v * c + Point3D::CrossProduct(axis, v) * s + axis * (Point3D::Dot(axis, v) * (1.0 - c));
  };
  position = center + rot(position - center);
  forward = rot(forward);
  up = rot(up);
  if (forward.squareNorm() > Epsilon) forward = forward.unit();
  if (up.squareNorm() > Epsilon) up = up.unit();
  right = Point3D::CrossProduct(forward, up);
  if (right.length() > Epsilon) {
    right /= right.length();
    up = Point3D::CrossProduct(right, forward).unit();
  }
}
}

void Camera::rotateUp(Point3D center, float angle) {
  Orbit(position, forward, up, right, center, up, angle);
}

void Camera::rotateRight(Point3D center, float angle) {
  Orbit(position, forward, up, right, center, right, angle);
}

void Camera::moveForward(float dist) {
  position += forward * dist;
  //////////////////////////////////
  // Move the camera forward here //
  //////////////////////////////////
}

void Camera::moveRight(float dist) {
  position += right * dist;
  ///////////////////////////////////////
  // Move the camera to the right here //
  ///////////////////////////////////////
}

void Camera::moveUp(float dist) {
  position += up * dist;
  /////////////////////////////
  // Move the camera up here //
  /////////////////////////////
}
