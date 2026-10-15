#include <cmath>
#include <Util/exceptions.h>
#include <Util/polynomial.h>
#include "scene.h"
#include "cone.h"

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
		if( n>=4 ) return;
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

	int ConeHits( Point3D center , double radius , double height , const Ray3D &ray , Hit *hits )
	{
		double h = fabs( height );
		if( h<=Epsilon ) return 0;
		double ox = ray.position[0] - center[0];
		double oy = ray.position[1] - center[1];
		double oz = ray.position[2] - center[2];
		double dx = ray.direction[0] , dy = ray.direction[1] , dz = ray.direction[2];
		double yTip = h * 0.5 , yBase = -h * 0.5;
		double k = radius / h;
		double k2 = k * k;
		int n = 0;
		double A = dx * dx + dz * dz - k2 * dy * dy;
		double B = 2. * ( ox * dx + oz * dz + k2 * ( yTip - oy ) * dy );
		double C = ox * ox + oz * oz - k2 * ( yTip - oy ) * ( yTip - oy );
		auto onSide = [&]( double t )
		{
			double y = oy + t * dy;
			if( y<yBase-1e-6 || y>yTip+1e-6 ) return;
			double x = ox + t * dx , z = oz + t * dz;
			double ny = k2 * ( yTip - y );
			AddHit( hits , n , t , Point3D( x , ny , z ) );
		};
		if( fabs( A )<1e-12 )
		{
			if( fabs( B )>1e-12 ) onSide( -C / B );
		}
		else
		{
			double disc = B * B - 4. * A * C;
			if( disc>=0 )
			{
				double s = sqrt( disc );
				onSide( ( -B - s ) / ( 2. * A ) );
				if( disc>0 ) onSide( ( -B + s ) / ( 2. * A ) );
			}
		}
		if( fabs( dy )>1e-12 )
		{
			double t = ( yBase - oy ) / dy;
			double x = ox + t * dx , z = oz + t * dz;
			if( x * x + z * z<=radius * radius + 1e-8 ) AddHit( hits , n , t , Point3D( 0. , -1. , 0. ) );
		}
		return n;
	}
}

//////////
// Cone //
//////////

void Cone::init( const LocalSceneData &data )
{
	if( _materialIndex<0 ) THROW( "negative material index: " , _materialIndex );
	else if( _materialIndex>=data.materials.size() ) THROW( "material index out of bounds: " , _materialIndex , " <= " , data.materials.size() );
	else _material = &data.materials[ _materialIndex ];
	_primitiveNum = 1;
}

void Cone::updateBoundingBox( void )
{
	double h = fabs( height ) * 0.5 , r = fabs( radius );
	_bBox = BoundingBox3D( center + Point3D( -r , -h , -r ) , center + Point3D( r , h , r ) );
	const double pad = 1e-5;
	for( int d=0 ; d<3 ; d++ ){ _bBox[0][d] -= pad ; _bBox[1][d] += pad; }
}

void Cone::initOpenGL( void )
{
	/////////////////////////////////////////
	// Do any necessary OpenGL set-up here //
	/////////////////////////////////////////
	WARN_ONCE( "method undefined" );

	// Sanity check to make sure that OpenGL state is good
	ASSERT_OPEN_GL_STATE();	
}

bool Cone::processFirstIntersection( const Ray3D &ray , const BoundingBox1D &range , const RayIntersectionFilter &rFilter , const RayIntersectionKernel &rKernel , ShapeProcessingInfo spInfo , unsigned int tIdx ) const
{
	RayTracingStats::IncrementRayPrimitiveIntersectionNum();
	spInfo.material = _material;

	Hit hits[4];
	int n = ConeHits( center , radius , height , ray , hits );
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

int Cone::processAllIntersections( const Ray3D &ray , const BoundingBox1D &range , const RayIntersectionFilter &rFilter , const RayIntersectionKernel &rKernel , ShapeProcessingInfo spInfo , unsigned int tIdx ) const
{
	RayTracingStats::IncrementRayPrimitiveIntersectionNum();
	spInfo.material = _material;

	Hit hits[4];
	int n = ConeHits( center , radius , height , ray , hits );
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
bool Cone::isInside( Point3D p ) const
{
	double h = fabs( height );
	if( h<=Epsilon ) return false;
	double y = p[1] - center[1];
	double yTip = h * 0.5 , yBase = -h * 0.5;
	if( y<yBase || y>yTip ) return false;
	double rad = radius * ( yTip - y ) / h;
	double x = p[0] - center[0] , z = p[2] - center[2];
	return x * x + z * z<=rad * rad;
}

void Cone::drawOpenGL( GLSLProgram * glslProgram ) const
{
	//////////////////////////////
	// Do OpenGL rendering here //
	//////////////////////////////
	WARN_ONCE( "method undefined" );

	// Sanity check to make sure that OpenGL state is good
	ASSERT_OPEN_GL_STATE();	
}
