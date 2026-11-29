/*
** sdl_input.cpp -- SDL port (macOS and Linux): keyboard and mouse, replacing
** id's sys/linux/input.cpp (X11).  id's sys/posix/posix_input.cpp keeps the
** polled event buffers used by the usercmd generator; this file fills them
** (Posix_AddKeyboardPollEvent / Posix_AddMousePollEvent) and the event queue
** (Posix_QueEvent) the way input.cpp did.  NOT part of id's release.
** GPL v3 or later, like the Doom 3 source.
**
** - keys are mapped by position (SDL scancodes) to the US layout, like id's
**   X keycode table s_scantokey; characters come from SDL text input
** - the key left of "1" always sends '`' (the console key, Sys_GetConsoleKey)
** - the mouse is grabbed in SDL relative mode (id: XGrabPointer + warping);
**   in_nograb 1 never grabs; fullscreen never releases it (as on Linux)
** - Cmd/Alt+Enter toggles fullscreen, Cmd+Q quits (macOS)
** - no joystick (id's Linux build had none)
*/

#include "../../idlib/precompiled.h"
#include "../posix/posix_public.h"
#include "../../renderer/tr_local.h"
#include "sdl_local.h"

#include <SDL.h>

idCVar in_nograb( "in_nograb", "0", CVAR_SYSTEM | CVAR_NOCHEAT, "" );

static bool mouse_active = false;		// grabbed: relative motion goes to the game

/*
=================
IN_Clear_f
=================
*/
void IN_Clear_f( const idCmdArgs &args ) {
	idKeyInput::ClearStates();
}

/*
=================
Sys_InitInput
=================
*/
void Sys_InitInput( void ) {
	common->Printf( "\n------- Input Initialization -------\n" );
	cmdSystem->AddCommand( "in_clear", IN_Clear_f, CMD_FL_SYSTEM, "reset the input keys" );
	SDL_StartTextInput();
	common->Printf( "------------------------------------\n" );
}

/*
=================
Sys_ShutdownInput
=================
*/
void Sys_ShutdownInput( void ) {
	mouse_active = false;
}

/*
===============
Sys_MapCharForKey
===============
*/
unsigned char Sys_MapCharForKey( int key ) {
	return (unsigned char)key;
}

/*
===============
Sys_GrabMouseCursor
===============
*/
void Sys_GrabMouseCursor( bool grabIt ) {
	if ( !sdl_window ) {
		return;
	}
	if ( glConfig.isFullscreen ) {
		if ( !grabIt ) {
			return; // never ungrab while fullscreen
		}
		if ( in_nograb.GetBool() ) {
			common->DPrintf( "forcing in_nograb 0 while running fullscreen\n" );
			in_nograb.SetBool( false );
		}
	}
	if ( in_nograb.GetBool() ) {
		mouse_active = grabIt;
		return;
	}
	if ( grabIt && !GLimp_WindowActive() ) {
		grabIt = false;		// not while another application has the focus
	}
	if ( grabIt != mouse_active ) {
		SDL_SetRelativeMouseMode( grabIt ? SDL_TRUE : SDL_FALSE );
		mouse_active = grabIt;
	}
}

