/*
===========================================================================

Doom 3 GPL Source Code
Copyright (C) 1999-2011 id Software LLC, a ZeniMax Media company.

This file is part of the Doom 3 GPL Source Code ("Doom 3 Source Code").

Doom 3 Source Code is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

Doom 3 Source Code is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Doom 3 Source Code.  If not, see <http://www.gnu.org/licenses/>.

In addition, the Doom 3 Source Code is also subject to certain additional terms. You should have received a copy of these additional terms immediately following the terms and conditions of the GNU General Public License which accompanied the Doom 3 Source Code.  If not, please request a copy in writing from id Software at the address below.

If you have questions concerning this license or the applicable additional terms, you may contact in writing id Software LLC, c/o ZeniMax Media Inc., Suite 120, Rockville, Maryland 20850 USA.

===========================================================================
*/

/*
** sys_sdl.cpp -- SDL port (macOS and Linux): main() and the system services of
** id's sys/linux/main.cpp, which this file is adapted from.  id's posix layer
** (sys/posix/*) is used as is: event queue, tty console, files, networking,
** threads, signals.  NOT part of id's release.
**
** Differences from sys/linux/main.cpp:
**   - the base path is the executable's directory (_NSGetExecutablePath or
**     /proc/self/exe), and so is the save path: configs, savegames and
**     screenshots go to ./base, not ~/.doom3 (as the quake ports do)
**   - Sys_GetClockTicks / Sys_ClockTicksPerSecond: a monotonic clock in units
**     of the CPU clock (id read rdtsc, which is x86 only); the CPU frequency is
**     what idCommonLocal::SetMachineSpec uses to pick the quality preset
**   - no x86 assembly, no mcheck
**   - stdout is line buffered, also when it is a pipe
**   - Agent_Init / Agent_Frame (sys/sdl/agent.cpp) around common->Frame
*/

#include "../../idlib/precompiled.h"
#include "../posix/posix_public.h"
#include "../sys_local.h"
#include "sdl_local.h"

#include <pthread.h>
#include <errno.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <fcntl.h>
#include <time.h>

#if defined( __APPLE__ )
#include <mach-o/dyld.h>
#include <sys/sysctl.h>
#endif

#include <SDL.h>

static idStr	basepath;
static idStr	savepath;

/*
===========
Sys_InitScanTable
===========
*/
void Sys_InitScanTable( void ) {
	common->DPrintf( "TODO: Sys_InitScanTable\n" );
}

/*
=================
Sys_AsyncThread
=================
*/
void Sys_AsyncThread( void ) {
	int now;
	int next;
	int	want_sleep;

	// multi tick compensate for poor schedulers (Linux 2.4)
	int ticked, to_ticked;
	now = Sys_Milliseconds();
	ticked = now >> 4;
	while (1) {
		// sleep
		now = Sys_Milliseconds();
		next = ( now & 0xFFFFFFF0 ) + 0x10;
		want_sleep = ( next-now-1 ) * 1000;
		if ( want_sleep > 0 ) {
			usleep( want_sleep ); // sleep 1ms less than true target
		}

		// compensate if we slept too long
		now = Sys_Milliseconds();
		to_ticked = now >> 4;

		while ( ticked < to_ticked ) {
			common->Async();
			ticked++;
			Sys_TriggerEvent( TRIGGER_EVENT_ONE );
		}
		// thread exit
		pthread_testcancel();
	}
}

/*
==============
Sys_EXEPath
==============
*/
const char *Sys_EXEPath( void ) {
	static char	buf[ 1024 ];

	buf[ 0 ] = '\0';
#if defined( __APPLE__ )
	char		path[ 1024 ];
	uint32_t	size = sizeof( path );
	if ( _NSGetExecutablePath( path, &size ) == 0 && realpath( path, buf ) ) {
		return buf;
	}
	buf[ 0 ] = '\0';
#else
	int len = readlink( "/proc/self/exe", buf, sizeof( buf ) - 1 );
	if ( len == -1 ) {
		Sys_Printf( "couldn't stat exe path link /proc/self/exe\n" );
		len = 0;
	}
	buf[ len ] = '\0';
#endif
	return buf;
}

/*
==============
Sys_DefaultSavePath

SDL port: the install directory (id's Linux build: ~/.doom3)
==============
*/
const char *Sys_DefaultSavePath( void ) {
	savepath = Sys_DefaultBasePath();
	return savepath.c_str();
}

