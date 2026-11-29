/*
** SDL port: <AL/alc.h> for sound/snd_local.h.  OpenAL is never used (ID_OPENAL 0, as in
** id's Linux build); openal/stubs.cpp defines the functions the sound code references.
** macOS has the header in OpenAL.framework, Linux in libopenal-dev.
*/
#if defined( __APPLE__ )
#include <OpenAL/alc.h>
#else
#include_next <AL/alc.h>
#endif