/*
===============
MapKey

SDL scancode -> doom key, the US layout (s_scantokey in id's input.cpp)
===============
*/
static int MapKey( SDL_Scancode sc ) {
	if ( sc >= SDL_SCANCODE_A && sc <= SDL_SCANCODE_Z ) {
		return 'a' + ( sc - SDL_SCANCODE_A );
	}
	if ( sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_9 ) {
		return '1' + ( sc - SDL_SCANCODE_1 );
	}
	if ( sc >= SDL_SCANCODE_F1 && sc <= SDL_SCANCODE_F12 ) {
		return K_F1 + ( sc - SDL_SCANCODE_F1 );
	}
	switch ( sc ) {
	case SDL_SCANCODE_0:			return '0';
	case SDL_SCANCODE_RETURN:		return K_ENTER;
	case SDL_SCANCODE_ESCAPE:		return K_ESCAPE;
	case SDL_SCANCODE_BACKSPACE:	return K_BACKSPACE;
	case SDL_SCANCODE_TAB:			return K_TAB;
	case SDL_SCANCODE_SPACE:		return K_SPACE;
	case SDL_SCANCODE_MINUS:		return '-';
	case SDL_SCANCODE_EQUALS:		return '=';
	case SDL_SCANCODE_LEFTBRACKET:	return '[';
	case SDL_SCANCODE_RIGHTBRACKET:	return ']';
	case SDL_SCANCODE_BACKSLASH:	return '\\';
	case SDL_SCANCODE_NONUSBACKSLASH: return '\\';
	case SDL_SCANCODE_SEMICOLON:	return ';';
	case SDL_SCANCODE_APOSTROPHE:	return '\'';
	case SDL_SCANCODE_GRAVE:		return '`';		// the console key, whatever the layout
	case SDL_SCANCODE_COMMA:		return ',';
	case SDL_SCANCODE_PERIOD:		return '.';
	case SDL_SCANCODE_SLASH:		return '/';
	case SDL_SCANCODE_CAPSLOCK:		return K_CAPSLOCK;
	case SDL_SCANCODE_SCROLLLOCK:	return K_SCROLL;
	case SDL_SCANCODE_PAUSE:		return K_PAUSE;
	case SDL_SCANCODE_INSERT:		return K_INS;
	case SDL_SCANCODE_HOME:			return K_HOME;
	case SDL_SCANCODE_PAGEUP:		return K_PGUP;
	case SDL_SCANCODE_DELETE:		return K_DEL;
	case SDL_SCANCODE_END:			return K_END;
	case SDL_SCANCODE_PAGEDOWN:		return K_PGDN;
	case SDL_SCANCODE_RIGHT:		return K_RIGHTARROW;
	case SDL_SCANCODE_LEFT:			return K_LEFTARROW;
	case SDL_SCANCODE_DOWN:			return K_DOWNARROW;
	case SDL_SCANCODE_UP:			return K_UPARROW;
	// the keypad: id's X table mapped it to the plain keys (only * - + 5 distinct)
	case SDL_SCANCODE_KP_DIVIDE:	return '/';
	case SDL_SCANCODE_KP_MULTIPLY:	return K_KP_STAR;
	case SDL_SCANCODE_KP_MINUS:		return K_KP_MINUS;
	case SDL_SCANCODE_KP_PLUS:		return K_KP_PLUS;
	case SDL_SCANCODE_KP_ENTER:		return K_ENTER;
	case SDL_SCANCODE_KP_1:			return K_END;
	case SDL_SCANCODE_KP_2:			return K_DOWNARROW;
	case SDL_SCANCODE_KP_3:			return K_PGDN;
	case SDL_SCANCODE_KP_4:			return K_LEFTARROW;
	case SDL_SCANCODE_KP_5:			return K_KP_5;
	case SDL_SCANCODE_KP_6:			return K_RIGHTARROW;
	case SDL_SCANCODE_KP_7:			return K_HOME;
	case SDL_SCANCODE_KP_8:			return K_UPARROW;
	case SDL_SCANCODE_KP_9:			return K_PGUP;
	case SDL_SCANCODE_KP_0:			return K_INS;
	case SDL_SCANCODE_KP_PERIOD:	return K_DEL;
	case SDL_SCANCODE_LCTRL:
	case SDL_SCANCODE_RCTRL:		return K_CTRL;
	case SDL_SCANCODE_LSHIFT:
	case SDL_SCANCODE_RSHIFT:		return K_SHIFT;
	case SDL_SCANCODE_LALT:
	case SDL_SCANCODE_RALT:			return K_ALT;
	case SDL_SCANCODE_LGUI:			return K_LWIN;
	case SDL_SCANCODE_RGUI:			return K_RWIN;
	case SDL_SCANCODE_APPLICATION:	return K_MENU;
	default:						return 0;
	}
}

static void PostKey( int key, bool down ) {
	if ( !key ) {
		return;
	}
	Posix_QueEvent( SE_KEY, key, down, 0, NULL );
	Posix_AddKeyboardPollEvent( key, down );
}

static int MapButton( int button ) {
	switch ( button ) {
	case SDL_BUTTON_LEFT:	return 0;		// K_MOUSE1
	case SDL_BUTTON_RIGHT:	return 1;		// K_MOUSE2
	case SDL_BUTTON_MIDDLE:	return 2;		// K_MOUSE3
	case SDL_BUTTON_X1:		return 3;		// K_MOUSE4
	case SDL_BUTTON_X2:		return 4;		// K_MOUSE5
	default:				return -1;
	}
}

