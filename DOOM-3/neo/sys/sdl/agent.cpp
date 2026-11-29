/*
** agent.cpp -- automation / debug commands for driving the game from scripts
** (SDL port addition, NOT part of id's DOOM 3).  Same interface as the Quake 1,
** 2 and III ports (../quake, ../quake2, ../quake3) and tools/agentshot.py.
** GPL v3 or later, like the Doom 3 source.
**
** Commands
**   setpos x y z [pitch yaw roll]   move the local player (origin = feet)
**   getpos                          print "setpos ..." for the current position
**   agent_when_ready <cmds>         run <cmds> once in the game (map spawned, 3D view
**                                   drawn, no menu, no console, no cinematic) +
**                                   agent_settle frames
**   agent_sleep <frames> <cmds>     run <cmds> after <frames> rendered frames
**   agent_capture <file.png>        save the next finished frame (PNG; .tga also works)
**   agent_bench <frames> <file>     measure frames, write JSON stats (+ state)
**   agent_info [file]               print / write JSON with the current state
**   agent_pause [0|1]               freeze the world: the vanilla cvar g_stopTime
**                                   (game/Game_local.cpp:RunFrame only runs the player)
**   agent_weapon <slot>             select weapon slot 0-12 (def_weapon<slot> in
**                                   def/player.def), like the _impulse<slot> buttons
**   agent_skipcinematic             end a running in-game cinematic (what ESC does)
**   agent_quit                      exit immediately (no DoomConfig.cfg write)
**   +set agent_skipCinematics 1     end in-game cinematics as soon as they start
**
** Quote multi-command text: agent_sleep 10 "give weapon_shotgun; agent_weapon 2"
**
** Pieces elsewhere (all in sys/sdl/):
**   agent_game.cpp  game half of setpos/getpos/state (game headers)
**   agent_ref.cpp   renderer half: captures, counters, the renderSystem wrapper
**   sys_sdl.cpp     calls Agent_Init after common->Init and Agent_Frame after
**                   every common->Frame
**   sdl_glimp.cpp   calls the agent_ref.cpp hooks around the buffer swap,
**                   +set vid_hidden 1
** No id file is changed for the tooling.
*/

#include "../../idlib/precompiled.h"
#include "../../framework/Session_local.h"
#include "sdl_local.h"
#include "agent_ref.h"

#include <unistd.h>

#define MAX_PENDING		64

typedef struct {
	int		frames;			// frames left; -1 = waiting for "ready"
	int		settle;			// frames counted while ready
	char	text[1024];
} pending_t;

static pending_t	pending[MAX_PENDING];
static int			numpending;

static idCVar		agent_settle( "agent_settle", "10", CVAR_SYSTEM | CVAR_INTEGER, "agent_when_ready: frames to wait once the game is ready" );
static idCVar		agent_skipCinematics( "agent_skipCinematics", "0", CVAR_SYSTEM | CVAR_BOOL, "end in-game cinematics as soon as they start (what ESC does)" );
static int			last_frames;
static int			capture_wait;

typedef struct {
	int		frames_left, frames_total;
	char	path[1024];
	double	last_time;
	double	frame_ms_sum, frame_ms_min, frame_ms_max;
	double	render_ms_sum, render_ms_min, render_ms_max;
	double	backend_ms_sum, present_ms_sum;
	int		samples, frame_samples, frames_3d;
	int		nkeys;
	const char	*keys[AGENT_MAX_RSTATS];
	double	sums[AGENT_MAX_RSTATS];
	double	maxs[AGENT_MAX_RSTATS];
} bench_t;

static bench_t	bench;
static double	frame_render_ms, frame_backend_ms;

/*
=============================================================================
helpers
=============================================================================
*/

// the arguments from <first> on as one string (idCmdArgs has already split
// the quotes off a quoted argument; quotes that came in literally, e.g. from
// a command line argument, are stripped too)
static const char *Agent_ArgsFrom( const idCmdArgs &args, int first ) {
	static char buf[1024];
	idStr::Copynz( buf, args.Args( first, -1, false ), sizeof( buf ) );
	int len = strlen( buf );
	if ( len >= 2 && buf[0] == '"' && buf[len - 1] == '"' ) {
		buf[len - 1] = 0;
		return buf + 1;
	}
	return buf;
}

static void Agent_Queue( int frames, const char *text ) {
	if ( numpending == MAX_PENDING ) {
		common->Printf( "agent: too many pending commands\n" );
		return;
	}
	pending[numpending].frames = frames;
	pending[numpending].settle = 0;
	idStr::Copynz( pending[numpending].text, text, sizeof( pending[0].text ) );
	numpending++;
}

