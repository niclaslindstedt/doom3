/*
** agent_ref.h -- interface between the three parts of the agent tooling (SDL
** port addition, NOT part of id's DOOM 3).  They include headers that can't be
** mixed in one file:
**   agent.cpp       engine side: commands, delayed command queue, benchmark, JSON
**   agent_ref.cpp   renderer side (renderer/tr_local.h): captures, counters, view
**   agent_game.cpp  game side (game/Game_local.h): setpos/getpos, player state
** GPL v3 or later, like the Doom 3 source.
*/

#ifndef __AGENT_REF_H__
#define __AGENT_REF_H__

#include <stdio.h>

#define AGENT_MAX_RSTATS	48

typedef struct {
	int			count;
	const char	*names[AGENT_MAX_RSTATS];
	double		values[AGENT_MAX_RSTATS];
} agentRStats_t;

typedef struct {
	int				frames;				// frames that reached GLimp_SwapBuffers
	double			beginFrameTime;		// seconds: renderSystem->BeginFrame of the last frame
	double			endFrameTime;		// renderSystem->EndFrame (front end done, back end starts)
	double			swapTime;			// right before the swap
	double			swapMs;				// SDL_GL_SwapWindow
	bool			frame3d;			// the last frame drew a 3D view (R_RenderView ran)
	agentRStats_t	stats;				// counters of the last frame (AgentRef_SetStats only)
	// the last primary 3D view (tr.primaryView / tr.primaryRenderView)
	bool			haveView;
	float			vieworg[3];
	float			viewaxis[3][3];
	float			fov[2];
	int				viewport[4];		// x y width height (virtual 640x480 screen)
	int				viewArea;			// viewDef_t::areaNum, -1 outside the map
	int				vidWidth, vidHeight;
	char			glRenderer[256];
	char			glVersion[128];
	char			glVendor[128];
} agentRefState_t;

extern agentRefState_t	agentRef;

double	Agent_Now( void );					// seconds, monotonic

// agent_ref.cpp
void	AgentRef_Init( void );				// installs the renderSystem wrapper
void	AgentRef_FrameEnd( void );			// GLimp_SwapBuffers, before the swap
void	AgentRef_SwapDone( double ms );
void	AgentRef_RequestCapture( const char *path );
bool	AgentRef_CapturePending( void );
void	AgentRef_CancelCapture( void );
void	AgentRef_SetStats( bool on );

// agent_game.cpp
bool	AgentGame_HavePlayer( void );
bool	AgentGame_SetPos( const float origin[3], const float angles[3], bool setAngles );
bool	AgentGame_GetPos( float origin[3], float angles[3] );
bool	AgentGame_SelectWeapon( int slot );
bool	AgentGame_InCinematic( void );
void	AgentGame_SkipCinematic( void );
void	AgentGame_WriteState( FILE *f );	// "key": value lines of the "state" object

#endif
