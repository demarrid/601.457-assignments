#include <fstream>
#include "window.h"
#include "gpuTracer.h"

using namespace std;
using namespace Ray;
using namespace Util;
using namespace Image;

////////////
// Window //
////////////
const char   Window::KEY_ESCAPE = '\033';

Scene*       Window::scene = NULL;

Mouse        Window::mouse;

int          Window::interpolationType = Interpolation::NEAREST;

int          Window::parametrizationType = RotationParameters::TRIVIAL;

bool         Window::isVisible;

int          Window::frameCount;

Util::Timer  Window::timer;

double       Window::radius;

double       Window::frameRate;

Util::Timer  Window::frameCountTimer;

Point3D      Window::center;

int          Window::_width;

int          Window::_height;

bool Window::TraceGPU( int depth , double cutoff , unsigned int lightSamples , Image32 *output )
{
	static GpuTracer tracer;
	static bool failed = false;
	if( !useGPU || failed ) return false;
	try
	{
		return tracer.render( *scene , scene->_globalData , _width , _height , depth , cutoff , lightSamples , output );
	}
	catch( const std::exception &e )
	{
		std::cerr << e.what() << "\nUsing CPU ray tracing instead." << std::endl;
		failed = true;
		useGPU = false;
		return false;
	}
}

Image32 Window::TraceImage( int depth , double cutoff , unsigned int lightSamples )
{
	Image32 image;
	if( TraceGPU( depth , cutoff , lightSamples , &image ) ) return image;
	return scene->rayTrace( _width , _height , depth , cutoff , lightSamples , false , true );
}

int Window::PrintError( int showNoError )
{
	int x , y;
	int e=1;
	switch( glGetError() )
	{
	case GL_NO_ERROR:          e=0                                           ; break;
	case GL_INVALID_ENUM:      std::cout << "Invalid Enum"      << std::endl ; break;
	case GL_INVALID_VALUE:     std::cout << "Invalid Value"     << std::endl ; break;
	case GL_INVALID_OPERATION: std::cout << "Invalid Operation" << std::endl ; break;
	case GL_STACK_OVERFLOW:    std::cout << "Stack Overflow"    << std::endl ; break;
	case GL_STACK_UNDERFLOW:   std::cout << "Stack Underflow"   << std::endl ; break;
	case GL_OUT_OF_MEMORY:     std::cout << "Out of memory"     << std::endl ; break;
	}
	if( !e && showNoError ) std::cout << "No error" << std::endl;
	if( !showNoError && !e ) return 0;

	glGetIntegerv( GL_MATRIX_MODE , &x );
	if( x==GL_MODELVIEW )
	{
		glGetIntegerv( GL_MODELVIEW_STACK_DEPTH , &x );
		glGetIntegerv( GL_MAX_MODELVIEW_STACK_DEPTH , &y );
		std::cout << "Modelview Matrix: " << x << " / " << y << std::endl;
	}
	else if( x==GL_PROJECTION )
	{
		glGetIntegerv( GL_PROJECTION_STACK_DEPTH , &x );
		glGetIntegerv( GL_MAX_PROJECTION_STACK_DEPTH , &y );
		std::cout << "Projection Matrix: " << x << " / " << y << std::endl;
	}
	return e;
}

void Window::WriteLeftString( int x , int y , const std::string &str )
{
	GLint vp[4];
	GLint dt = glIsEnabled( GL_DEPTH_TEST );
	GLint lm = glIsEnabled( GL_LIGHTING );
	GLint mm;

	glGetIntegerv( GL_VIEWPORT , vp );
	glGetIntegerv( GL_MATRIX_MODE , &mm );
	glMatrixMode( GL_MODELVIEW );
	glPushMatrix();
	glLoadIdentity();
	glMatrixMode( GL_PROJECTION );
	glPushMatrix();
	glLoadIdentity();
	glOrtho( 0 , vp[2] , 0 , vp[3] , 0 , 1 );

	glDisable( GL_DEPTH_TEST );
	glDisable( GL_LIGHTING );
	glColor4f( 0.5 , 0.5 , 0.5 , 1 );
	glDisable( GL_TEXTURE_2D );
	glRasterPos2f( x , y );
	for( int i=0 ; i<str.size() ; i++ ) glutBitmapCharacter( GLUT_BITMAP_HELVETICA_18 , str[i] );
	glPopMatrix();
	glMatrixMode( GL_MODELVIEW );
	glPopMatrix();

	if( dt ) glEnable( GL_DEPTH_TEST );
	if( lm ) glEnable( GL_LIGHTING );
	glMatrixMode( mm );
}

