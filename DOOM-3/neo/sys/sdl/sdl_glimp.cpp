/*
** sdl_glimp.cpp -- SDL port (macOS and Linux): GLimp_* over SDL2, replacing
** id's sys/linux/glimp.cpp (GLX, XF86VidMode) and sys/osx/macosx_glimp.mm
** (CGL).  NOT part of id's release.  GPL v3 or later, like the Doom 3 source.
**
** - an OpenGL 2.1 compatibility context (the renderer uses the fixed function
**   pipeline and the ARB vertex/fragment program extensions), 24 bit depth,
**   8 bit stencil, RGBA8, like GLX_Init
** - a fullscreen request is a real mode change (SDL_WINDOW_FULLSCREEN, like the
**   XF86VidMode switch); if the display has no exact match the size SDL gives is
**   used, like GLX_Init's best fit
** - hardware gamma with SDL_SetWindowGammaRamp (XF86VidModeSetGammaRamp)
** - no SMP back end (GLimp_SpawnRenderThread returns false, as on Linux)
** - Sys_GetVideoRam: sys_videoRam, else GL_NVX_gpu_memory_info /
**   GL_ATI_meminfo, else 512 MB (id's Linux guess fell back to 64 MB)
**
** Automation (not vanilla): +set vid_hidden 1 creates the window hidden; the
** agent hooks (agent_ref.cpp) run right before every buffer swap.
*/

#include "../../idlib/precompiled.h"
#include "../../renderer/tr_local.h"
#include "sdl_local.h"
#include "agent_ref.h"

#include <SDL.h>

idCVar sys_videoRam( "sys_videoRam", "0", CVAR_SYSTEM | CVAR_ARCHIVE | CVAR_INTEGER, "Texture memory on the video card (in megabytes) - 0: autodetect", 0, 512 );
idCVar vid_hidden( "vid_hidden", "0", CVAR_SYSTEM | CVAR_BOOL | CVAR_INIT, "SDL port: create the window hidden (automation; rendering and captures still work)" );

SDL_Window			*sdl_window = NULL;
static SDL_GLContext sdl_context = NULL;

static bool			gammaSaved = false;
static Uint16		savedGamma[3][256];

bool GLimp_WindowActive( void ) {
	return sdl_window && ( SDL_GetWindowFlags( sdl_window ) & SDL_WINDOW_INPUT_FOCUS );
}

void GLimp_WakeBackEnd( void *a ) {
	common->DPrintf( "GLimp_WakeBackEnd stub\n" );
}

void GLimp_EnableLogging( bool log ) {
	static bool logging;
	if ( log != logging ) {
		common->DPrintf( "GLimp_EnableLogging - disabled at compile time (ID_GL_HARDLINK)\n" );
		logging = log;
	}
}

void GLimp_FrontEndSleep() {
	common->DPrintf( "GLimp_FrontEndSleep stub\n" );
}

void *GLimp_BackEndSleep() {
	common->DPrintf( "GLimp_BackEndSleep stub\n" );
	return 0;
}

bool GLimp_SpawnRenderThread( void (*a) () ) {
	common->DPrintf( "GLimp_SpawnRenderThread stub\n" );
	return false;
}

void GLimp_ActivateContext() {
	if ( sdl_window && sdl_context ) {
		SDL_GL_MakeCurrent( sdl_window, sdl_context );
	}
}

void GLimp_DeactivateContext() {
	if ( sdl_window ) {
		SDL_GL_MakeCurrent( sdl_window, NULL );
	}
}

/*
=================
GLimp_SetGamma

the renderer builds 256 entry ramps from r_gamma and r_brightness
=================
*/
void GLimp_SetGamma( unsigned short red[256], unsigned short green[256], unsigned short blue[256] ) {
	if ( !sdl_window || vid_hidden.GetBool() ) {
		return;		// a hidden window must not change the display's gamma
	}
	if ( !gammaSaved ) {
		gammaSaved = SDL_GetWindowGammaRamp( sdl_window, savedGamma[0], savedGamma[1], savedGamma[2] ) == 0;
	}
	if ( SDL_SetWindowGammaRamp( sdl_window, red, green, blue ) != 0 ) {
		common->DPrintf( "SDL_SetWindowGammaRamp failed: %s\n", SDL_GetError() );
	}
}

