/*
Copyright (c) 2019, Michael Kazhdan
All rights reserved.

Redistribution and use in source and binary forms, with or without modification,
are permitted provided that the following conditions are met:

Redistributions of source code must retain the above copyright notice, this list of
conditions and the following disclaimer. Redistributions in binary form must reproduce
the above copyright notice, this list of conditions and the following disclaimer
in the documentation and/or other materials provided with the distribution. 

Neither the name of the Johns Hopkins University nor the names of its contributors
may be used to endorse or promote products derived from this software without specific
prior written permission. 

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND ANY
EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO THE IMPLIED WARRANTIES 
OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT
SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT,
INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED
TO, PROCUREMENT OF SUBSTITUTE  GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR
BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN
ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH
DAMAGE.
*/

namespace Util
{
	////////////
	// Matrix //
	////////////
	template< unsigned int Dim >
	Matrix< Dim , Dim > Matrix< Dim , Dim >::Exp( const Matrix &m , int terms )
	{
		Matrix sum = Identity();
		Matrix term = Identity();
		for( int k=1 ; k<terms ; k++ )
		{
			term = ( term * m ) * ( 1. / k );
			sum = sum + term;
		}
		return sum;
	}

	template< unsigned int Dim >
	Matrix< Dim , Dim > Matrix< Dim , Dim >::closestRotation( void ) const
	{
		Matrix u , d , vt;
		SVD( u , d , vt );
		for( unsigned int i=0 ; i<Dim ; i++ ) if( d(i,i)<0 )
		{
			d(i,i) = -d(i,i);
			for( unsigned int r=0 ; r<Dim ; r++ ) u(r,i) = -u(r,i);
		}
		if( ( u * vt ).determinant()<0 )
			for( unsigned int r=0 ; r<Dim ; r++ ) u(r,Dim-1) = -u(r,Dim-1);
		return u * vt;
	}

	/////////////////
	// BoundingBox //
	/////////////////
	template< unsigned int Dim >
	BoundingBox< 1 > BoundingBox< Dim >::intersect( const Ray< Dim > &ray ) const
	{
		if( isEmpty() ) return BoundingBox< 1 >();
		double tMin = -Infinity , tMax = Infinity;
		for( unsigned int d=0 ; d<Dim ; d++ )
		{
			double b0 = (*this)[0][d] , b1 = (*this)[1][d];
			if( b1-b0<1e-12 )
			{
				double mid = 0.5 * ( b0 + b1 );
				b0 = mid - 1e-6;
				b1 = mid + 1e-6;
			}
			double o = ray.position[d] , dir = ray.direction[d];
			if( dir<Epsilon && dir>-Epsilon )
			{
				if( o<b0 || o>b1 ) return BoundingBox< 1 >();
				continue;
			}
			double inv = 1. / dir;
			double ta = ( b0 - o ) * inv , tb = ( b1 - o ) * inv;
			if( ta>tb ){ double tmp = ta ; ta = tb ; tb = tmp; }
			if( ta>tMin ) tMin = ta;
			if( tb<tMax ) tMax = tb;
			if( tMin>tMax+1e-8 ) return BoundingBox< 1 >();
		}
		if( tMin>tMax )
		{
			double mid = 0.5 * ( tMin + tMax );
			tMin = mid;
			tMax = mid;
		}
		const double pad = 1e-8;
		return BoundingBox< 1 >( Point< 1 >( tMin - pad ) , Point< 1 >( tMax + pad ) );
	}

	/////////////
	// Quadric //
	/////////////
	template< unsigned int Dim >
	Quadric< 1 > Quadric< Dim >::intersect( const Ray< Dim > &ray ) const
	{
		WARN_ONCE( "method undefined" );
		return Quadric<1>();
	}
}