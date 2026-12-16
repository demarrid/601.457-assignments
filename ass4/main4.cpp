#include <stdio.h>
#include <stdlib.h>
#include <iostream>
#include <fstream>
#include <Util/cmdLineParser.h>
#include <Ray/scene.h>
#include <Ray/window.h>
#include <Ray/box.h>
#include <Ray/cone.h>
#include <Ray/cylinder.h>
#include <Ray/sphere.h>
#include <Ray/torus.h>
#include <Ray/triangle.h>
#include <Ray/fileInstance.h>
#include <Ray/directionalLight.h>
#include <Ray/pointLight.h>
#include <Ray/spotLight.h>
#include <Ray/sphereLight.h>

using namespace std;
using namespace Ray;
using namespace Util;

CmdLineParameter< string > InputRayFile( "in" );
CmdLineParameter< int > ParameterType( "parameter" , RotationParameters::TRIVIAL+1 );
CmdLineParameter< int > InterpolantType( "interpolant" , Interpolation::NEAREST+1 );
CmdLineParameter< int > WindowWidth( "width" , 640 );
CmdLineParameter< int > WindowHeight( "height" , 480 );
CmdLineParameter< int > Complexity( "cplx" , 10 );
CmdLineReadable CPU( "cpu" );
CmdLineParameter< int > Benchmark( "benchmark" , 0 );
CmdLineParameter< string > Output( "out" );
CmdLineParameter< double > RenderTime( "time" , 0. );
CmdLineParameter< int > Depth( "depth" , 2 );
CmdLineParameter< int > Samples( "aa" , 1 );
CmdLineParameter< int > ShadowSamples( "lightSamples" , 1 );
CmdLineParameter< double > Aperture( "aperture" , 0. );
CmdLineParameter< double > Focus( "focus" , 0. );

CmdLineReadable* params[] =
{
	&InputRayFile , &WindowWidth , &WindowHeight , &Complexity , &ParameterType , &InterpolantType ,
	&CPU , &Benchmark , &Output , &RenderTime , &Depth , &Samples , &ShadowSamples , &Aperture , &Focus ,
	NULL
};

void ShowUsage( const string &ex )
{
	cout << "Usage " << ex << ":" << endl;
	cout << "\t --" << InputRayFile.name << " <input ray File>" << endl;
	cout << "\t[--" << ParameterType.name << " <matrix representation>=" << ParameterType.value << "]" << endl;
	for( int i=0 ; i<RotationParameters::COUNT ; i++ ) cout << "\t\t" << (i+1) << "] " << RotationParameters::Names[i] << endl;
	cout << "\t[--" << InterpolantType.name << " <interpolation type>=" << InterpolantType.value << "]" << endl;
	for( int i=0 ; i<Interpolation::COUNT ; i++ ) cout << "\t\t" << (i+1) << "] " << Interpolation::Names[i] << endl;
	cout << "\t[--" << WindowWidth.name << " <window width>=" << WindowWidth.value << "]" << endl;
	cout << "\t[--" << WindowHeight.name << " <window height>=" << WindowHeight.value << "]" << endl;
	cout << "\t[--" << Complexity.name << " <tessellation complexity>=" << Complexity.value << "]" << endl;
	cout << "\t[--cpu] (default: GPU, press G to switch)" << endl;
	cout << "\t[--benchmark <viewer frames at fixed 1/60 s animation steps>]" << endl;
	cout << "\t[--out <frame.bmp|frame.jpg> --time <seconds>=0]" << endl;
	cout << "\t[--depth <bounces>=2] [--aa <samples per pixel>=1] [--lightSamples <shadow samples>=1]" << endl;
	cout << "\t[--aperture <lens radius>=0] [--focus <distance>=scene center]" << endl;
}