// a map is running and nothing covers the 3D view (menu, console, loading, cinematic)
static bool Agent_Ready( void ) {
	return sessLocal.mapSpawned && !sessLocal.insideExecuteMapChange && !sessLocal.guiActive &&
		   !console->Active() && AgentGame_HavePlayer() && !AgentGame_InCinematic();
}

static void Agent_WriteJSONString( FILE *f, const char *s ) {
	fputc( '"', f );
	for ( ; s && *s; s++ ) {
		unsigned char c = *s;
		if ( c == '"' || c == '\\' ) fprintf( f, "\\%c", c );
		else if ( c == '\n' ) fputs( "\\n", f );
		else if ( c < 32 || c > 126 ) fprintf( f, "\\u%04x", c );
		else fputc( c, f );
	}
	fputc( '"', f );
}

static void Agent_WriteState( FILE *f ) {
	fprintf( f, "  \"state\": {\n" );
	fprintf( f, "    \"game\": \"doom3\",\n" );
	AgentGame_WriteState( f );
	fprintf( f, "    \"menu\": %s,\n", sessLocal.guiActive ? "true" : "false" );
	fprintf( f, "    \"console\": %s,\n", console->Active() ? "true" : "false" );
	fprintf( f, "    \"loading\": %s,\n", sessLocal.insideExecuteMapChange ? "true" : "false" );
	fprintf( f, "    \"resolution\": [%d, %d],\n", agentRef.vidWidth, agentRef.vidHeight );
	if ( agentRef.haveView ) {
		fprintf( f, "    \"view\": {\"origin\": [%.3f, %.3f, %.3f], \"forward\": [%.4f, %.4f, %.4f], "
			"\"fov\": [%.2f, %.2f], \"viewport\": [%d, %d, %d, %d], \"area\": %d},\n",
			agentRef.vieworg[0], agentRef.vieworg[1], agentRef.vieworg[2],
			agentRef.viewaxis[0][0], agentRef.viewaxis[0][1], agentRef.viewaxis[0][2],
			agentRef.fov[0], agentRef.fov[1], agentRef.viewport[0], agentRef.viewport[1],
			agentRef.viewport[2], agentRef.viewport[3], agentRef.viewArea );
	}
	fprintf( f, "    \"g_fov\": %g,\n", cvarSystem->GetCVarFloat( "g_fov" ) );
	fprintf( f, "    \"hud\": %s,\n", cvarSystem->GetCVarBool( "g_showHud" ) ? "true" : "false" );
	fprintf( f, "    \"com_machineSpec\": %d,\n", cvarSystem->GetCVarInteger( "com_machineSpec" ) );
	fprintf( f, "    \"r_renderer\": " );
	Agent_WriteJSONString( f, cvarSystem->GetCVarString( "r_renderer" ) );
	fprintf( f, ",\n    \"gl_renderer\": " );
	Agent_WriteJSONString( f, agentRef.glRenderer );
	fprintf( f, ",\n    \"gl_vendor\": " );
	Agent_WriteJSONString( f, agentRef.glVendor );
	fprintf( f, ",\n    \"gl_version\": " );
	Agent_WriteJSONString( f, agentRef.glVersion );
	fprintf( f, "\n  }" );
}

/*
=============================================================================
commands
=============================================================================
*/

static void Agent_GetPos_f( const idCmdArgs &args ) {
	float origin[3], angles[3];

	if ( !AgentGame_GetPos( origin, angles ) ) {
		common->Printf( "getpos: no local player\n" );
		return;
	}
	common->Printf( "setpos %.1f %.1f %.1f %.1f %.1f %.1f\n",
		origin[0], origin[1], origin[2], angles[0], angles[1], angles[2] );
}

static void Agent_SetPos_f( const idCmdArgs &args ) {
	float	origin[3], angles[3];
	int		i;

	if ( args.Argc() != 4 && args.Argc() != 7 ) {
		common->Printf( "usage: setpos x y z [pitch yaw roll]\n" );
		return;
	}
	for ( i = 0; i < 3; i++ ) {
		origin[i] = atof( args.Argv( 1 + i ) );
		angles[i] = args.Argc() == 7 ? atof( args.Argv( 4 + i ) ) : 0;
	}
	if ( AgentGame_SetPos( origin, angles, args.Argc() == 7 ) ) {
		Agent_GetPos_f( args );
	}
}