void GLimp_Shutdown() {
	if ( sdl_window ) {
		Sys_GrabMouseCursor( false );
		if ( gammaSaved ) {
			SDL_SetWindowGammaRamp( sdl_window, savedGamma[0], savedGamma[1], savedGamma[2] );
			gammaSaved = false;
		}
		if ( sdl_context ) {
			SDL_GL_MakeCurrent( sdl_window, NULL );
			SDL_GL_DeleteContext( sdl_context );
			sdl_context = NULL;
		}
		SDL_DestroyWindow( sdl_window );
		sdl_window = NULL;
	}
	SDL_QuitSubSystem( SDL_INIT_VIDEO );
}

void GLimp_SwapBuffers() {
	double t0;

	if ( !sdl_window ) {
		return;
	}
	AgentRef_FrameEnd();		// agent captures and counters (agent_ref.cpp)
	t0 = Agent_Now();
	SDL_GL_SwapWindow( sdl_window );
	AgentRef_SwapDone( ( Agent_Now() - t0 ) * 1000.0 );

	if ( r_swapInterval.IsModified() ) {
		r_swapInterval.ClearModified();
		SDL_GL_SetSwapInterval( r_swapInterval.GetInteger() );
	}
}

/*
===================
GLimp_ToggleFullscreen

Cmd/Alt+Enter (sdl_input.cpp): like changing r_fullscreen in the menu
===================
*/
void GLimp_ToggleFullscreen( void ) {
	cvarSystem->SetCVarBool( "r_fullscreen", !cvarSystem->GetCVarBool( "r_fullscreen" ) );
	cmdSystem->BufferCommandText( CMD_EXEC_APPEND, "vid_restart\n" );
}