void Window::WriteRightString( int x , int y , const std::string &str )
{
	GLint vp[4];
	glGetIntegerv( GL_VIEWPORT , vp );

	WriteLeftString( vp[2]-x-glutBitmapLength( GLUT_BITMAP_HELVETICA_18 , (const unsigned char*)str.c_str() ) , y , str );
}

void Window::SetEvaluators( void )
{
	switch( parametrizationType )
	{
	case RotationParameters::TRIVIAL:
		scene->setKeyFrameEvaluator< TransformationParameter< TrivialRotationParameter > >();
		break;
	case RotationParameters::EULER:
		scene->setKeyFrameEvaluator< TransformationParameter< EulerRotationParameter > >();
		break;
	case RotationParameters::ROTATION:
		scene->setKeyFrameEvaluator< TransformationParameter< MatrixRotationParameter > >();
		break;
	case RotationParameters::SKEW_SYMMETRIC:
		scene->setKeyFrameEvaluator< TransformationParameter< SkewSymmetricRotationParameter > >();
		break;
	case RotationParameters::QUATERNION:
		scene->setKeyFrameEvaluator< TransformationParameter< QuaternionRotationParameter > >();
		break;
	default:
		THROW( "unsupported parametrization type: " , parametrizationType );
	}
}

Image32 Window::TakeSnapshot( void )
{
	Image32 img;

	GLint vp[4];
	glGetIntegerv( GL_VIEWPORT , vp );

	GLfloat* pixels = new GLfloat[vp[2]*vp[3]*3];
	if( !pixels ) return img;
	img.setSize( vp[2] , vp[3] );
	glReadBuffer( GL_FRONT );
	glReadPixels( vp[0] , vp[1] , vp[2] , vp[3] , GL_RGB , GL_FLOAT , pixels );

	for( int i=0 ; i<vp[3] ; i++ ) for( int j=0 ; j<vp[2] ; j++ )
	{
		int idx;
		Pixel32 p;
		idx = 0+j*3+(vp[3]-i-1)*(vp[2])*3 ; p.r = 255*pixels[idx];
		idx = 1+j*3+(vp[3]-i-1)*(vp[2])*3 ; p.g = 255*pixels[idx];
		idx = 2+j*3+(vp[3]-i-1)*(vp[2])*3 ; p.b = 255*pixels[idx];
		img(j,i) = p;
	}
	delete[] pixels;
	return img;
}

void Window::IdleFunction( void )
{
	// Update the parameter values
	if( !benchmarkFrames ) scene->setCurrentTime( renderTime + timer.elapsed() , interpolationType );
	// Just draw the scene again
	if( isVisible || benchmarkFrames ) glutPostRedisplay();
}

void Window::VisibilityFunction( int state )
{
	if     ( state==GLUT_VISIBLE     ) isVisible = true;
	else if( state==GLUT_NOT_VISIBLE ) isVisible = false;
}

//////////////////////////
// Mouse event handlers //
//////////////////////////
void Window::MouseFunction( int button, int state, int x, int y ){ mouse.update( button , state , x , y ); }

void Window::MotionFunction( int x , int y )
{
	Point2D d = mouse.move(x,y);

	if     ( mouse.middleDown || (mouse.leftDown && mouse. ctrlDown ) ) scene->_globalData.camera.rotateUp( center , 0.4*d[0] ) , scene->_globalData.camera.rotateRight( center , 0.4*d[1] );
	else if( mouse.scrollDown || (mouse.leftDown && mouse.shiftDown ) ) scene->_globalData.camera.moveForward( radius/15*d[1] );
	else if( mouse.leftDown ) scene->_globalData.camera.moveRight( -radius/250*d[0] ) , scene->_globalData.camera.moveUp( radius/250*d[1] );

	glutPostRedisplay();
}

void Window::PassiveMotionFunction( int x , int y )
{
	mouse.move(x,y);
	glutPostRedisplay();
}