static void Agent_WhenReady_f( const idCmdArgs &args ) {
	if ( args.Argc() < 2 ) {
		common->Printf( "usage: agent_when_ready <commands>\n" );
		return;
	}
	Agent_Queue( -1, Agent_ArgsFrom( args, 1 ) );
}

static void Agent_Sleep_f( const idCmdArgs &args ) {
	if ( args.Argc() < 3 ) {
		common->Printf( "usage: agent_sleep <frames> <commands>\n" );
		return;
	}
	Agent_Queue( atoi( args.Argv( 1 ) ), Agent_ArgsFrom( args, 2 ) );
}

static void Agent_Capture_f( const idCmdArgs &args ) {
	if ( args.Argc() < 2 ) {
		common->Printf( "usage: agent_capture <file.png>\n" );
		return;
	}
	AgentRef_RequestCapture( Agent_ArgsFrom( args, 1 ) );	// written at the end of the next frame
	capture_wait = 0;
}

static void Agent_Bench_f( const idCmdArgs &args ) {
	if ( args.Argc() < 3 ) {
		common->Printf( "usage: agent_bench <frames> <file.json>\n" );
		return;
	}
	memset( &bench, 0, sizeof( bench ) );
	bench.frames_total = bench.frames_left = atoi( args.Argv( 1 ) );
	if ( bench.frames_total <= 0 ) {
		bench.frames_total = bench.frames_left = 60;
	}
	idStr::Copynz( bench.path, Agent_ArgsFrom( args, 2 ), sizeof( bench.path ) );
	bench.frame_ms_min = bench.render_ms_min = 1e9;
	AgentRef_SetStats( true );
}

static void Agent_Info_f( const idCmdArgs &args ) {
	FILE *f = stdout;

	if ( args.Argc() >= 2 ) {
		f = fopen( Agent_ArgsFrom( args, 1 ), "w" );
		if ( !f ) {
			common->Printf( "agent_info: can't write %s\n", Agent_ArgsFrom( args, 1 ) );
			return;
		}
	}
	fprintf( f, "{\n" );
	Agent_WriteState( f );
	fprintf( f, "\n}\n" );
	if ( f != stdout ) {
		fclose( f );
	} else {
		fflush( stdout );
	}
	Agent_GetPos_f( args );
}

static void Agent_Pause_f( const idCmdArgs &args ) {
	bool on = args.Argc() < 2 ? !cvarSystem->GetCVarBool( "g_stopTime" ) : atoi( args.Argv( 1 ) ) != 0;
	cvarSystem->SetCVarBool( "g_stopTime", on );
}

static void Agent_Weapon_f( const idCmdArgs &args ) {
	if ( args.Argc() != 2 ) {
		common->Printf( "usage: agent_weapon <slot 0-12> (def_weapon<slot> in def/player.def)\n" );
		return;
	}
	AgentGame_SelectWeapon( atoi( args.Argv( 1 ) ) );
}

static void Agent_SkipCinematic_f( const idCmdArgs &args ) {
	AgentGame_SkipCinematic();
}

static void Agent_Quit_f( const idCmdArgs &args ) {
	fflush( stdout );
	fflush( stderr );
	_exit( 0 );		// skip common->Quit: no DoomConfig.cfg write
}

/*
=============================================================================
frame hook (sys_sdl.cpp, after every common->Frame)
=============================================================================
*/

