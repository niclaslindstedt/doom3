/*
** sdl_snd.cpp -- SDL port (macOS and Linux): idAudioHardware over SDL audio,
** replacing id's sys/linux/sound.cpp (OSS/ALSA) and sys/osx/macosx_sound.cpp
** (CoreAudio).  NOT part of id's release.  GPL v3 or later, like the Doom 3
** source.
**
** It works like the macOS backend ("2: callback mixing", com_asyncSound 2):
** the audio thread calls idSoundSystemLocal::AsyncMix for MIXBUFFER_SAMPLES
** frames of 44.1 kHz float samples, inside Sys_EnterCriticalSection, and the
** mix (-32768..32767) is scaled to -1..1.  If SDL asks for a different block
** size the mixed block is buffered.  s_numberOfSpeakers 2 (default) or 6.
*/

#include "../../idlib/precompiled.h"
#include "../../sound/snd_local.h"

#include <SDL.h>

class idAudioHardwareSDL : public idAudioHardware {
public:
				idAudioHardwareSDL();
				~idAudioHardwareSDL();

	bool		Initialize( void );

	// no memory map or write API (the callback mixes)
	bool		Lock( void **pDSLockedBuffer, ulong *dwDSLockedBufferSize ) { return false; }
	bool		Unlock( void *pDSLockedBuffer, dword dwDSLockedBufferSize ) { return false; }
	bool		GetCurrentPosition( ulong *pdwCurrentWriteCursor ) { return false; }
	bool		Flush( void ) { return false; }
	void		Write( bool ) { }
	int			GetMixBufferSize( void ) { return 0; }
	short *		GetMixBuffer( void ) { return NULL; }

	int			GetNumberOfSpeakers( void ) { return channels; }

private:
	static void	Callback( void *userdata, Uint8 *stream, int len );
	void		Mix( float *out, int frames );

	SDL_AudioDeviceID	device;
	int					channels;
	int					soundTime;		// in 44.1 kHz samples, like CoreAudio's mSampleTime
	float *				block;			// one MIXBUFFER_SAMPLES block
	int					blockPos;		// frames of block already played
};

idAudioHardware *idAudioHardware::Alloc() { return new idAudioHardwareSDL; }

idAudioHardware::~idAudioHardware() { }

idAudioHardwareSDL::idAudioHardwareSDL() {
	device = 0;
	channels = 0;
	soundTime = 0;
	block = NULL;
	blockPos = MIXBUFFER_SAMPLES;
}

idAudioHardwareSDL::~idAudioHardwareSDL() {
	if ( device ) {
		SDL_CloseAudioDevice( device );
		device = 0;
	}
	if ( block ) {
		Mem_Free16( block );
		block = NULL;
	}
}

bool idAudioHardwareSDL::Initialize( void ) {
	SDL_AudioSpec want, have;

	common->Printf( "------ SDL Sound Initialization -----\n" );

	if ( !SDL_WasInit( SDL_INIT_AUDIO ) && SDL_InitSubSystem( SDL_INIT_AUDIO ) != 0 ) {
		common->Warning( "SDL audio init failed: %s", SDL_GetError() );
		cvarSystem->SetCVarBool( "s_noSound", true );
		return false;
	}

	memset( &want, 0, sizeof( want ) );
	want.freq = PRIMARYFREQ;
	want.format = AUDIO_F32SYS;
	want.channels = idSoundSystemLocal::s_numberOfSpeakers.GetInteger() == 6 ? 6 : 2;
	want.samples = MIXBUFFER_SAMPLES;
	want.callback = Callback;
	want.userdata = this;

	device = SDL_OpenAudioDevice( NULL, 0, &want, &have, 0 );	// SDL converts if the device differs
	if ( !device ) {
		common->Warning( "SDL_OpenAudioDevice failed: %s", SDL_GetError() );
		cvarSystem->SetCVarBool( "s_noSound", true );
		common->Printf( "------------------------------------------------\n" );
		return false;
	}
	channels = have.channels;
	block = (float *)Mem_Alloc16( MIXBUFFER_SAMPLES * channels * sizeof( float ) );
	blockPos = MIXBUFFER_SAMPLES;

	common->Printf( "%s: %d Hz, %d channels, %d frames per callback\n",
		SDL_GetCurrentAudioDriver(), have.freq, have.channels, have.samples );
	common->Printf( "------------------------------------------------\n" );

	SDL_PauseAudioDevice( device, 0 );
	return true;
}

void idAudioHardwareSDL::Mix( float *out, int frames ) {
	while ( frames > 0 ) {
		if ( blockPos == MIXBUFFER_SAMPLES ) {
			memset( block, 0, MIXBUFFER_SAMPLES * channels * sizeof( float ) );
			// setup similar to async thread (macosx_sound.cpp:DeviceIOProc)
			Sys_EnterCriticalSection();
			soundSystem->AsyncMix( soundTime, block );
			Sys_LeaveCriticalSection();
			soundTime += MIXBUFFER_SAMPLES;
			// doom mixes sound to -32768.0f 32768.0f range, scale down to -1.0f 1.0f
			SIMDProcessor->Mul( block, 1.0f / 32768.0f, block, MIXBUFFER_SAMPLES * channels );
			blockPos = 0;
		}
		int n = Min( frames, MIXBUFFER_SAMPLES - blockPos );
		memcpy( out, block + blockPos * channels, n * channels * sizeof( float ) );
		out += n * channels;
		blockPos += n;
		frames -= n;
	}
}

void idAudioHardwareSDL::Callback( void *userdata, Uint8 *stream, int len ) {
	idAudioHardwareSDL *hw = (idAudioHardwareSDL *)userdata;
	hw->Mix( (float *)stream, len / ( hw->channels * sizeof( float ) ) );
}

/*
===============
Sys_LoadOpenAL (no OpenAL in this build, ID_OPENAL 0)
===============
*/
bool Sys_LoadOpenAL( void ) {
	return false;
}