/////////////////////////////
// Keyboard event handlers //
/////////////////////////////
void Window::KeyboardFunction( unsigned char c , int x , int y )
{
	Image32 img;
	std::string imageName;

	switch( c )
	{
	case KEY_ESCAPE:
		exit( 0 );
		break;		
	case 'g':
	case 'G':
		useGPU = !useGPU;
		frameCount = 0;
		frameCountTimer = Util::Timer();
		glutPostRedisplay();
		break;
	case 'I':
		std::cout << "Image name: ";
		std::cin >> imageName;
		img = TakeSnapshot();
		img.write( imageName );
		std::cout << "Wrote to file: " << imageName << std::endl;
		break;
	case 'p':
		std::cerr << std::endl;
		std::cerr << "Pos: ( " << scene->_globalData.camera.position << " )" << std::endl;
		std::cerr << "Dir: ( " << scene->_globalData.camera.forward  << " )" << std::endl;
		std::cerr << "Up: ( "  << scene->_globalData.camera.up       << " )" << std::endl;
		break;
	}
}

void Window::SpecialFunction( int key , int x , int y )
{
	switch( key )
	{
	case GLUT_KEY_F1:        break;
	case GLUT_KEY_F2:        break;
	case GLUT_KEY_F3:        break;
	case GLUT_KEY_F4:        break;
	case GLUT_KEY_F5:        break;
	case GLUT_KEY_F6:        break;
	case GLUT_KEY_F7:        break;
	case GLUT_KEY_F8:        break;
	case GLUT_KEY_F9:        break;
	case GLUT_KEY_F10:       break;
	case GLUT_KEY_F11:       break;
	case GLUT_KEY_F12:       break;
	case GLUT_KEY_UP:        break;
	case GLUT_KEY_DOWN:      break;
	case GLUT_KEY_LEFT:      break;
	case GLUT_KEY_RIGHT:     break;
	case GLUT_KEY_PAGE_UP:   break;
	case GLUT_KEY_PAGE_DOWN: break;
	case GLUT_KEY_HOME:      break;
	case GLUT_KEY_END:       break;
	case GLUT_KEY_INSERT:    break;
	}
	glutPostRedisplay();
}

/////////////////////////
// Menu event handlers //
/////////////////////////
void Window::DrawModeMenu( int entry )
{
	glPolygonMode( GL_FRONT_AND_BACK , entry );
	glutPostRedisplay();
}

void Window::CullModeMenu( int entry )
{
	if( entry==NO_CULL ) glDisable( GL_CULL_FACE );
	else
	{
		glEnable( GL_CULL_FACE );
		if( entry==CULL_BACK_FACE  ) glCullFace( GL_BACK  );
		if( entry==CULL_FRONT_FACE ) glCullFace( GL_FRONT );
	}
	glutPostRedisplay();
}

void Window::InterpolationTypeMenu( int entry )
{
	interpolationType = entry;
	timer = Util::Timer();
	glutPostRedisplay();
}

void Window::ParametrizationTypeMenu( int entry )
{
	parametrizationType = entry;
	SetEvaluators();
	timer = Util::Timer();
	glutPostRedisplay();
}

void Window::MainMenu( int entry )
{
	if( !entry ) ERROR_OUT( "No entry selected" );
	switch( entry )
	{
	case QUIT: exit(0);
	case RAY_TRACE_VIDEO:
	{
		auto ReadInput = []< typename T >( T & t )
		{
			std::string line;
			std::getline( std::cin , line );
			if( !line.length() ) return false;
			std::stringstream sStream( line );
			if( sStream>>t ) return true;
			else return false;
		};

		string fileHeader;
		string extension = "jpg";
		unsigned int frames;
		double duration;
		int recursionDepth = 5;
		double cutOff = 0.0001;
		unsigned int lightSamples = 100;
		RayTracingStats::Reset();
		cout << "File header: "          ; if( !ReadInput( fileHeader ) ){ WARN( "File header not provided" ) ; return; }
		cout << "File extension [jpg]: " ;      ReadInput( extension );
		cout << "Frames: "               ; if( !ReadInput( frames ) ){ WARN( "Number of frames not provided" ) ; return; }
		cout << "Duration: "             ; if( !ReadInput( duration ) ){ WARN( "Duration not provided" ) ; return; }
		cout << "Recursion depth [5]: "  ;      ReadInput( recursionDepth );
		cout << "Cut off [0.0001]: "     ;      ReadInput( cutOff );
		cout << "Light samples [100]: "  ;      ReadInput( lightSamples );
		for( unsigned int f=0 ; f<frames ; f++ )
		{
			double t = frames==1 ? 0. : static_cast< double >(f)/(frames-1) * duration;
			scene->setCurrentTime( t , interpolationType );
			Image32 img = TraceImage( recursionDepth , cutOff , lightSamples );
			std::string fileName = fileHeader + std::string( "." ) + std::to_string( f ) + std::string( "." ) + extension;
			img.write( fileName );
		}
		break;
	}
	case RAY_TRACE_IMAGE:	{
		string fileName;
		int recursionDepth;
		double cutOff;
		unsigned int lightSamples;
		RayTracingStats::Reset();
		cout << "File name: " ; cin >> fileName;
		cout << "Recursion depth: " ; cin >> recursionDepth;
		cout << "Cut off: " ; cin >> cutOff;
		cout << "Light samples: " ; cin >> lightSamples;
		Image32 img = TraceImage( recursionDepth , cutOff , lightSamples );
		img.write( fileName );
		break;
	}
	case WRITE_SCENE:
	{
		string fileName;
		cout << "File name: " ; cin >> fileName;
		ofstream ostream;
		ostream.open( fileName );
		if( !ostream ) THROW( "Failed to open file for writing: " , fileName );
		ostream << *scene;
		break;
	}
	default:
		WARN( "unrecognized menu option: %d" , entry );
	}
}

