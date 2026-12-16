#include <cmath>
#include  <Util/exceptions.h>
#include "scene.h"
#include "box.h"

using namespace Ray;
using namespace Util;

namespace
{
	struct Hit
	{
		double t;
		Point3D n;
	};

	void AddHit( Hit *hits , int &n , double t , Point3D normal )
	{
		for( int i=0 ; i<n ; i++ ) if( fabs( hits[i].t - t )<1e-6 ) return;
		if( n>=2 ) return;
		hits[n].t = t;
		double len2 = normal.squareNorm();
		hits[n].n = len2>Epsilon ? normal / sqrt( len2 ) : Point3D( 0. , 1. , 0. );
		n++;
		for( int i=1 ; i<n ; i++ )
		{
			Hit key = hits[i];
			int j = i-1;
			while( j>=0 && hits[j].t>key.t ){ hits[j+1] = hits[j] ; j--; }
			hits[j+1] = key;
		}
	}

	int BoxHits( Point3D center , Point3D length , const Ray3D &ray , Hit *hits )
	{
		double tMin = -Infinity , tMax = Infinity;
		int axisIn = 0 , axisOut = 0;
		double signIn = 1 , signOut = 1;
		bool side = false;
		for( int d=0 ; d<3 ; d++ )
		{
			double h = fabs( length[d] ) * 0.5;
			double b0 = center[d] - h , b1 = center[d] + h;
			double o = ray.position[d] , dir = ray.direction[d];
			if( fabs( dir )<=1e-12 )
			{
				if( o<b0 || o>b1 ) return 0;
				continue;
			}
			double t1 = ( b0 - o ) / dir , t2 = ( b1 - o ) / dir;
			double s1 = -1 , s2 = 1;
			if( t1>t2 ){ double tmp = t1 ; t1 = t2 ; t2 = tmp ; tmp = s1 ; s1 = s2 ; s2 = tmp; }
			if( t1>tMin ){ tMin = t1 ; axisIn = d ; signIn = s1 ; side = true; }
			if( t2<tMax ){ tMax = t2 ; axisOut = d ; signOut = s2 ; side = true; }
			if( tMin>tMax ) return 0;
		}
		int n = 0;
		if( !side ) return 0;
		Point3D nIn , nOut;
		nIn[axisIn] = signIn;
		nOut[axisOut] = signOut;
		AddHit( hits , n , tMin , nIn );
		AddHit( hits , n , tMax , nOut );
		return n;
	}
}

/////////
// Box //
/////////

void Box::init( const LocalSceneData& data )
{
	if( _materialIndex<0 ) THROW( "negative material index: " , _materialIndex );
	else if( _materialIndex>=data.materials.size() ) THROW( "material index out of bounds: " , _materialIndex , " <= " , data.materials.size() );
	else _material = &data.materials[ _materialIndex ];
	_primitiveNum = 1;
}

void Box::updateBoundingBox( void )
{
	Point3D h( fabs( length[0] ) * 0.5 , fabs( length[1] ) * 0.5 , fabs( length[2] ) * 0.5 );
	_bBox = BoundingBox3D( center - h , center + h );
	const double pad = 1e-5;
	for( int d=0 ; d<3 ; d++ ){ _bBox[0][d] -= pad ; _bBox[1][d] += pad; }
}

void Box::initOpenGL( void )
{
	/////////////////////////////////////////
	// Do any necessary OpenGL set-up here //
	/////////////////////////////////////////
	WARN_ONCE( "method undefined" );

	// Sanity check to make sure that OpenGL state is good
	ASSERT_OPEN_GL_STATE();	
}

bool Box::processFirstIntersection( const Util::Ray3D &ray , const Util::BoundingBox1D &range , const RayIntersectionFilter &rFilter , const RayIntersectionKernel &rKernel , ShapeProcessingInfo spInfo , unsigned int tIdx ) const
{
	RayTracingStats::IncrementRayPrimitiveIntersectionNum();
	spInfo.material = _material;

	Hit hits[2];
	int n = BoxHits( center , length , ray , hits );
	for( int i=0 ; i<n ; i++ )
	{
		if( !range.isInside( Point1D( hits[i].t ) ) || !rFilter( hits[i].t ) ) continue;
		RayShapeIntersectionInfo info;
		info.t = hits[i].t;
		info.position = ray( hits[i].t );
		info.normal = hits[i].n;
		rKernel( spInfo , info );
		return true;
	}
	return false;
}

int Box::processAllIntersections( const Util::Ray3D &ray , const Util::BoundingBox1D &range , const RayIntersectionFilter &rFilter , const RayIntersectionKernel &rKernel , ShapeProcessingInfo spInfo , unsigned int tIdx ) const
{
	RayTracingStats::IncrementRayPrimitiveIntersectionNum();
	spInfo.material = _material;

	Hit hits[2];
	int n = BoxHits( center , length , ray , hits );
	int count = 0;
	for( int i=0 ; i<n ; i++ )
	{
		if( !range.isInside( Point1D( hits[i].t ) ) || !rFilter( hits[i].t ) ) continue;
		RayShapeIntersectionInfo info;
		info.t = hits[i].t;
		info.position = ray( hits[i].t );
		info.normal = hits[i].n;
		count++;
		if( !rKernel( spInfo , info ) ) return count;
	}
	return count;
}
bool Box::isInside( Point3D p ) const
{
	for( int d=0 ; d<3 ; d++ )
	{
		double h = fabs( length[d] ) * 0.5;
		if( fabs( p[d] - center[d] )>h ) return false;
	}
	return true;
}

void Box::drawOpenGL( GLSLProgram * glslProgram ) const
{
	if( !Scene::drawShape( _material ) ) return;
	if( _material ) _material->drawOpenGL( glslProgram );
	double hx = fabs( length[0] ) * 0.5 , hy = fabs( length[1] ) * 0.5 , hz = fabs( length[2] ) * 0.5;
	Point3D p[8] =
	{
		center + Point3D( -hx , -hy , -hz ) , center + Point3D(  hx , -hy , -hz ) ,
		center + Point3D(  hx ,  hy , -hz ) , center + Point3D( -hx ,  hy , -hz ) ,
		center + Point3D( -hx , -hy ,  hz ) , center + Point3D(  hx , -hy ,  hz ) ,
		center + Point3D(  hx ,  hy ,  hz ) , center + Point3D( -hx ,  hy ,  hz )
	};
	int faces[6][4] =
	{
		{ 0 , 3 , 2 , 1 } , { 4 , 5 , 6 , 7 } ,
		{ 0 , 1 , 5 , 4 } , { 3 , 7 , 6 , 2 } ,
		{ 0 , 4 , 7 , 3 } , { 1 , 2 , 6 , 5 }
	};
	glBegin( GL_QUADS );
	for( int f=0 ; f<6 ; f++ )
	{
		Point3D a = p[ faces[f][0] ] , b = p[ faces[f][1] ] , c = p[ faces[f][2] ] , d = p[ faces[f][3] ];
		Point3D n = Point3D::CrossProduct( b - a , d - a );
		double nl = n.length();
		if( nl>Epsilon ) n /= nl;
		glNormal3d( n[0] , n[1] , n[2] );
		glVertex3d( a[0] , a[1] , a[2] );
		glVertex3d( b[0] , b[1] , b[2] );
		glVertex3d( c[0] , c[1] , c[2] );
		glVertex3d( d[0] , d[1] , d[2] );
	}
	glEnd();

	// Sanity check to make sure that OpenGL state is good
	ASSERT_OPEN_GL_STATE();	
}
