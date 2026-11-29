/*
** agent_ref.cpp -- renderer side of the agent tooling (sys/sdl/agent.cpp).
** SDL port addition, NOT part of id's DOOM 3.  GPL v3 or later, like the
** Doom 3 source.
**
** - sdl_glimp.cpp:GLimp_SwapBuffers calls AgentRef_FrameEnd() right before the
**   swap: it writes a requested capture (the back buffer as PNG or TGA) and,
**   while a benchmark runs, copies the renderer's own counters: backEnd.pc
**   (this frame's back end) and tr.pc (front end; what r_showPrimitives,
**   r_showDefs, r_showInteractions, ... print: RenderSystem.cpp:R_PerformanceCounters)
** - renderSystem->EndFrame clears tr.pc (R_PerformanceCounters) before the back
**   end runs, so the global renderSystem pointer is replaced by a wrapper that
**   forwards every call to id's idRenderSystemLocal and takes the snapshot
**   (and the frame times) around BeginFrame / EndFrame.  No id file changes,
**   and nothing here changes what is rendered.
*/

#include "../../idlib/precompiled.h"
#include "../../renderer/tr_local.h"
#include "sdl_local.h"
#include "agent_ref.h"

#include <SDL.h>
#include <zlib.h>

agentRefState_t	agentRef;

static char					capture_path[1024];
static bool					stats_on;
static performanceCounters_t fe_pc;		// tr.pc right before EndFrame cleared it
static int					viewCountAtBegin;

double Agent_Now( void ) {
	return (double)SDL_GetPerformanceCounter() / (double)SDL_GetPerformanceFrequency();
}

/*
=============================================================================
renderSystem wrapper
=============================================================================
*/

class idRenderSystemAgent : public idRenderSystem {
public:
	idRenderSystem *	r;

	virtual void			Init( void ) { r->Init(); }
	virtual void			Shutdown( void ) { r->Shutdown(); }
	virtual void			InitOpenGL( void ) { r->InitOpenGL(); }
	virtual void			ShutdownOpenGL( void ) { r->ShutdownOpenGL(); }
	virtual bool			IsOpenGLRunning( void ) const { return r->IsOpenGLRunning(); }
	virtual bool			IsFullScreen( void ) const { return r->IsFullScreen(); }
	virtual int				GetScreenWidth( void ) const { return r->GetScreenWidth(); }
	virtual int				GetScreenHeight( void ) const { return r->GetScreenHeight(); }
	virtual idRenderWorld *	AllocRenderWorld( void ) { return r->AllocRenderWorld(); }
	virtual	void			FreeRenderWorld( idRenderWorld * rw ) { r->FreeRenderWorld( rw ); }
	virtual void			BeginLevelLoad( void ) { r->BeginLevelLoad(); }
	virtual void			EndLevelLoad( void ) { r->EndLevelLoad(); }
	virtual bool			RegisterFont( const char *fontName, fontInfoEx_t &font ) { return r->RegisterFont( fontName, font ); }
	virtual void			SetColor( const idVec4 &rgba ) { r->SetColor( rgba ); }
	virtual void			SetColor4( float cr, float cg, float cb, float ca ) { r->SetColor4( cr, cg, cb, ca ); }
	virtual void			DrawStretchPic( const idDrawVert *verts, const glIndex_t *indexes, int vertCount, int indexCount, const idMaterial *material,
											bool clip = true, float min_x = 0.0f, float min_y = 0.0f, float max_x = 640.0f, float max_y = 480.0f ) {
								r->DrawStretchPic( verts, indexes, vertCount, indexCount, material, clip, min_x, min_y, max_x, max_y ); }
	virtual void			DrawStretchPic( float x, float y, float w, float h, float s1, float t1, float s2, float t2, const idMaterial *material ) {
								r->DrawStretchPic( x, y, w, h, s1, t1, s2, t2, material ); }
	virtual void			DrawStretchTri ( idVec2 p1, idVec2 p2, idVec2 p3, idVec2 t1, idVec2 t2, idVec2 t3, const idMaterial *material ) {
								r->DrawStretchTri( p1, p2, p3, t1, t2, t3, material ); }
	virtual void			GlobalToNormalizedDeviceCoordinates( const idVec3 &global, idVec3 &ndc ) { r->GlobalToNormalizedDeviceCoordinates( global, ndc ); }
	virtual void			GetGLSettings( int& width, int& height ) { r->GetGLSettings( width, height ); }
	virtual void			PrintMemInfo( MemInfo_t *mi ) { r->PrintMemInfo( mi ); }
	virtual void			DrawSmallChar( int x, int y, int ch, const idMaterial *material ) { r->DrawSmallChar( x, y, ch, material ); }
	virtual void			DrawSmallStringExt( int x, int y, const char *string, const idVec4 &setColor, bool forceColor, const idMaterial *material ) {
								r->DrawSmallStringExt( x, y, string, setColor, forceColor, material ); }
	virtual void			DrawBigChar( int x, int y, int ch, const idMaterial *material ) { r->DrawBigChar( x, y, ch, material ); }
	virtual void			DrawBigStringExt( int x, int y, const char *string, const idVec4 &setColor, bool forceColor, const idMaterial *material ) {
								r->DrawBigStringExt( x, y, string, setColor, forceColor, material ); }
	virtual void			WriteDemoPics() { r->WriteDemoPics(); }
	virtual void			DrawDemoPics() { r->DrawDemoPics(); }
	virtual void			BeginFrame( int windowWidth, int windowHeight ) {
								agentRef.beginFrameTime = Agent_Now();
								viewCountAtBegin = tr.viewCount;
								r->BeginFrame( windowWidth, windowHeight ); }
	virtual void			EndFrame( int *frontEndMsec, int *backEndMsec ) {
								agentRef.endFrameTime = Agent_Now();
								fe_pc = tr.pc;		// R_PerformanceCounters clears it next
								r->EndFrame( frontEndMsec, backEndMsec ); }
	virtual void			TakeScreenshot( int width, int height, const char *fileName, int samples, struct renderView_s *ref ) {
								r->TakeScreenshot( width, height, fileName, samples, ref ); }
	virtual void			CropRenderSize( int width, int height, bool makePowerOfTwo = false, bool forceDimensions = false ) {
								r->CropRenderSize( width, height, makePowerOfTwo, forceDimensions ); }
	virtual void			CaptureRenderToImage( const char *imageName ) { r->CaptureRenderToImage( imageName ); }
	virtual void			CaptureRenderToFile( const char *fileName, bool fixAlpha = false ) { r->CaptureRenderToFile( fileName, fixAlpha ); }
	virtual void			UnCrop() { r->UnCrop(); }
	virtual void			GetCardCaps( bool &oldCard, bool &nv10or20 ) { r->GetCardCaps( oldCard, nv10or20 ); }
	virtual bool			UploadImage( const char *imageName, const byte *data, int width, int height ) {
								return r->UploadImage( imageName, data, width, height ); }
};

