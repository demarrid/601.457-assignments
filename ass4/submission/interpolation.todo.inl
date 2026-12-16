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

#include <math.h>
#include <Util/exceptions.h>

namespace Util
{
	///////////////////
	// Interpolation //
	///////////////////
	template< typename SampleType >
	SampleType Interpolation::Sample( const std::vector< SampleType > &samples , double t , int interpolationType )
	{
		const int n = (int)samples.size();
		auto wrap = [&]( int i ) -> const SampleType &
		{
			int m = i % n;
			if( m<0 ) m += n;
			return samples[m];
		};

		switch( interpolationType )
		{
		case NEAREST:
		{
			t *= samples.size();
			int it1 = (int)floor(t);
			int it2 = ( it1 + 1 ) % samples.size();
			t -= it1;
			if( t<0.5 ) return samples[it1];
			else        return samples[it2];
			break;
		}
		case LINEAR:
		{
			double u = t * n;
			int i0 = (int)floor( u );
			double f = u - i0;
			return wrap( i0 ) * ( 1. - f ) + wrap( i0 + 1 ) * f;
		}
		case CATMULL_ROM:
		{
			double u = t * n;
			int i1 = (int)floor( u );
			double f = u - i1;
			double f2 = f * f , f3 = f2 * f;
			const SampleType &p0 = wrap( i1 - 1 );
			const SampleType &p1 = wrap( i1 );
			const SampleType &p2 = wrap( i1 + 1 );
			const SampleType &p3 = wrap( i1 + 2 );
			return ( p1 * 2.
				+ ( p2 - p0 ) * f
				+ ( p0 * 2. - p1 * 5. + p2 * 4. - p3 ) * f2
				+ ( p0 * -1. + p1 * 3. - p2 * 3. + p3 ) * f3 ) * 0.5;
		}
		case UNIFORM_CUBIC_B_SPLINE:
		{
			double u = t * n;
			int i1 = (int)floor( u );
			double f = u - i1;
			double f2 = f * f , f3 = f2 * f;
			const SampleType &p0 = wrap( i1 - 1 );
			const SampleType &p1 = wrap( i1 );
			const SampleType &p2 = wrap( i1 + 1 );
			const SampleType &p3 = wrap( i1 + 2 );
			double b0 = ( ( 1. - f ) * ( 1. - f ) * ( 1. - f ) ) / 6.;
			double b1 = ( 3. * f3 - 6. * f2 + 4. ) / 6.;
			double b2 = ( -3. * f3 + 3. * f2 + 3. * f + 1. ) / 6.;
			double b3 = f3 / 6.;
			return p0 * b0 + p1 * b1 + p2 * b2 + p3 * b3;
		}
		default:
			ERROR_OUT( "unrecognized interpolation type" );
			return samples[0];
		}
	}
}