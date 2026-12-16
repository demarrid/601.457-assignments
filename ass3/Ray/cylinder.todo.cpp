#include <cmath>
#include <vector>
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

namespace {
void UploadMesh(GLuint &vbo, GLuint &ebo, const std::vector<GLfloat> &pos, const std::vector<GLfloat> &nrm, const std::vector<GLfloat> &tex, const std::vector<GLuint> &idx) {
	GLsizei vNum = (GLsizei)(pos.size() / 3);
	std::vector<GLfloat> data((size_t)vNum * 8);
	for (GLsizei i = 0; i < vNum; i++) {
		data[(size_t)i * 3 + 0] = pos[(size_t)i * 3 + 0];
		data[(size_t)i * 3 + 1] = pos[(size_t)i * 3 + 1];
		data[(size_t)i * 3 + 2] = pos[(size_t)i * 3 + 2];
		data[(size_t)vNum * 3 + (size_t)i * 3 + 0] = nrm[(size_t)i * 3 + 0];
		data[(size_t)vNum * 3 + (size_t)i * 3 + 1] = nrm[(size_t)i * 3 + 1];
		data[(size_t)vNum * 3 + (size_t)i * 3 + 2] = nrm[(size_t)i * 3 + 2];
		data[(size_t)vNum * 6 + (size_t)i * 2 + 0] = tex[(size_t)i * 2 + 0];
		data[(size_t)vNum * 6 + (size_t)i * 2 + 1] = tex[(size_t)i * 2 + 1];
	}
	if (!vbo) glGenBuffers(1, &vbo);
	glBindBuffer(GL_ARRAY_BUFFER, vbo);
	glBufferData(GL_ARRAY_BUFFER, data.size() * sizeof(GLfloat), data.empty() ? NULL : &data[0], GL_STATIC_DRAW);
	glBindBuffer(GL_ARRAY_BUFFER, 0);
	if (!ebo) glGenBuffers(1, &ebo);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
	glBufferData(GL_ELEMENT_ARRAY_BUFFER, idx.size() * sizeof(GLuint), idx.empty() ? NULL : &idx[0], GL_STATIC_DRAW);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
}
void DrawMesh(GLuint vbo, GLuint ebo) {
	if (!vbo || !ebo) return;
	glBindBuffer(GL_ARRAY_BUFFER, vbo);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
	GLint vBytes = 0, eBytes = 0;
	glGetBufferParameteriv(GL_ARRAY_BUFFER, GL_BUFFER_SIZE, &vBytes);
	glGetBufferParameteriv(GL_ELEMENT_ARRAY_BUFFER, GL_BUFFER_SIZE, &eBytes);
	if (vBytes <= 0 || eBytes <= 0) return;
	GLsizei vNum = vBytes / (GLsizei)(8 * sizeof(GLfloat));
	glEnableClientState(GL_VERTEX_ARRAY);
	glEnableClientState(GL_NORMAL_ARRAY);
	glEnableClientState(GL_TEXTURE_COORD_ARRAY);
	glVertexPointer(3, GL_FLOAT, 0, (GLvoid *)0);
	glNormalPointer(GL_FLOAT, 0, (GLvoid *)(sizeof(GLfloat) * vNum * 3));
	glTexCoordPointer(2, GL_FLOAT, 0, (GLvoid *)(sizeof(GLfloat) * vNum * 6));
	glDrawElements(GL_TRIANGLES, eBytes / (GLsizei)sizeof(GLuint), GL_UNSIGNED_INT, (GLvoid *)0);
	glDisableClientState(GL_VERTEX_ARRAY);
	glDisableClientState(GL_NORMAL_ARRAY);
	glDisableClientState(GL_TEXTURE_COORD_ARRAY);
	glBindBuffer(GL_ARRAY_BUFFER, 0);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
}
}

void Cylinder::initOpenGL( void )
{
	int n = (int)OpenGLTessellationComplexity;
	if( n<3 ) n = 3;
	double r = fabs( radius );
	double y0 = center[1] - fabs( height ) * 0.5;
	double y1 = center[1] + fabs( height ) * 0.5;
	std::vector<GLfloat> pos, nrm, tex;
	std::vector<GLuint> idx;
	auto add = [&](double x, double y, double z, double nx, double ny, double nz, double u, double v) {
		pos.push_back( (GLfloat)x ); pos.push_back( (GLfloat)y ); pos.push_back( (GLfloat)z );
		nrm.push_back( (GLfloat)nx ); nrm.push_back( (GLfloat)ny ); nrm.push_back( (GLfloat)nz );
		tex.push_back( (GLfloat)u ); tex.push_back( (GLfloat)v );
	};
	for( int i=0 ; i<=n ; i++ )
	{
		double t = 2.0 * Pi * i / n;
		double c = cos( t ) , s = sin( t );
		add( center[0] + r * c , y0 , center[2] + r * s , c , 0 , s , (double)i / n , 0 );
		add( center[0] + r * c , y1 , center[2] + r * s , c , 0 , s , (double)i / n , 1 );
	}
	for( int i=0 ; i<n ; i++ )
	{
		GLuint b0 = (GLuint)(2 * i) , t0 = b0 + 1 , b1 = (GLuint)(2 * (i + 1)) , t1 = b1 + 1;
		idx.push_back( b0 ); idx.push_back( t0 ); idx.push_back( t1 );
		idx.push_back( b0 ); idx.push_back( t1 ); idx.push_back( b1 );
	}
	GLuint topCenter = (GLuint)(pos.size() / 3);
	add( center[0] , y1 , center[2] , 0 , 1 , 0 , 0.5 , 0.5 );
	for( int i=0 ; i<=n ; i++ )
	{
		double t = 2.0 * Pi * i / n;
		add( center[0] + r * cos( t ) , y1 , center[2] + r * sin( t ) , 0 , 1 , 0 , 0.5 + 0.5 * cos( t ) , 0.5 + 0.5 * sin( t ) );
	}
	for( int i=0 ; i<n ; i++ )
	{
		idx.push_back( topCenter );
		idx.push_back( topCenter + 1 + (GLuint)i + 1 );
		idx.push_back( topCenter + 1 + (GLuint)i );
	}
	GLuint botCenter = (GLuint)(pos.size() / 3);
	add( center[0] , y0 , center[2] , 0 , -1 , 0 , 0.5 , 0.5 );
	for( int i=0 ; i<=n ; i++ )
	{
		double t = 2.0 * Pi * i / n;
		add( center[0] + r * cos( t ) , y0 , center[2] + r * sin( t ) , 0 , -1 , 0 , 0.5 + 0.5 * cos( t ) , 0.5 + 0.5 * sin( t ) );
	}
	for( int i=0 ; i<n ; i++ )
	{
		idx.push_back( botCenter );
		idx.push_back( botCenter + 1 + (GLuint)i );
		idx.push_back( botCenter + 1 + (GLuint)i + 1 );
	}
	UploadMesh( _vertexBufferID , _elementBufferID , pos , nrm , tex , idx );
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
	if( !Scene::drawShape( _material ) ) return;
	if( _material ) _material->drawOpenGL( glslProgram );
	DrawMesh( _vertexBufferID , _elementBufferID );
	ASSERT_OPEN_GL_STATE();
}