static idRenderSystemAgent	agentRenderSystem;

/*
================
AgentRef_Init

called once after common->Init; the game took its copy of the renderSystem
pointer in GetGameAPI, so the game's own renderSystem pointer is set too
================
*/
extern idRenderSystem *renderSystem;

void AgentRef_Init( void ) {
	if ( renderSystem != &agentRenderSystem ) {
		agentRenderSystem.r = renderSystem;
		renderSystem = &agentRenderSystem;
	}
}

void AgentRef_RequestCapture( const char *path ) {
	idStr::Copynz( capture_path, path, sizeof( capture_path ) );
}

bool AgentRef_CapturePending( void ) {
	return capture_path[0] != 0;
}

void AgentRef_CancelCapture( void ) {
	capture_path[0] = 0;
}

void AgentRef_SetStats( bool on ) {
	stats_on = on;
	agentRef.stats.count = 0;
}

/*
=============================================================================
counters
=============================================================================
*/

static void AddStat( const char *name, double v ) {
	agentRStats_t *s = &agentRef.stats;

	if ( s->count < AGENT_MAX_RSTATS ) {
		s->names[s->count] = name;
		s->values[s->count] = v;
		s->count++;
	}
}

static void CollectStats( void ) {
	const backEndCounters_t &be = backEnd.pc;

	agentRef.stats.count = 0;
	// r_showPrimitives 1 / 2
	AddStat( "views", fe_pc.c_numViews );
	AddStat( "draws", be.c_drawElements + be.c_shadowElements );
	AddStat( "triangles", ( be.c_drawIndexes + be.c_shadowIndexes ) / 3 );
	AddStat( "shadow_triangles", be.c_shadowIndexes / 3 );
	AddStat( "vbo_triangles", be.c_vboIndexes / 3 );
	AddStat( "draw_elements", be.c_drawElements );
	AddStat( "draw_vertexes", be.c_drawVertexes );
	AddStat( "draw_triangles", be.c_drawIndexes / 3 );
	AddStat( "draw_ref_triangles", be.c_drawRefIndexes / 3 );
	AddStat( "shadow_elements", be.c_shadowElements );
	AddStat( "shadow_vertexes", be.c_shadowVertexes );
	AddStat( "image_mb", globalImages->SumOfUsedImages() / ( 1024 * 1024.0 ) );
	// r_showDynamic
	AddStat( "entity_callbacks", fe_pc.c_entityDefCallbacks );
	AddStat( "md5_generated", fe_pc.c_generateMd5 );
	AddStat( "deformed_verts", fe_pc.c_deformedVerts );
	AddStat( "deformed_triangles", fe_pc.c_deformedIndexes / 3 );
	AddStat( "tangent_triangles", fe_pc.c_tangentIndexes / 3 );
	AddStat( "gui_surfs", fe_pc.c_guiSurfs );
	// r_showCull
	AddStat( "cull_sphere_in", fe_pc.c_sphere_cull_in );
	AddStat( "cull_sphere_clip", fe_pc.c_sphere_cull_clip );
	AddStat( "cull_sphere_out", fe_pc.c_sphere_cull_out );
	AddStat( "cull_box_in", fe_pc.c_box_cull_in );
	AddStat( "cull_box_out", fe_pc.c_box_cull_out );
	// r_showInteractions, r_showDefs, r_showUpdates
	AddStat( "create_interactions", fe_pc.c_createInteractions );
	AddStat( "create_light_tris", fe_pc.c_createLightTris );
	AddStat( "create_shadow_volumes", fe_pc.c_createShadowVolumes );
	AddStat( "view_entities", fe_pc.c_visibleViewEntities );
	AddStat( "shadow_entities", fe_pc.c_shadowViewEntities );
	AddStat( "view_lights", fe_pc.c_viewLights );
	AddStat( "entity_updates", fe_pc.c_entityUpdates );
	AddStat( "light_updates", fe_pc.c_lightUpdates );
	AddStat( "entity_references", fe_pc.c_entityReferences );
	AddStat( "light_references", fe_pc.c_lightReferences );
	// the primary view of this frame
	if ( agentRef.frame3d && tr.primaryView ) {
		AddStat( "draw_surfs", tr.primaryView->numDrawSurfs );
	}
	// times measured by the renderer itself (com_speeds)
	AddStat( "frontend_msec", fe_pc.frontEndMsec );
	AddStat( "backend_msec", be.msec );
}