void Window::DisplayFunction( void )
{
	if( _width<=0 || _height<=0 ) return;
	static int measured = -1;
	static Util::Timer benchmarkTimer;
	if( benchmarkFrames && measured>=0 )
		scene->setCurrentTime( renderTime + measured/60. , interpolationType );
	{
		static bool firstTime = true;
		if( firstTime )
		{
			scene->updateBoundingBox();
			scene->initOpenGL();
		}
		firstTime = false;
	}

	char temp[500];

	// Clear the color and depth buffers
	glClear( GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT );

	float d = radius + ( scene->_globalData.camera.position - center ).length();

	// Draw the perspective projection (to get good front and back clipping planes, we need to know the rough
	// size of the model)
	glMatrixMode( GL_PROJECTION );
	glLoadIdentity();

	gluPerspective( scene->_globalData.camera.heightAngle * 180./Pi , (double)_width/_height , .1*d , 2*d );
	if( scene->_globalData.shader && scene->_globalData.shader->glslProgram )
	{
		static bool firstTime = true;
		GLdouble projection[16];
		glGetDoublev( GL_PROJECTION_MATRIX , projection );
		scene->_globalData.shader->glslProgram->setUniformMatrix< 4 >( "projection" , projection , firstTime );
		firstTime = false;
	}

	glDisable( GL_LIGHTING );
	glDisable( GL_TEXTURE_2D );
	glDisable( GL_BLEND );
	glDisable( GL_DEPTH_TEST );
	glUseProgram( 0 );
	bool gpu = TraceGPU( traceDepth , 0.05 , shadowSamples , nullptr );
	if( !gpu )
	{
		Image32 traced = scene->rayTrace( _width , _height , traceDepth , 0.05 , shadowSamples , false , false );
		glPixelStorei( GL_UNPACK_ALIGNMENT , 1 );
		glWindowPos2i( 0 , _height );
		glPixelZoom( 1.f , -1.f );
		glDrawPixels( traced.width() , traced.height() , GL_RGBA , GL_UNSIGNED_BYTE , &traced( 0 , 0 ) );
		glPixelZoom( 1.f , 1.f );
	}
	glEnable( GL_DEPTH_TEST );

	// Update the frame rate value on the tenth frame
	frameCount++;
	if( frameCount==10 )
	{
		frameCount = 0;
		frameRate = 10. / frameCountTimer.elapsed();
		frameCountTimer = Util::Timer();
	}
	sprintf( temp , "%s  %.1f fps" , gpu ? "GPU" : "CPU" , frameRate );
	WriteLeftString( 1 , 2 , temp );

	// Write out the mouse position
	sprintf( temp , "( %3d , %3d )" , mouse.endX , mouse.endY );
	WriteRightString( 1 , 2 , temp );

	if( scene->_globalData.shader && scene->_globalData.shader->glslProgram ) scene->_globalData.shader->glslProgram->use();

	// Swap the back and front buffers
	glutSwapBuffers();
	if( benchmarkFrames )
	{
		if( ++measured==0 )
		{
			glFinish();
			benchmarkTimer.reset();
		}
		else if( measured==benchmarkFrames )
		{
			glFinish();
			double seconds = benchmarkTimer.elapsed();
			cout << ( gpu ? "GPU" : "CPU" ) << " " << _width << "x" << _height << ": "
			     << measured << " frames, " << seconds*1000/measured << " ms/frame, "
			     << measured/seconds << " fps" << endl;
			exit( 0 );
		}
	}
}

void Window::ReshapeFunction( int width , int height )
{
	_width = width , _height = height;
	GLint viewPort[4];

	glViewport( 0 , 0 , width , height );
	glGetIntegerv( GL_VIEWPORT , viewPort );
	glutPostRedisplay();
}

