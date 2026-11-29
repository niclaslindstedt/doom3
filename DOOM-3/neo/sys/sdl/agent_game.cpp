/*
** agent_game.cpp -- game side of the agent tooling (sys/sdl/agent.cpp): the
** local player's position and state.  SDL port addition, NOT part of id's
** DOOM 3.  Built with the game code (the game is linked into the executable).
** GPL v3 or later, like the Doom 3 source.
**
** setpos differs from the vanilla cheat "setviewpos" (game/gamesys/SysCmds.cpp:
** Cmd_SetViewpos_f -> idPlayer::Teleport): it takes the player origin (feet),
** sets all three angles, and does what Teleport does without the floor snap,
** the weapon lowering and the telefrag (KillBox).
*/

#include "../../idlib/precompiled.h"
#include "../../game/Game_local.h"
#include "agent_ref.h"

static idPlayer *LocalPlayer( void ) {
	return gameLocal.GetLocalPlayer();
}

bool AgentGame_HavePlayer( void ) {
	return gameLocal.GameState() == GAMESTATE_ACTIVE && LocalPlayer() != NULL;
}

bool AgentGame_SetPos( const float origin[3], const float angles[3], bool setAngles ) {
	idPlayer *player = LocalPlayer();

	if ( !player || gameLocal.GameState() != GAMESTATE_ACTIVE ) {
		gameLocal.Printf( "setpos: no local player (load a map first)\n" );
		return false;
	}
	if ( gameLocal.isClient ) {
		gameLocal.Printf( "setpos: not on a network client\n" );
		return false;
	}
	// what idPlayer::Teleport does, minus the floor snap, LowerWeapon and KillBox
	player->SetOrigin( idVec3( origin[0], origin[1], origin[2] ) );
	player->GetPhysics()->SetLinearVelocity( vec3_origin );
	if ( setAngles ) {
		player->SetViewAngles( idAngles( angles[0], angles[1], angles[2] ) );
	}
	player->UpdateVisuals();
	return true;
}

bool AgentGame_GetPos( float origin[3], float angles[3] ) {
	idPlayer *player = LocalPlayer();

	if ( !player || gameLocal.GameState() != GAMESTATE_ACTIVE ) {
		return false;
	}
	const idVec3 &o = player->GetPhysics()->GetOrigin();
	for ( int i = 0; i < 3; i++ ) {
		origin[i] = o[i];
		angles[i] = player->viewAngles[i];
	}
	return true;
}

bool AgentGame_SelectWeapon( int slot ) {
	idPlayer *player = LocalPlayer();

	if ( !player || gameLocal.GameState() != GAMESTATE_ACTIVE ) {
		gameLocal.Printf( "agent_weapon: no local player\n" );
		return false;
	}
	// what the _impulse0.._impulse12 key buttons do (idPlayer::PerformImpulse), forced
	player->SelectWeapon( slot, true );
	return true;
}

bool AgentGame_InCinematic( void ) {
	return gameLocal.GameState() == GAMESTATE_ACTIVE && gameLocal.inCinematic;
}

void AgentGame_SkipCinematic( void ) {
	if ( AgentGame_InCinematic() ) {
		gameLocal.SkipCinematic();
	}
}

static void WriteString( FILE *f, const char *s ) {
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

/*
================
AgentGame_WriteState

the game half of the "state" object (agent.cpp writes the braces and the
engine half)
================
*/
void AgentGame_WriteState( FILE *f ) {
	idPlayer	*player = LocalPlayer();
	bool		active = gameLocal.GameState() == GAMESTATE_ACTIVE;

	fprintf( f, "    \"map\": " );
	WriteString( f, active ? gameLocal.GetMapName() : "" );
	fprintf( f, ",\n    \"in_game\": %s,\n", ( active && player ) ? "true" : "false" );
	fprintf( f, "    \"multiplayer\": %s,\n", gameLocal.isMultiplayer ? "true" : "false" );
	fprintf( f, "    \"skill\": %d,\n", cvarSystem->GetCVarInteger( "g_skill" ) );
	fprintf( f, "    \"time\": %.3f,\n", active ? gameLocal.time / 1000.0 : 0.0 );
	fprintf( f, "    \"in_cinematic\": %s,\n", AgentGame_InCinematic() ? "true" : "false" );
	fprintf( f, "    \"paused\": %s,\n", g_stopTime.GetBool() ? "true" : "false" );
	if ( !active || !player ) {
		return;
	}

	const idVec3	&o = player->GetPhysics()->GetOrigin();
	const idVec3	&v = player->GetPhysics()->GetLinearVelocity();
	const idAngles	&a = player->viewAngles;
	idVec3			eye = player->GetEyePosition();
	idWeapon		*weapon = player->weapon.GetEntity();
	int				area = gameRenderWorld ? gameRenderWorld->PointInArea( eye ) : -1;

	fprintf( f, "    \"origin\": [%.3f, %.3f, %.3f],\n", o.x, o.y, o.z );
	fprintf( f, "    \"eye\": [%.3f, %.3f, %.3f],\n", eye.x, eye.y, eye.z );
	fprintf( f, "    \"angles\": [%.3f, %.3f, %.3f],\n", a.pitch, a.yaw, a.roll );
	fprintf( f, "    \"setpos\": \"setpos %.1f %.1f %.1f %.1f %.1f %.1f\",\n", o.x, o.y, o.z, a.pitch, a.yaw, a.roll );
	fprintf( f, "    \"velocity\": [%.1f, %.1f, %.1f],\n", v.x, v.y, v.z );
	fprintf( f, "    \"on_ground\": %s,\n", player->GetPlayerPhysics()->HasGroundContacts() ? "true" : "false" );
	fprintf( f, "    \"health\": %d,\n", player->health );
	fprintf( f, "    \"max_health\": %d,\n", player->inventory.maxHealth );
	fprintf( f, "    \"armor\": %d,\n", player->inventory.armor );
	fprintf( f, "    \"weapon\": " );
	WriteString( f, weapon && weapon->scriptObject.HasObject() ? weapon->scriptObject.GetTypeName() : "" );
	fprintf( f, ",\n    \"ammo\": {\"clip\": %d, \"available\": %d},\n",
		weapon ? weapon->AmmoInClip() : 0, weapon ? weapon->AmmoAvailable() : 0 );
	fprintf( f, "    \"weapons_owned\": %d,\n", player->inventory.weapons );
	fprintf( f, "    \"god\": %s,\n", player->godmode ? "true" : "false" );
	fprintf( f, "    \"noclip\": %s,\n", player->noclip ? "true" : "false" );
	fprintf( f, "    \"notarget\": %s,\n", player->fl.notarget ? "true" : "false" );
	fprintf( f, "    \"area\": %d,\n", area );
	fprintf( f, "    \"entities\": %d,\n", gameLocal.num_entities );
}