/*
================
Sys_DefaultBasePath

Get the default base path
- binary image path
- current directory
- hardcoded
Try to be intelligent: if there is no BASE_GAMEDIR, try the next path
================
*/
const char *Sys_DefaultBasePath( void ) {
	struct stat st;
	idStr testbase;
	basepath = Sys_EXEPath();
	if ( basepath.Length() ) {
		basepath.StripFilename();
		testbase = basepath; testbase += "/"; testbase += BASE_GAMEDIR;
		if ( stat( testbase.c_str(), &st ) != -1 && S_ISDIR( st.st_mode ) ) {
			return basepath.c_str();
		} else {
			common->Printf( "no '%s' directory in exe path %s, skipping\n", BASE_GAMEDIR, basepath.c_str() );
		}
	}
	if ( basepath != Posix_Cwd() ) {
		basepath = Posix_Cwd();
		testbase = basepath; testbase += "/"; testbase += BASE_GAMEDIR;
		if ( stat( testbase.c_str(), &st ) != -1 && S_ISDIR( st.st_mode ) ) {
			return basepath.c_str();
		} else {
			common->Printf("no '%s' directory in cwd path %s, skipping\n", BASE_GAMEDIR, basepath.c_str());
		}
	}
	common->Printf( "WARNING: using hardcoded default base path\n" );
	return LINUX_DEFAULT_PATH;
}

/*
===============
Sys_GetConsoleKey
===============
*/
unsigned char Sys_GetConsoleKey( bool shifted ) {
	return shifted ? '~' : '`';
}

/*
===============
Sys_Shutdown
===============
*/
void Sys_Shutdown( void ) {
	basepath.Clear();
	savepath.Clear();
	Posix_Shutdown();
}

/*
===============
Sys_GetProcessorId
===============
*/
cpuid_t Sys_GetProcessorId( void ) {
	return CPUID_GENERIC;
}

/*
===============
Sys_GetProcessorString
===============
*/
const char *Sys_GetProcessorString( void ) {
	return "generic";
}

/*
===============
Sys_FPU_EnableExceptions
===============
*/
void Sys_FPU_EnableExceptions( int exceptions ) {
}

/*
===============
Sys_FPE_handler
===============
*/
void Sys_FPE_handler( int signum, siginfo_t *info, void *context ) {
	assert( signum == SIGFPE );
	Sys_Printf( "FPE\n" );
}

/*
===============
Sys_CPUFrequency

SDL port: the nominal CPU clock in Hz, 0 if unknown
===============
*/
static double Sys_CPUFrequency( void ) {
#if defined( __APPLE__ )
	uint64_t	hz = 0;
	size_t		len = sizeof( hz );
	if ( sysctlbyname( "hw.cpufrequency_max", &hz, &len, NULL, 0 ) == 0 && hz ) {
		return (double)hz;
	}
	len = sizeof( hz );
	if ( sysctlbyname( "hw.cpufrequency", &hz, &len, NULL, 0 ) == 0 && hz ) {
		return (double)hz;
	}
	return 0;	// Apple Silicon does not report it
#else
	// id's way: "cpu MHz" in /proc/cpuinfo (x86), then cpufreq (ARM)
	char	buf[ 4096 ];
	double	mhz = 0;
	FILE	*f = fopen( "/proc/cpuinfo", "r" );
	if ( f ) {
		while ( fgets( buf, sizeof( buf ), f ) ) {
			if ( !idStr::Cmpn( buf, "cpu MHz", 7 ) && strchr( buf, ':' ) ) {
				mhz = atof( strchr( buf, ':' ) + 1 );
				break;
			}
		}
		fclose( f );
	}
	if ( mhz > 0 ) {
		return mhz * 1000000.0;
	}
	f = fopen( "/sys/devices/system/cpu/cpu0/cpufreq/cpuinfo_max_freq", "r" );
	if ( f ) {
		double khz = 0;
		if ( fscanf( f, "%lf", &khz ) != 1 ) {
			khz = 0;
		}
		fclose( f );
		return khz * 1000.0;
	}
	return 0;
#endif
}

/*
===============
Sys_ClockTicksPerSecond

SDL port: the CPU frequency (Linux: /proc/cpuinfo, like id's code), 3 GHz
when the system does not report it (Apple Silicon, most ARM boards)
===============
*/
double Sys_ClockTicksPerSecond( void ) {
	static bool		init = false;
	static double	ret;

	if ( init ) {
		return ret;
	}
	ret = Sys_CPUFrequency();
	if ( ret <= 0 ) {
		ret = 3000000000.0;
		common->Printf( "CPU frequency not reported, assuming %g MHz\n", ret / 1000000.0 );
	} else {
		common->Printf( "CPU frequency: %g MHz\n", ret / 1000000.0 );
	}
	init = true;
	return ret;
}

/*
===============
Sys_GetClockTicks

SDL port: a monotonic clock in Sys_ClockTicksPerSecond units (id: rdtsc)
===============
*/
double Sys_GetClockTicks( void ) {
	static double scale = 0;
	if ( scale == 0 ) {
		scale = Sys_ClockTicksPerSecond() / (double)SDL_GetPerformanceFrequency();
	}
	return (double)SDL_GetPerformanceCounter() * scale;
}