static void Agent_BenchFinish( void ) {
	FILE	*f;
	int		n = bench.samples ? bench.samples : 1;
	int		n3 = bench.frames_3d ? bench.frames_3d : 1;
	int		fn = bench.frame_samples ? bench.frame_samples : 1;
	double	avg_frame = bench.frame_ms_sum / fn;
	double	avg_render = bench.render_ms_sum / n;
	double	avg_backend = bench.backend_ms_sum / n;
	double	avg_present = bench.present_ms_sum / n;
	int		k;

	AgentRef_SetStats( false );

	f = fopen( bench.path, "w" );
	if ( !f ) {
		common->Printf( "agent_bench: can't write %s\n", bench.path );
		return;
	}
	fprintf( f, "{\n" );
	fprintf( f, "  \"bench\": {\n" );
	fprintf( f, "    \"frames\": %d,\n", bench.samples );
	fprintf( f, "    \"frames_3d\": %d,\n", bench.frames_3d );
	fprintf( f, "    \"fps\": %.2f,\n", avg_frame > 0 ? 1000.0 / avg_frame : 0 );
	fprintf( f, "    \"fps_note\": \"the game runs at 60 Hz: idSessionLocal::Frame waits for the next 60 Hz async tic "
		"(com_minTics %d, com_fixedTic %d)%s, so fps is capped near 60; fps_uncapped = 1000/(render_ms+present_ms)\",\n",
		cvarSystem->GetCVarInteger( "com_minTics" ), cvarSystem->GetCVarInteger( "com_fixedTic" ),
		cvarSystem->GetCVarInteger( "r_swapInterval" ) ? " and by vsync (r_swapInterval 1)" : "" );
	fprintf( f, "    \"fps_uncapped\": %.2f,\n", ( avg_render + avg_present ) > 0 ? 1000.0 / ( avg_render + avg_present ) : 0 );
	fprintf( f, "    \"frame_ms\": {\"avg\": %.3f, \"min\": %.3f, \"max\": %.3f},\n", avg_frame,
		bench.frame_ms_min < 1e9 ? bench.frame_ms_min : 0, bench.frame_ms_max );
	fprintf( f, "    \"render_ms\": {\"avg\": %.3f, \"min\": %.3f, \"max\": %.3f, \"note\": \"renderSystem->BeginFrame to the buffer swap: "
		"the game and GUIs building the scene, the renderer front end (RenderScene) and back end (issuing GL commands)\"},\n",
		avg_render, bench.render_ms_min < 1e9 ? bench.render_ms_min : 0, bench.render_ms_max );
	fprintf( f, "    \"backend_ms\": {\"avg\": %.3f, \"note\": \"renderSystem->EndFrame to the buffer swap: the back end executing the "
		"command list (tr_backend.cpp, draw_arb2.cpp)\"},\n", avg_backend );
	fprintf( f, "    \"present_ms\": {\"avg\": %.3f, \"note\": \"SDL_GL_SwapWindow (waits for the GPU)\"},\n", avg_present );
	fprintf( f, "    \"per_frame_avg\": {" );
	for ( k = 0; k < bench.nkeys; k++ ) {
		fprintf( f, "%s\n      \"%s\": %.2f", k ? "," : "", bench.keys[k], bench.sums[k] / n3 );
	}
	fprintf( f, "%s},\n", bench.nkeys ? "\n    " : "" );
	fprintf( f, "    \"per_frame_max\": {" );
	for ( k = 0; k < bench.nkeys; k++ ) {
		fprintf( f, "%s\n      \"%s\": %.2f", k ? "," : "", bench.keys[k], bench.maxs[k] );
	}
	fprintf( f, "%s},\n", bench.nkeys ? "\n    " : "" );
	fprintf( f, "    \"counters_note\": \"the renderer's own counters (what r_showPrimitives, r_showDynamic, r_showCull, "
		"r_showInteractions, r_showDefs, r_showUpdates print: RenderSystem.cpp:R_PerformanceCounters), averaged over frames_3d\",\n" );
	fprintf( f, "    \"com_minTics\": %d,\n", cvarSystem->GetCVarInteger( "com_minTics" ) );
	fprintf( f, "    \"r_swapInterval\": %d\n", cvarSystem->GetCVarInteger( "r_swapInterval" ) );
	fprintf( f, "  },\n" );
	Agent_WriteState( f );
	fprintf( f, "\n}\n" );
	fclose( f );

	common->Printf( "agent_bench: %d frames, %.1f fps (uncapped %.1f), render %.2f ms -> %s\n",
		bench.samples, avg_frame > 0 ? 1000.0 / avg_frame : 0,
		( avg_render + avg_present ) > 0 ? 1000.0 / ( avg_render + avg_present ) : 0,
		avg_render, bench.path );
}

static void Agent_AccumulateRStats( void ) {
	const agentRStats_t	*s = &agentRef.stats;
	int					i, k;

	for ( i = 0; i < s->count; i++ ) {
		for ( k = 0; k < bench.nkeys; k++ ) {
			if ( !strcmp( bench.keys[k], s->names[i] ) ) {
				break;
			}
		}
		if ( k == bench.nkeys ) {
			if ( bench.nkeys == AGENT_MAX_RSTATS ) {
				continue;
			}
			bench.keys[k] = s->names[i];
			bench.nkeys++;
		}
		bench.sums[k] += s->values[i];
		if ( s->values[i] > bench.maxs[k] ) {
			bench.maxs[k] = s->values[i];
		}
	}
}