int main( int argc , char *argv[] )
{
	CmdLineParse( argc-1 , argv+1 , params );
	if( !InputRayFile.set ){ ShowUsage( argv[0] ) ; return EXIT_FAILURE; }
	if( Benchmark.value<0 || ( Benchmark.set && Output.set ) ||
	    WindowWidth.value<1 || WindowHeight.value<1 || Depth.value<0 || Samples.value<1 ||
	    ShadowSamples.value<1 || Aperture.value<0 || Focus.value<0 || RenderTime.value<0 )
	{
		ShowUsage( argv[0] );
		return EXIT_FAILURE;
	}

	Scene::BaseDir = GetFileDirectory( InputRayFile.value );
	Scene scene;
	try
	{
		ShapeList::ShapeFactories[ Box               ::Directive() ] = new DerivedFactory< Shape , Box >();
		ShapeList::ShapeFactories[ Cone              ::Directive() ] = new DerivedFactory< Shape , Cone >();
		ShapeList::ShapeFactories[ Cylinder          ::Directive() ] = new DerivedFactory< Shape , Cylinder >();
		ShapeList::ShapeFactories[ Sphere            ::Directive() ] = new DerivedFactory< Shape , Sphere >();
		ShapeList::ShapeFactories[ Torus             ::Directive() ] = new DerivedFactory< Shape , Torus >();
		ShapeList::ShapeFactories[ Triangle          ::Directive() ] = new DerivedFactory< Shape , Triangle >();
		ShapeList::ShapeFactories[ FileInstance      ::Directive() ] = new DerivedFactory< Shape , FileInstance >();
		ShapeList::ShapeFactories[ ShapeList         ::Directive() ] = new DerivedFactory< Shape , ShapeList >();
		ShapeList::ShapeFactories[ TriangleList      ::Directive() ] = new DerivedFactory< Shape , TriangleList >();
		ShapeList::ShapeFactories[ StaticAffineShape ::Directive() ] = new DerivedFactory< Shape , StaticAffineShape >();
		ShapeList::ShapeFactories[ DynamicAffineShape::Directive() ] = new DerivedFactory< Shape , DynamicAffineShape >();

		GlobalSceneData::LightFactories[ DirectionalLight::Directive() ] = new DerivedFactory< Light , DirectionalLight >();
		GlobalSceneData::LightFactories[ PointLight      ::Directive() ] = new DerivedFactory< Light , PointLight >();
		GlobalSceneData::LightFactories[ SpotLight       ::Directive() ] = new DerivedFactory< Light , SpotLight >();
		GlobalSceneData::LightFactories[ SphereLight     ::Directive() ] = new DerivedFactory< Light , SphereLight >();

		Shape::OpenGLTessellationComplexity = Complexity.value;
		Window::interpolationType = InterpolantType.value-1;
		Window::parametrizationType = ParameterType.value-1;
		Window::useGPU = !CPU.set && Depth.value<=8;
		if( !CPU.set && Depth.value>8 ) cerr << "Depth above 8: using CPU ray tracing." << endl;
		Window::benchmarkFrames = Benchmark.value;
		Window::traceDepth = Depth.value;
		Window::shadowSamples = ShadowSamples.value;
		if( Output.set ) Window::outputFile = Output.value;
		Window::renderTime = RenderTime.value;
		Scene::traceOptions = { (unsigned int)Samples.value , 1u , Aperture.value , Focus.value };

		ifstream istream;
		istream.open( InputRayFile.value );
		if( !istream ) THROW( "Failed to open file for reading: " , InputRayFile.value );
		istream >> scene;
		Window::View( scene , WindowWidth.value , WindowHeight.value );
	}
	catch( const exception& e )
	{
		cerr << e.what() << endl;
		return EXIT_FAILURE;
	};

	for( auto iter=ShapeList::ShapeFactories.begin() ; iter!=ShapeList::ShapeFactories.end() ; iter++ ) delete iter->second;
	for( auto iter=GlobalSceneData::LightFactories.begin() ; iter!=GlobalSceneData::LightFactories.end() ; iter++ ) delete iter->second;

	return EXIT_SUCCESS;
}