/*
===================
GLimp_Init

This is the platform specific OpenGL initialization function.  It
is responsible for loading OpenGL, initializing it,
creating a window of the appropriate size, doing
fullscreen manipulations, etc.  Its overall responsibility is
to make sure that a functional OpenGL subsystem is operating
when it returns to the ref.

If there is any failure, the renderer will revert back to safe
parameters and try again.
===================
*/
bool GLimp_Init( glimpParms_t a ) {
	int			colorbits, depthbits, stencilbits, i;
	Uint32		flags;
	const char	*glstring;

	if ( cvarSystem->GetCVarInteger( "net_serverDedicated" ) == 1 ) {
		common->DPrintf( "not opening the display: dedicated server\n" );
		return false;
	}

	common->Printf( "Initializing OpenGL display\n" );

	if ( !SDL_WasInit( SDL_INIT_VIDEO ) && SDL_InitSubSystem( SDL_INIT_VIDEO ) != 0 ) {
		common->Printf( "SDL video init failed: %s\n", SDL_GetError() );
		return false;
	}

	flags = SDL_WINDOW_OPENGL;
	if ( vid_hidden.GetBool() ) {
		flags |= SDL_WINDOW_HIDDEN;
	} else if ( a.fullScreen ) {
		flags |= SDL_WINDOW_FULLSCREEN;		// a real mode change, like the XF86VidMode switch
	}

	// the same fallbacks as GLX_Init: 24 -> 16 bit color, 24 -> 16 -> 8 bit depth, stencil off
	colorbits = 24;
	depthbits = 24;
	stencilbits = 8;
	for ( i = 0; i < 16; i++ ) {
		if ( ( i % 4 ) == 0 && i ) {
			switch ( i / 4 ) {
			case 2:
				if ( colorbits == 24 )
					colorbits = 16;
				break;
			case 1:
				if ( depthbits == 24 )
					depthbits = 16;
				else if ( depthbits == 16 )
					depthbits = 8;
			case 3:
				if ( stencilbits == 24 )
					stencilbits = 16;
				else if ( stencilbits == 16 )
					stencilbits = 8;
			}
		}
		int tcolorbits = colorbits;
		int tdepthbits = depthbits;
		int tstencilbits = stencilbits;
		if ( ( i % 4 ) == 3 ) {		// reduce colorbits
			if ( tcolorbits == 24 )
				tcolorbits = 16;
		}
		if ( ( i % 4 ) == 2 ) {		// reduce depthbits
			if ( tdepthbits == 24 )
				tdepthbits = 16;
			else if ( tdepthbits == 16 )
				tdepthbits = 8;
		}
		if ( ( i % 4 ) == 1 ) {		// reduce stencilbits
			if ( tstencilbits == 24 )
				tstencilbits = 16;
			else if ( tstencilbits == 16 )
				tstencilbits = 8;
			else
				tstencilbits = 0;
		}

		SDL_GL_SetAttribute( SDL_GL_CONTEXT_MAJOR_VERSION, 2 );
		SDL_GL_SetAttribute( SDL_GL_CONTEXT_MINOR_VERSION, 1 );
		SDL_GL_SetAttribute( SDL_GL_CONTEXT_PROFILE_MASK, 0 );	// compatibility: fixed function + ARB programs
		SDL_GL_SetAttribute( SDL_GL_RED_SIZE, tcolorbits == 24 ? 8 : 4 );
		SDL_GL_SetAttribute( SDL_GL_GREEN_SIZE, tcolorbits == 24 ? 8 : 4 );
		SDL_GL_SetAttribute( SDL_GL_BLUE_SIZE, tcolorbits == 24 ? 8 : 4 );
		SDL_GL_SetAttribute( SDL_GL_ALPHA_SIZE, tcolorbits == 24 ? 8 : 4 );
		SDL_GL_SetAttribute( SDL_GL_DEPTH_SIZE, tdepthbits );
		SDL_GL_SetAttribute( SDL_GL_STENCIL_SIZE, tstencilbits );
		SDL_GL_SetAttribute( SDL_GL_DOUBLEBUFFER, 1 );
		SDL_GL_SetAttribute( SDL_GL_STEREO, a.stereo ? 1 : 0 );
		SDL_GL_SetAttribute( SDL_GL_MULTISAMPLEBUFFERS, a.multiSamples > 1 ? 1 : 0 );
		SDL_GL_SetAttribute( SDL_GL_MULTISAMPLESAMPLES, a.multiSamples > 1 ? a.multiSamples : 0 );

		sdl_window = SDL_CreateWindow( GAME_NAME, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
									   a.width, a.height, flags );
		if ( !sdl_window ) {
			common->DPrintf( "SDL_CreateWindow %d/%d/%d failed: %s\n", tcolorbits, tdepthbits, tstencilbits, SDL_GetError() );
			continue;
		}
		sdl_context = SDL_GL_CreateContext( sdl_window );
		if ( !sdl_context ) {
			common->DPrintf( "SDL_GL_CreateContext %d/%d/%d failed: %s\n", tcolorbits, tdepthbits, tstencilbits, SDL_GetError() );
			SDL_DestroyWindow( sdl_window );
			sdl_window = NULL;
			continue;
		}
		common->Printf( "Using %d/%d/%d Color bits, %d depth, %d stencil display\n",
						tcolorbits == 24 ? 8 : 4, tcolorbits == 24 ? 8 : 4, tcolorbits == 24 ? 8 : 4, tdepthbits, tstencilbits );
		glConfig.colorBits = tcolorbits;
		glConfig.depthBits = tdepthbits;
		glConfig.stencilBits = tstencilbits;
		break;
	}

	if ( !sdl_window ) {
		common->Printf( "Couldn't get a visual\n" );
		return false;
	}

	SDL_GL_MakeCurrent( sdl_window, sdl_context );
	if ( SDL_GL_SetSwapInterval( r_swapInterval.GetInteger() ) != 0 ) {
		common->DPrintf( "SDL_GL_SetSwapInterval failed: %s\n", SDL_GetError() );
	}
	r_swapInterval.ClearModified();

	// the renderer draws into what we really got (no high-DPI scaling is requested)
	int w, h;
	SDL_GL_GetDrawableSize( sdl_window, &w, &h );
	if ( w != glConfig.vidWidth || h != glConfig.vidHeight ) {
		common->Printf( "requested %dx%d, got %dx%d\n", glConfig.vidWidth, glConfig.vidHeight, w, h );
		glConfig.vidWidth = w;
		glConfig.vidHeight = h;
	}

	SDL_DisplayMode dm;
	glConfig.displayFrequency = SDL_GetWindowDisplayMode( sdl_window, &dm ) == 0 ? dm.refresh_rate : 0;

	glstring = (const char *) qglGetString( GL_RENDERER );
	common->Printf( "GL_RENDERER: %s\n", glstring );

	glstring = (const char *) qglGetString( GL_EXTENSIONS );
	common->Printf( "GL_EXTENSIONS: %s\n", glstring );

	glConfig.isFullscreen = a.fullScreen && !vid_hidden.GetBool();
	if ( glConfig.isFullscreen ) {
		Sys_GrabMouseCursor( true );
	}

	return true;
}