static void CopyView( void ) {
	const renderView_t &rv = tr.primaryRenderView;

	agentRef.haveView = true;
	for ( int i = 0; i < 3; i++ ) {
		agentRef.vieworg[i] = rv.vieworg[i];
		for ( int j = 0; j < 3; j++ ) {
			agentRef.viewaxis[i][j] = rv.viewaxis[i][j];
		}
	}
	agentRef.fov[0] = rv.fov_x;
	agentRef.fov[1] = rv.fov_y;
	agentRef.viewport[0] = rv.x;
	agentRef.viewport[1] = rv.y;
	agentRef.viewport[2] = rv.width;
	agentRef.viewport[3] = rv.height;
	agentRef.viewArea = tr.primaryView ? tr.primaryView->areaNum : -1;
}

/*
=============================================================================
captures
=============================================================================
*/

static void put32be( FILE *f, unsigned v ) {
	fputc( v >> 24, f ); fputc( v >> 16, f ); fputc( v >> 8, f ); fputc( v, f );
}

static void png_chunk( FILE *f, const char *type, const byte *data, unsigned len ) {
	uLong crc = crc32( 0, (const Bytef *)type, 4 );

	if ( len ) {
		crc = crc32( crc, data, len );
	}
	put32be( f, len );
	fwrite( type, 1, 4, f );
	if ( len ) {
		fwrite( data, 1, len, f );
	}
	put32be( f, (unsigned)crc );
}

