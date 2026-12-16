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
#include <cmath>
#include <SVD/SVDFit.h>
#include <SVD/MatrixMNTC.h>
#include <Util/exceptions.h>
#include "geometry.h"

namespace Util
{
	////////////////////////////
	// EulerRotationParameter //
	////////////////////////////
	Matrix3D EulerRotationParameter::operator() ( void ) const
	{
		double x = parameter[0] , y = parameter[1] , z = parameter[2];
		double cx = cos(x) , sx = sin(x);
		double cy = cos(y) , sy = sin(y);
		double cz = cos(z) , sz = sin(z);

		Matrix3D rx = Matrix3D::Identity();
		rx(1,1) = cx ; rx(1,2) = -sx;
		rx(2,1) = sx ; rx(2,2) =  cx;

		Matrix3D ry = Matrix3D::Identity();
		ry(0,0) =  cy ; ry(0,2) = sy;
		ry(2,0) = -sy ; ry(2,2) = cy;

		Matrix3D rz = Matrix3D::Identity();
		rz(0,0) = cz ; rz(0,1) = -sz;
		rz(1,0) = sz ; rz(1,1) =  cz;

		return rz * ry * rx;
	}

	/////////////////////////////////
	// QuaternionRotationParameter //
	/////////////////////////////////
	Matrix3D QuaternionRotationParameter::operator()( void ) const
	{
		double n2 = parameter.squareNorm();
		if( n2<=Epsilon ) return Matrix3D::Identity();
		Quaternion q = parameter * ( 1. / sqrt( n2 ) );
		double w = q.real;
		double x = q.imag[0] , y = q.imag[1] , z = q.imag[2];

		Matrix3D r;
		r(0,0) = 1. - 2.*( y*y + z*z );
		r(0,1) = 2.*( x*y - w*z );
		r(0,2) = 2.*( x*z + w*y );
		r(1,0) = 2.*( x*y + w*z );
		r(1,1) = 1. - 2.*( x*x + z*z );
		r(1,2) = 2.*( y*z - w*x );
		r(2,0) = 2.*( x*z - w*y );
		r(2,1) = 2.*( y*z + w*x );
		r(2,2) = 1. - 2.*( x*x + y*y );
		return r;
	}
}