/*
===============
Posix_PollInput

called by Sys_PollMouseInputEvents (posix_input.cpp), from the usercmd
generator every frame on the main thread
===============
*/
void Posix_PollInput( void ) {
	SDL_Event	ev;
	int			b;

	while ( SDL_PollEvent( &ev ) ) {
		switch ( ev.type ) {
		case SDL_QUIT:
			cmdSystem->BufferCommandText( CMD_EXEC_APPEND, "quit\n" );
			break;

		case SDL_WINDOWEVENT:
			if ( ev.window.event == SDL_WINDOWEVENT_FOCUS_LOST ) {
				if ( mouse_active && !glConfig.isFullscreen && !in_nograb.GetBool() ) {
					SDL_SetRelativeMouseMode( SDL_FALSE );
					mouse_active = false;
				}
				idKeyInput::ClearStates();
			}
			break;

		case SDL_KEYDOWN:
		case SDL_KEYUP: {
			bool down = ( ev.type == SDL_KEYDOWN );
			SDL_Keymod mod = (SDL_Keymod)ev.key.keysym.mod;
			SDL_Scancode sc = ev.key.keysym.scancode;
			// Cmd/Alt+Enter: fullscreen, Cmd+Q: quit
			if ( down && sc == SDL_SCANCODE_RETURN && ( mod & ( KMOD_GUI | KMOD_ALT ) ) ) {
				if ( !ev.key.repeat ) {
					GLimp_ToggleFullscreen();
				}
				break;
			}
#if defined( __APPLE__ )
			if ( down && sc == SDL_SCANCODE_Q && ( mod & KMOD_GUI ) ) {
				cmdSystem->BufferCommandText( CMD_EXEC_APPEND, "quit\n" );
				break;
			}
#endif
			// key repeats arrive as more key downs, like X auto repeat once
			// Sys_XRepeatPress dropped the release in between
			int key = MapKey( sc );
			PostKey( key, down );
			if ( down ) {
				// the control characters XLookupString gave: backspace, enter, tab, escape, Ctrl+letter
				if ( key == K_BACKSPACE ) {
					Posix_QueEvent( SE_CHAR, 8, 0, 0, NULL );
				} else if ( key == K_ENTER ) {
					Posix_QueEvent( SE_CHAR, '\r', 0, 0, NULL );
				} else if ( key == K_TAB ) {
					Posix_QueEvent( SE_CHAR, '\t', 0, 0, NULL );
				} else if ( key == K_ESCAPE ) {
					Posix_QueEvent( SE_CHAR, 27, 0, 0, NULL );
				} else if ( ( mod & KMOD_CTRL ) && key >= 'a' && key <= 'z' ) {
					Posix_QueEvent( SE_CHAR, key - 'a' + 1, 0, 0, NULL );
				}
			}
			break;
		}

		case SDL_TEXTINPUT: {
			// UTF-8 -> Latin-1 (the engine's character set)
			const unsigned char *s = (const unsigned char *)ev.text.text;
			while ( *s ) {
				int c = *s++;
				if ( c >= 0xC0 && c < 0xE0 && ( *s & 0xC0 ) == 0x80 ) {
					c = ( ( c & 0x1F ) << 6 ) | ( *s++ & 0x3F );
				} else if ( c >= 0x80 ) {
					while ( ( *s & 0xC0 ) == 0x80 ) {
						s++;
					}
					continue;
				}
				if ( c == '`' || c == '~' ) {
					continue;		// the console key, already sent as a key
				}
				Posix_QueEvent( SE_CHAR, c, 0, 0, NULL );
			}
			break;
		}

		case SDL_MOUSEMOTION:
			if ( !mouse_active ) {
				break;
			}
			Posix_QueEvent( SE_MOUSE, ev.motion.xrel, ev.motion.yrel, 0, NULL );
			Posix_AddMousePollEvent( M_DELTAX, ev.motion.xrel );
			Posix_AddMousePollEvent( M_DELTAY, ev.motion.yrel );
			break;

		case SDL_MOUSEBUTTONDOWN:
		case SDL_MOUSEBUTTONUP:
			b = MapButton( ev.button.button );
			if ( b < 0 ) {
				common->DPrintf( "SDL mouse button %d not supported\n", ev.button.button );
				break;
			}
			if ( ev.type == SDL_MOUSEBUTTONDOWN && !mouse_active && !in_nograb.GetBool() ) {
				// a click into the window takes the mouse back (the engine grabs it each frame)
				Sys_GrabMouseCursor( true );
			}
			Posix_QueEvent( SE_KEY, K_MOUSE1 + b, ev.type == SDL_MOUSEBUTTONDOWN, 0, NULL );
			Posix_AddMousePollEvent( M_ACTION1 + b, ev.type == SDL_MOUSEBUTTONDOWN );
			break;

		case SDL_MOUSEWHEEL:
			// X sent a press and a release for each wheel step
			if ( ev.wheel.y > 0 ) {
				Posix_QueEvent( SE_KEY, K_MWHEELUP, true, 0, NULL );
				Posix_QueEvent( SE_KEY, K_MWHEELUP, false, 0, NULL );
				Posix_AddMousePollEvent( M_DELTAZ, 1 );
			} else if ( ev.wheel.y < 0 ) {
				Posix_QueEvent( SE_KEY, K_MWHEELDOWN, true, 0, NULL );
				Posix_QueEvent( SE_KEY, K_MWHEELDOWN, false, 0, NULL );
				Posix_AddMousePollEvent( M_DELTAZ, -1 );
			}
			break;
		}
	}
}

/*
===============
Sys_SDL_PumpEvents

keep the window responsive while the engine doesn't poll input (loading)
===============
*/
void Sys_SDL_PumpEvents( void ) {
	SDL_PumpEvents();
}
