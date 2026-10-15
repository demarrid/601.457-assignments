#include <cmath>
#include <Util/exceptions.h>
#include "scene.h"
#include "cylinder.h"

using namespace Ray;
using namespace Util;

namespace
{
	struct Hit
	{
		double t;
		Point3D n;
	};

	void AddHit( Hit *hits , int &n , int cap , double t , Point3D normal )
	{
		for( int i=0 ; i<n ; i++ ) if( fabs( hits[i].t - t )<1e-6 ) return;
		if( n>=cap ) return;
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

	int CylinderHits( Point3D center , double radius , double height , const Ray3D &ray , Hit *hits )
	{
		double ox = ray.position[0] - center[0];
		double oy = ray.position[1] - center[1];
		double oz = ray.position[2] - center[2];
		double dx = ray.direction[0] , dy = ray.direction[1] , dz = ray.direction[2];
		double y0 = -fabs( height ) * 0.5 , y1 = fabs( height ) * 0.5;
		double r2 = radius * radius;
		int n = 0;
		double A = dx * dx + dz * dz;
		double B = 2. * ( ox * dx + oz * dz );
		double C = ox * ox + oz * oz - r2;
		if( A>1e-12 )
		{
			double disc = B * B - 4. * A * C;
			if( disc>=0 )
			{
				double s = sqrt( disc );
				double ts[2] = { ( -B - s ) / ( 2. * A ) , ( -B + s ) / ( 2. * A ) };
				for( int i=0 ; i<2 ; i++ )
				{
					double y = oy + ts[i] * dy;
					if( y<y0-1e-6 || y>y1+1e-6 ) continue;
					double x = ox + ts[i] * dx , z = oz + ts[i] * dz;
					AddHit( hits , n , 4 , ts[i] , Point3D( x , 0. , z ) );
				}
			}
		}
		if( fabs( dy )>1e-12 )
		{
			double tBot = ( y0 - oy ) / dy;
			double x = ox + tBot * dx , z = oz + tBot * dz;
			if( x * x + z * z<=r2 + 1e-8 ) AddHit( hits , n , 4 , tBot , Point3D( 0. , -1. , 0. ) );
			double tTop = ( y1 - oy ) / dy;
			x = ox + tTop * dx ; z = oz + tTop * dz;
			if( x * x + z * z<=r2 + 1e-8 ) AddHit( hits , n , 4 , tTop , Point3D( 0. , 1. , 0. ) );
		}
		return n;
	}
}

//////////////
// Cylinder //
//////////////

void Cylinder::init( const LocalSceneData &data )
{
	if( _materialIndex<0 ) THROW( "negative material index: " , _materialIndex );
	else if( _materialIndex>=data.materials.size() ) THROW( "material index out of bounds: " , _materialIndex , " <= " , data.materials.size() );
	else _material = &data.materials[ _materialIndex ];
	_primitiveNum = 1;
}

void Cylinder::updateBoundingBox( void )
{
	Point3D h( fabs( radius ) , fabs( height ) * 0.5 , fabs( radius ) );
	_bBox = BoundingBox3D( center - h , center + h );
	const double pad = 1e-5;
	for( int d=0 ; d<3 ; d++ ){ _bBox[0][d] -= pad ; _bBox[1][d] += pad; }
}

void Cylinder::initOpenGL( void )
{
	/////////////////////////////////////////
	// Do any necessary OpenGL set-up here //
	/////////////////////////////////////////
	WARN_ONCE( "method undefined" );

	// Sanity check to make sure that OpenGL state is good
	ASSERT_OPEN_GL_STATE();	
}

bool Cylinder::processFirstIntersection( const Ray3D &ray , const BoundingBox1D &range , const RayIntersectionFilter &rFilter , const RayIntersectionKernel &rKernel , ShapeProcessingInfo spInfo , unsigned int tIdx ) const
{
	RayTracingStats::IncrementRayPrimitiveIntersectionNum();
	spInfo.material = _material;

	Hit hits[4];
	int n = CylinderHits( center , radius , height , ray , hits );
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

int Cylinder::processAllIntersections( const Ray3D &ray , const BoundingBox1D &range , const RayIntersectionFilter &rFilter , const RayIntersectionKernel &rKernel , ShapeProcessingInfo spInfo , unsigned int tIdx ) const
{
	RayTracingStats::IncrementRayPrimitiveIntersectionNum();
	spInfo.material = _material;

	Hit hits[4];
	int n = CylinderHits( center , radius , height , ray , hits );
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
bool Cylinder::isInside( Point3D p ) const
{
	double x = p[0] - center[0] , y = p[1] - center[1] , z = p[2] - center[2];
	return x * x + z * z<=radius * radius && fabs( y )<=fabs( height ) * 0.5;
}

void Cylinder::drawOpenGL( GLSLProgram *glslProgram ) const
{
	//////////////////////////////
	// Do OpenGL rendering here //
	//////////////////////////////
	WARN_ONCE( "method undefined" );

	// Sanity check to make sure that OpenGL state is good
	ASSERT_OPEN_GL_STATE();	
}
