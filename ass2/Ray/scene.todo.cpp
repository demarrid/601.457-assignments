#include <cmath>
#include <Util/exceptions.h>
#include "scene.h"

using namespace Ray;
using namespace Util;

///////////
// Scene //
///////////
Point3D Scene::Reflect( Point3D v , Point3D n )
{
	if( v.squareNorm()<=Epsilon || n.squareNorm()<=Epsilon ) return v;
	v = v.unit();
	n = n.unit();
	return v - n * ( 2. * Point3D::Dot( v , n ) );
}

bool Scene::Refract( Point3D v , Point3D n , double ir , Point3D& refract )
{
	if( ir<=Epsilon || v.squareNorm()<=Epsilon || n.squareNorm()<=Epsilon ) return false;
	v = v.unit();
	n = n.unit();
	double cosi = Point3D::Dot( v , n );
	double eta;
	if( cosi>0 )
	{
		eta = ir;
		n = -n;
	}
	else
	{
		eta = 1. / ir;
		cosi = -cosi;
	}
	double k = 1. - eta * eta * ( 1. - cosi * cosi );
	if( k<-1e-8 ) return false;
	if( k<0 ) k = 0;
	refract = ( v * eta + n * ( eta * cosi - sqrt( k ) ) ).unit();
	return true;
}

namespace
{
	const double RayBias = 1e-4;

	Point3D NextLimit( Point3D limit , Point3D factor )
	{
		Point3D out;
		for( int c=0 ; c<3 ; c++ ) out[c] = factor[c]>Epsilon ? limit[c] / factor[c] : Infinity;
		return out;
	}

	bool Above( Point3D value , Point3D limit )
	{
		return value[0]>limit[0] || value[1]>limit[1] || value[2]>limit[2];
	}

	double Clamp01( double x )
	{
		if( x<0 ) return 0;
		if( x>1 ) return 1;
		return x;
	}
}

Point3D Scene::getColor( Ray3D ray , int rDepth , Point3D cLimit , unsigned int lightSamples , bool binaryShadows , unsigned int tIdx )
{
	if( ray.direction.squareNorm()<=Epsilon ) return Point3D();
	ray.direction = ray.direction.unit();
	Point3D color;
	RayTracingStats::IncrementRayNum();
	ShapeProcessingInfo spInfo;
	RayIntersectionFilter rFilter = []( double ){ return true; };
	RayIntersectionKernel rKernel = [&]( const ShapeProcessingInfo &spInfo , const RayShapeIntersectionInfo &_iInfo )
	{
		const Material *mat = spInfo.material;
		if( !mat ) return true;

		RayShapeIntersectionInfo iInfo = _iInfo;
		iInfo.position = spInfo.localToGlobal * _iInfo.position;
		Point3D n = spInfo.normalLocalToGlobal * _iInfo.normal;
		if( n.squareNorm()>Epsilon ) n = n.unit();
		iInfo.normal = n;
		iInfo.texture = _iInfo.texture;

		Point3D tex( 1. , 1. , 1. );
		if( mat->tex )
		{
			const Image::Image32 &image = mat->tex->_image;
			int w = image.width() , h = image.height();
			if( w>0 && h>0 )
			{
				double u = Clamp01( iInfo.texture[0] ) , v = Clamp01( iInfo.texture[1] );
				Image::Pixel32 pix = image.bilinearSample( Point2D( u * ( w - 1 ) , v * ( h - 1 ) ) );
				tex = Point3D( pix.r / 255. , pix.g / 255. , pix.b / 255. );
			}
		}

		color = mat->emissive * tex;
		for( int i=0 ; i<(int)_globalData.lights.size() ; i++ )
		{
			Light *light = _globalData.lights[i];
			color += light->getAmbient( ray , iInfo , *mat ) * tex;
			Point3D diff = light->getDiffuse( ray , iInfo , *mat );
			Point3D spec = light->getSpecular( ray , iInfo , *mat );
			if( diff.squareNorm()<=Epsilon && spec.squareNorm()<=Epsilon ) continue;
			Point3D vis( 1. , 1. , 1. );
			if( binaryShadows )
			{
				if( light->isInShadow( iInfo , *this , tIdx ) ) vis = Point3D();
			}
			else vis = light->transparency( iInfo , *this , cLimit , lightSamples , tIdx );
			color += diff * tex * vis;
			color += spec * tex * vis;
		}

		bool outside = Point3D::Dot( ray.direction , n )<0;
		if( rDepth>0 && outside && Above( mat->specular , cLimit ) && n.squareNorm()>Epsilon )
		{
			Point3D rd = Reflect( ray.direction , n );
			if( rd.squareNorm()>Epsilon )
			{
				Point3D rc = getColor( Ray3D( iInfo.position , rd ) , rDepth-1 , NextLimit( cLimit , mat->specular ) , lightSamples , binaryShadows , tIdx );
				color += rc * mat->specular;
			}
		}
		if( rDepth>0 && Above( mat->transparent , cLimit ) && n.squareNorm()>Epsilon )
		{
			Point3D refr;
			if( Refract( ray.direction , n , mat->ir , refr ) )
			{
				Point3D tc = getColor( Ray3D( iInfo.position , refr ) , rDepth-1 , NextLimit( cLimit , mat->transparent ) , lightSamples , binaryShadows , tIdx );
				color += tc * mat->transparent;
			}
		}
		return true;
	};

	processFirstIntersection( ray , BoundingBox1D( RayBias , Infinity ) , rFilter , rKernel , spInfo , tIdx );
	return color;
}

//////////////
// Material //
//////////////
void Material::drawOpenGL( GLSLProgram * glslProgram ) const
{
	//////////////////////////////
	// Do OpenGL rendering here //
	//////////////////////////////
	WARN_ONCE( "method undefined" );

	// Sanity check to make sure that OpenGL state is good
	ASSERT_OPEN_GL_STATE();	
}

/////////////
// Texture //
/////////////
void Texture::initOpenGL( void )
{
	///////////////////////////////////
	// Do OpenGL texture set-up here //
	///////////////////////////////////
	WARN_ONCE( "method undefined" );

	// Sanity check to make sure that OpenGL state is good
	ASSERT_OPEN_GL_STATE();	
}
