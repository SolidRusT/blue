// Copyright © 2026 CCP ehf.

#include "StdAfx.h"
#include "Blue.h"
#include "IBluePaths.h"

extern "C" BLUEIMPORT int BlueRunPythonTests( int argc, char** argv )
{
	PyConfig config;
	PyConfig_InitPythonConfig( &config );
	auto status = PyConfig_SetBytesArgv( &config, argc, argv );
	if( !PyStatus_Exception( status ) )
	{
		status = Py_InitializeFromConfig( &config );
	}
	PyConfig_Clear( &config );

	if( PyStatus_Exception( status ) )
	{
		PyConfig_Clear( &config );
		Py_ExitStatusException( status );
	}
	PyConfig_Clear( &config );

	BlueModuleStartup();
	if( !BlueInitializePaths( CcpGetCurrentWorkingDirectory() ) )
	{
		fprintf( stderr, "Failed to initialize Blue paths\n" );
		return 1;
	}
	return Py_RunMain();
}