void Window::View( Scene &s , int width , int height )
{
	scene = &s;

	SetEvaluators();
	s.setCurrentTime( renderTime , interpolationType );
	s.updateBoundingBox();
	_width = width , _height = height;
	if( !outputFile.empty() && !useGPU )
	{
		TraceImage( traceDepth , 0.0001 , shadowSamples ).write( outputFile );
		return;
	}
	int drawMenu;
	int cullMenu;
	int interpolationTypeMenu;
	int parametrizationTypeMenu;
	timer = Util::Timer();
	BoundingBox3D b = scene->boundingBox();
	center = ( b[0] + b[1] ) / 2;
	radius = ( b[0] - b[1] ).length() / 2;
	frameCountTimer = Util::Timer();

	// Initialize the OpenGL context
	int argc = 1;
	char *argv = new char[ strlen("hello")+1 ];
	strcpy( argv , "hello" );
	glutInit( &argc , &argv );
	delete[] argv;

	glutInitDisplayMode( GLUT_RGBA | GLUT_DOUBLE | GLUT_DEPTH | GLUT_STENCIL);
	if( outputFile.empty() ) glutInitWindowSize( width , height );
	int window = glutCreateWindow( "Assignment 4 - Ray tracing (G: GPU / CPU)" );
	if( glewInit()!=GLEW_OK ) ERROR_OUT( "glewInit failed" );
	if( !outputFile.empty() )
	{
		glutHideWindow();
		TraceImage( traceDepth , 0.0001 , shadowSamples ).write( outputFile );
		glutDestroyWindow( window );
		return;
	}
	glClearColor( 0. , 0. , 0. , 1. );

	// Initialize the event handlers
	glutDisplayFunc      ( DisplayFunction );
	glutReshapeFunc      ( ReshapeFunction );
	glutKeyboardFunc     ( KeyboardFunction );
	glutSpecialFunc      ( SpecialFunction );
	glutMouseFunc        ( MouseFunction );
	glutMotionFunc       ( MotionFunction );
	glutPassiveMotionFunc( PassiveMotionFunction );
	glutVisibilityFunc   ( VisibilityFunction );
	glutIdleFunc         ( IdleFunction );

	// Initialize the menus
	drawMenu = glutCreateMenu( DrawModeMenu );
	glutAddMenuEntry( " Polygons " , GL_FILL );
	glutAddMenuEntry( " Lines " , GL_LINE );
	glutAddMenuEntry( " Points " , GL_POINT );

	cullMenu = glutCreateMenu( CullModeMenu );
	glutAddMenuEntry( " None " , NO_CULL );
	glutAddMenuEntry( " Back " , CULL_BACK_FACE );
	glutAddMenuEntry( " Front " , CULL_FRONT_FACE );

	interpolationTypeMenu = glutCreateMenu( InterpolationTypeMenu );
	for( int i=0 ; i<Interpolation::COUNT ; i++ ) glutAddMenuEntry( Interpolation::Names[i].c_str() , i );

	parametrizationTypeMenu = glutCreateMenu( ParametrizationTypeMenu );
	for( int i=0 ; i<RotationParameters::COUNT ; i++ ) glutAddMenuEntry( RotationParameters::Names[i].c_str() , i );

	glutCreateMenu( MainMenu );
	glutAddSubMenu( " Polygon mode " , drawMenu );
	glutAddSubMenu( " Cull mode " , cullMenu );
	glutAddSubMenu( " Interpolation type " , interpolationTypeMenu );
	glutAddSubMenu( " Rotation parametrization type " , parametrizationTypeMenu );
	glutAddMenuEntry( " Ray-trace image " , RAY_TRACE_IMAGE );
	glutAddMenuEntry( " Ray-trace video " , RAY_TRACE_VIDEO );
	glutAddMenuEntry( " Write scene " , WRITE_SCENE );
	glutAddMenuEntry( " Quit " , QUIT );

	// Attach the drop-down menu to the right button
	glutAttachMenu( GLUT_RIGHT_BUTTON );

	glEnable( GL_DEPTH_TEST );
	glEnable( GL_NORMALIZE );
	glDepthMask( GL_TRUE );
	glDisable( GL_BLEND );
	glPolygonMode( GL_FRONT_AND_BACK , GL_FILL );
	glCullFace( GL_BACK );
	glEnable( GL_CULL_FACE );

	// Fall into the main loop
	glutMainLoop();
}