static void Agent_BenchFrame( void ) {
	double now = agentRef.swapTime;

	if ( bench.last_time > 0 ) {
		double frame_ms = ( now - bench.last_time ) * 1000.0;
		bench.frame_ms_sum += frame_ms;
		if ( frame_ms < bench.frame_ms_min ) bench.frame_ms_min = frame_ms;
		if ( frame_ms > bench.frame_ms_max ) bench.frame_ms_max = frame_ms;
		bench.frame_samples++;
	}
	bench.last_time = now;

	bench.render_ms_sum += frame_render_ms;
	if ( frame_render_ms < bench.render_ms_min ) bench.render_ms_min = frame_render_ms;
	if ( frame_render_ms > bench.render_ms_max ) bench.render_ms_max = frame_render_ms;
	bench.backend_ms_sum += frame_backend_ms;
	bench.present_ms_sum += agentRef.swapMs;
	if ( agentRef.frame3d ) {
		bench.frames_3d++;
		Agent_AccumulateRStats();
	}
	bench.samples++;

	if ( --bench.frames_left == 0 ) {
		Agent_BenchFinish();
	}
}

void Agent_Frame( void ) {
	int i;

	if ( agentRef.frames == last_frames ) {
		return;		// no frame was rendered this time around
	}
	last_frames = agentRef.frames;
	frame_render_ms = agentRef.beginFrameTime > 0 ? ( agentRef.swapTime - agentRef.beginFrameTime ) * 1000.0 : 0;
	frame_backend_ms = agentRef.endFrameTime > 0 ? ( agentRef.swapTime - agentRef.endFrameTime ) * 1000.0 : 0;

	if ( bench.frames_left > 0 ) {
		Agent_BenchFrame();
	}

	if ( AgentRef_CapturePending() && ++capture_wait > 100 ) {
		common->Printf( "agent_capture: the capture was not written (no frame reached the renderer)\n" );
		AgentRef_CancelCapture();
	}

	if ( agent_skipCinematics.GetBool() && AgentGame_InCinematic() ) {
		AgentGame_SkipCinematic();
	}

	// delayed commands
	for ( i = 0; i < numpending; ) {
		pending_t	*p = &pending[i];
		bool		fire = false;

		if ( p->frames < 0 ) {
			if ( Agent_Ready() && agentRef.frame3d ) {
				fire = ( ++p->settle >= agent_settle.GetInteger() );
			}
		} else if ( --p->frames <= 0 ) {
			fire = true;
		}
		if ( fire ) {
			char text[1024];
			idStr::Copynz( text, p->text, sizeof( text ) );
			pending[i] = pending[--numpending];
			cmdSystem->BufferCommandText( CMD_EXEC_APPEND, text );
			cmdSystem->BufferCommandText( CMD_EXEC_APPEND, "\n" );
			continue;
		}
		i++;
	}
}

void Agent_Init( void ) {
	AgentRef_Init();

	cmdSystem->AddCommand( "setpos", Agent_SetPos_f, CMD_FL_SYSTEM, "SDL port: move the local player: setpos x y z [pitch yaw roll]" );
	cmdSystem->AddCommand( "getpos", Agent_GetPos_f, CMD_FL_SYSTEM, "SDL port: print the position as a setpos line" );
	cmdSystem->AddCommand( "agent_when_ready", Agent_WhenReady_f, CMD_FL_SYSTEM, "SDL port: run commands once the game is ready" );
	cmdSystem->AddCommand( "agent_sleep", Agent_Sleep_f, CMD_FL_SYSTEM, "SDL port: run commands after N frames" );
	cmdSystem->AddCommand( "agent_capture", Agent_Capture_f, CMD_FL_SYSTEM, "SDL port: save the next frame as PNG" );
	cmdSystem->AddCommand( "agent_bench", Agent_Bench_f, CMD_FL_SYSTEM, "SDL port: measure N frames into a JSON file" );
	cmdSystem->AddCommand( "agent_info", Agent_Info_f, CMD_FL_SYSTEM, "SDL port: write the state JSON" );
	cmdSystem->AddCommand( "agent_pause", Agent_Pause_f, CMD_FL_SYSTEM, "SDL port: freeze the world (g_stopTime)" );
	cmdSystem->AddCommand( "agent_weapon", Agent_Weapon_f, CMD_FL_SYSTEM, "SDL port: select a weapon slot (what the _impulse buttons do)" );
	cmdSystem->AddCommand( "agent_skipcinematic", Agent_SkipCinematic_f, CMD_FL_SYSTEM, "SDL port: end an in-game cinematic" );
	cmdSystem->AddCommand( "agent_quit", Agent_Quit_f, CMD_FL_SYSTEM, "SDL port: exit immediately" );
}