/*
===================
GLimp_SetScreenParms
===================
*/
bool GLimp_SetScreenParms( glimpParms_t parms ) {
	return true;
}

/*
===================
GLimp_ExtensionPointer

(id's sys/gllog/gl_extensions.cpp.m4 for Linux used glXGetProcAddressARB)
===================
*/
static void StubFunction( void ) { }

GLExtension_t GLimp_ExtensionPointer( const char *name ) {
	GLExtension_t ret = (GLExtension_t)SDL_GL_GetProcAddress( name );
	if ( !ret ) {
		common->Printf( "SDL_GL_GetProcAddress failed: \"%s\"\n", name );
		return StubFunction;
	}
	return ret;
}

/*
================
Sys_GetVideoRam
returns in megabytes
================
*/
#define GPU_MEMORY_INFO_TOTAL_AVAILABLE_MEMORY_NVX	0x9048
#define TEXTURE_FREE_MEMORY_ATI						0x87FC

int Sys_GetVideoRam( void ) {
	static int run_once = 0;

	if ( run_once ) {
		return run_once;
	}
	if ( sys_videoRam.GetInteger() ) {
		run_once = sys_videoRam.GetInteger();
		return sys_videoRam.GetInteger();
	}
	// SDL port: ask the driver when the renderer is up (id: XNVCtrl, /proc/dri/0/umm)
	if ( sdl_context ) {
		const char *ext = (const char *)qglGetString( GL_EXTENSIONS );
		GLint kb[4] = { 0, 0, 0, 0 };
		if ( ext && strstr( ext, "GL_NVX_gpu_memory_info" ) ) {
			qglGetIntegerv( GPU_MEMORY_INFO_TOTAL_AVAILABLE_MEMORY_NVX, kb );
		} else if ( ext && strstr( ext, "GL_ATI_meminfo" ) ) {
			qglGetIntegerv( TEXTURE_FREE_MEMORY_ATI, kb );
		}
		qglGetError();
		if ( kb[0] > 0 ) {
			run_once = kb[0] / 1024;
			common->Printf( "video ram: %d MB\n", run_once );
			return run_once;
		}
	}
	// any GPU with OpenGL 2.1 today has at least this much (id's Linux guess: 64 MB)
	common->Printf( "video ram not reported, assuming 512 MB ( use +set sys_videoRam to force )\n" );
	run_once = 512;
	return run_once;
}