static bool WritePNG( const char *path, const byte *rgb, int w, int h ) {
	static const byte sig[8] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n' };
	byte	ihdr[13];
	size_t	rawlen = (size_t)( w * 3 + 1 ) * h;
	uLongf	zlen = compressBound( rawlen );
	byte	*raw = (byte *)malloc( rawlen );
	byte	*z = (byte *)malloc( zlen );
	FILE	*f;

	if ( !raw || !z ) {
		free( raw ); free( z );
		return false;
	}
	for ( int y = 0; y < h; y++ ) {
		raw[y * ( w * 3 + 1 )] = 0;		// filter: none
		memcpy( raw + y * ( w * 3 + 1 ) + 1, rgb + (size_t)y * w * 3, w * 3 );
	}
	if ( compress2( z, &zlen, raw, rawlen, 6 ) != Z_OK || !( f = fopen( path, "wb" ) ) ) {
		free( raw ); free( z );
		return false;
	}
	ihdr[0] = w >> 24; ihdr[1] = w >> 16; ihdr[2] = w >> 8; ihdr[3] = w;
	ihdr[4] = h >> 24; ihdr[5] = h >> 16; ihdr[6] = h >> 8; ihdr[7] = h;
	ihdr[8] = 8;	// bit depth
	ihdr[9] = 2;	// RGB
	ihdr[10] = ihdr[11] = ihdr[12] = 0;
	fwrite( sig, 1, 8, f );
	png_chunk( f, "IHDR", ihdr, 13 );
	png_chunk( f, "IDAT", z, (unsigned)zlen );
	png_chunk( f, "IEND", NULL, 0 );
	fclose( f );
	free( raw ); free( z );
	return true;
}

static bool WriteTGA( const char *path, const byte *rgb, int w, int h ) {
	byte	header[18];
	FILE	*f = fopen( path, "wb" );

	if ( !f ) {
		return false;
	}
	memset( header, 0, sizeof( header ) );
	header[2] = 2;		// uncompressed true color
	header[12] = w & 255; header[13] = w >> 8;
	header[14] = h & 255; header[15] = h >> 8;
	header[16] = 24;
	header[17] = 0x20;	// top-down
	fwrite( header, 1, sizeof( header ), f );
	for ( int i = 0; i < w * h; i++ ) {
		fputc( rgb[i * 3 + 2], f ); fputc( rgb[i * 3 + 1], f ); fputc( rgb[i * 3 + 0], f );
	}
	fclose( f );
	return true;
}

static void WriteCapture( void ) {
	int			w = glConfig.vidWidth, h = glConfig.vidHeight;
	size_t		rowlen = (size_t)w * 3;
	byte		*buf = (byte *)malloc( rowlen * h );
	byte		*flipped = (byte *)malloc( rowlen * h );
	const char	*ext;
	bool		ok;

	if ( !buf || !flipped ) {
		free( buf ); free( flipped );
		common->Printf( "agent: out of memory for a capture\n" );
		capture_path[0] = 0;
		return;
	}
	qglPixelStorei( GL_PACK_ALIGNMENT, 1 );
	qglReadBuffer( GL_BACK );
	qglReadPixels( 0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, buf );
	qglPixelStorei( GL_PACK_ALIGNMENT, 4 );
	for ( int y = 0; y < h; y++ ) {
		memcpy( flipped + (size_t)y * rowlen, buf + (size_t)( h - 1 - y ) * rowlen, rowlen );
	}
	ext = strrchr( capture_path, '.' );
	if ( ext && !idStr::Icmp( ext, ".tga" ) ) {
		ok = WriteTGA( capture_path, flipped, w, h );
	} else {
		ok = WritePNG( capture_path, flipped, w, h );
	}
	if ( ok ) {
		common->Printf( "agent: captured %dx%d frame to %s\n", w, h, capture_path );
	} else {
		common->Printf( "agent: failed to write %s\n", capture_path );
	}
	free( buf );
	free( flipped );
	capture_path[0] = 0;
}

/*
================
AgentRef_FrameEnd

GLimp_SwapBuffers, right before the swap: the frame is complete in the back buffer
================
*/
void AgentRef_FrameEnd( void ) {
	agentRef.frames++;
	agentRef.swapTime = Agent_Now();
	agentRef.vidWidth = glConfig.vidWidth;
	agentRef.vidHeight = glConfig.vidHeight;
	agentRef.frame3d = ( tr.viewCount != viewCountAtBegin ) && tr.primaryView != NULL;
	if ( agentRef.frame3d ) {
		CopyView();
	}
	if ( !agentRef.glRenderer[0] && glConfig.renderer_string ) {
		idStr::Copynz( agentRef.glRenderer, glConfig.renderer_string, sizeof( agentRef.glRenderer ) );
		idStr::Copynz( agentRef.glVersion, glConfig.version_string, sizeof( agentRef.glVersion ) );
		idStr::Copynz( agentRef.glVendor, glConfig.vendor_string, sizeof( agentRef.glVendor ) );
	}
	if ( stats_on ) {
		CollectStats();
	}
	if ( capture_path[0] ) {
		WriteCapture();
	}
}

void AgentRef_SwapDone( double ms ) {
	agentRef.swapMs = ms;
}
