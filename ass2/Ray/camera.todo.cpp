#include <cmath>
#include <Util/exceptions.h>
#include "camera.h"
#include "shape.h"

using namespace Ray;
using namespace Util;

////////////
// Camera //
////////////

Ray3D Camera::getRay( int i , int j , int width , int height ) const
{
	Point3D f = forward.unit();
	Point3D r = Point3D::CrossProduct( f , up );
	double rl = r.length();
	if( rl<=Epsilon || width<=0 || height<=0 ) return Ray3D( position , f );
	r /= rl;
	Point3D u = Point3D::CrossProduct( r , f ).unit();
	double tanHalf = tan( heightAngle * 0.5 );
	double aspect = (double)width / (double)height;
	double px = ( ( i + 0.5 ) / (double)width ) * 2.0 - 1.0;
	double py = ( ( j + 0.5 ) / (double)height ) * 2.0 - 1.0;
	Point3D dir = f + r * ( px * tanHalf * aspect ) + u * ( py * tanHalf );
	return Ray3D( position , dir.unit() );
}

void Camera::drawOpenGL( void ) const
{
	//////////////////////////////
	// Do OpenGL rendering here //
	//////////////////////////////
	WARN_ONCE( "method undefined" );

	// Sanity check to make sure that OpenGL state is good
	ASSERT_OPEN_GL_STATE();	
}

void Camera::rotateUp( Point3D center , float angle )
{
	///////////////////////////////////////////////////
	// Rotate the camera about the up direction here //
	///////////////////////////////////////////////////
	WARN_ONCE( "method undefined" );
}

void Camera::rotateRight( Point3D center , float angle )
{
	//////////////////////////////////////////////////////
	// Rotate the camera about the right direction here //
	//////////////////////////////////////////////////////
	WARN_ONCE( "method undefined" );
}

void Camera::moveForward( float dist )
{
	//////////////////////////////////
	// Move the camera forward here //
	//////////////////////////////////
	WARN_ONCE( "method undefined" );
}

void Camera::moveRight( float dist )
{
	///////////////////////////////////////
	// Move the camera to the right here //
	///////////////////////////////////////
	WARN_ONCE( "method undefined" );
}

void Camera::moveUp( float dist )
{
	/////////////////////////////
	// Move the camera up here //
	/////////////////////////////
	WARN_ONCE( "method undefined" );
}
