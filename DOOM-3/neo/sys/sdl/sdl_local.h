/*
** sdl_local.h -- shared declarations of the SDL port (sys/sdl/).  NOT part of
** id's DOOM 3 release.  GPL v3 or later, like the rest of the Doom 3 source.
*/

#ifndef __SDL_LOCAL_H__
#define __SDL_LOCAL_H__

struct SDL_Window;

// sdl_glimp.cpp
extern SDL_Window *	sdl_window;
bool				GLimp_WindowActive( void );		// has input focus
void				GLimp_ToggleFullscreen( void );

// sdl_input.cpp
void				Sys_SDL_PumpEvents( void );

// agent.cpp (automation commands; sys_sdl.cpp calls these)
void				Agent_Init( void );
void				Agent_Frame( void );

#endif