/*
================
Sys_GetSystemRam
returns in megabytes
================
*/
int Sys_GetSystemRam( void ) {
	long	count, page_size;
	int		mb;

	count = sysconf( _SC_PHYS_PAGES );
	if ( count == -1 ) {
		common->Printf( "GetSystemRam: sysconf _SC_PHYS_PAGES failed\n" );
		return 512;
	}
	page_size = sysconf( _SC_PAGE_SIZE );
	if ( page_size == -1 ) {
		common->Printf( "GetSystemRam: sysconf _SC_PAGE_SIZE failed\n" );
		return 512;
	}
	mb= (int)( (double)count * (double)page_size / ( 1024 * 1024 ) );
	// round to the nearest 16Mb
	mb = ( mb + 8 ) & ~15;
	return mb;
}

/*
==================
Sys_DoStartProcess
if we don't fork, this function never returns
the no-fork lets you keep the terminal when you're about to spawn an installer

if the command contains spaces, system() is used. Otherwise the more straightforward execl ( system() blows though )
==================
*/
void Sys_DoStartProcess( const char *exeName, bool dofork ) {
	bool use_system = false;
	if ( strchr( exeName, ' ' ) ) {
		use_system = true;
	} else {
		// set exec rights when it's about a single file to execute
		struct stat buf;
		if ( stat( exeName, &buf ) == -1 ) {
			printf( "stat %s failed: %s\n", exeName, strerror( errno ) );
		} else {
			if ( chmod( exeName, buf.st_mode | S_IXUSR ) == -1 ) {
				printf( "cmod +x %s failed: %s\n", exeName, strerror( errno ) );
			}
		}
	}
	if ( dofork ) {
		switch ( fork() ) {
		case -1:
			// main thread
			break;
		case 0:
			if ( use_system ) {
				printf( "system %s\n", exeName );
				if ( system( exeName ) == -1 ) {
					printf( "system failed: %s\n", strerror( errno ) );
				}
				_exit( 0 );
			} else {
				printf( "execl %s\n", exeName );
				execl( exeName, exeName, NULL );
				printf( "execl failed: %s\n", strerror( errno ) );
				_exit( -1 );
			}
			break;
		}
	} else {
		if ( use_system ) {
			printf( "system %s\n", exeName );
			if ( system( exeName ) == -1 ) {
				printf( "system failed: %s\n", strerror( errno ) );
			}
			sleep( 1 );	// on some systems I've seen that starting the new process and exiting this one should not be too close
		} else {
			printf( "execl %s\n", exeName );
			execl( exeName, exeName, NULL );
			printf( "execl failed: %s\n", strerror( errno ) );
		}
		// terminate
		_exit( 0 );
	}
}

/*
=================
Sys_OpenURL

SDL port: SDL_OpenURL (id's Linux build ran an openurl.sh script)
=================
*/
void idSysLocal::OpenURL( const char *url, bool quit ) {
	static bool	quit_spamguard = false;

	if ( quit_spamguard ) {
		common->DPrintf( "Sys_OpenURL: already in a doexit sequence, ignoring %s\n", url );
		return;
	}

	common->Printf( "Open URL: %s\n", url );
#if SDL_VERSION_ATLEAST( 2, 0, 14 )
	if ( SDL_OpenURL( url ) != 0 ) {
		common->Printf( "OpenURL '%s' failed: %s\n", url, SDL_GetError() );
	}
#endif
	if ( quit ) {
		quit_spamguard = true;
		cmdSystem->BufferCommandText( CMD_EXEC_APPEND, "quit\n" );
	}
}

/*
 ==================
 Sys_DoPreferences
 ==================
 */
void Sys_DoPreferences( void ) { }

/*
================
Sys_FPU_SetDAZ
================
*/
void Sys_FPU_SetDAZ( bool enable ) {
}

/*
================
Sys_FPU_SetFTZ
================
*/
void Sys_FPU_SetFTZ( bool enable ) {
}

/*
================
Sys_ShowWindow / Sys_IsWindowVisible (only used by the Windows editors)
================
*/
void Sys_ShowWindow( bool show ) {
}

bool Sys_IsWindowVisible( void ) {
	return true;
}

/*
===============
main
===============
*/
int main( int argc, const char **argv ) {
	// line buffered output, also into a pipe (scripts read the log while the game runs)
	setvbuf( stdout, NULL, _IOLBF, 0 );

	// SDL is initialized here, the subsystems later (sdl_glimp.cpp, sdl_snd.cpp)
	if ( SDL_Init( 0 ) != 0 ) {
		printf( "SDL_Init failed: %s\n", SDL_GetError() );
		return 1;
	}

	Posix_EarlyInit( );

	if ( argc > 1 ) {
		common->Init( argc-1, &argv[1], NULL );
	} else {
		common->Init( 0, NULL, NULL );
	}

	Posix_LateInit( );

	// the startup commands (+map ...) are executed by the first common->Frame
	Agent_Init();

	while (1) {
		common->Frame();
		Agent_Frame();
	}
}
