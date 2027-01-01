// HARDLINE server game module. vmMain must stay the first function in this file.
#include "g_local.h"

level_locals_t	level;
gentity_t		g_entities[MAX_GENTITIES];
gclient_t		g_clients[MAX_CLIENTS];

vmCvar_t	g_gametype, g_fraglimit, g_timelimit, g_maxclients;
vmCvar_t	g_ggKills;
vmCvar_t	g_bots, g_botSkill, g_gravity, g_speed, g_friendlyFire;

static void G_InitGame( int levelTime, int randomSeed, int restart );
static void G_RunFrame( int levelTime );
static qboolean ConsoleCommand( void );

Q_EXPORT intptr_t vmMain( int command, int arg0, int arg1, int arg2 ) {
	switch ( command ) {
	case GAME_INIT:
		G_InitGame( arg0, arg1, arg2 );
		return 0;
	case GAME_SHUTDOWN:
		return 0;
	case GAME_CLIENT_CONNECT:
		return (intptr_t)ClientConnect( arg0, arg1, arg2 );
	case GAME_CLIENT_THINK:
		// bots are stepped from G_RunFrame
		if ( !g_clients[arg0].isBot ) {
			trap_GetUsercmd( arg0, &g_clients[arg0].cmd );
			ClientThink_real( &g_entities[arg0] );
		}
		return 0;
	case GAME_CLIENT_USERINFO_CHANGED:
		ClientUserinfoChanged( arg0 );
		return 0;
	case GAME_CLIENT_DISCONNECT:
		ClientDisconnect( arg0 );
		return 0;
	case GAME_CLIENT_BEGIN:
		ClientBegin( arg0 );
		return 0;
	case GAME_CLIENT_COMMAND:
		ClientCommand( arg0 );
		return 0;
	case GAME_RUN_FRAME:
		G_RunFrame( arg0 );
		return 0;
	case GAME_CONSOLE_COMMAND:
		return ConsoleCommand();
	case BOTAI_START_FRAME:
		return 0;
	}
	return -1;
}

void QDECL G_Printf( const char *fmt, ... ) {
	va_list		argptr;
	char		text[1024];

	va_start( argptr, fmt );
	Q_vsnprintf( text, sizeof( text ), fmt, argptr );
	va_end( argptr );
	trap_Print( text );
}

void QDECL Com_Error( int level_, const char *error, ... ) {
	va_list		argptr;
	char		text[1024];

	va_start( argptr, error );
	Q_vsnprintf( text, sizeof( text ), error, argptr );
	va_end( argptr );
	trap_Error( text );
}

void QDECL Com_Printf( const char *msg, ... ) {
	va_list		argptr;
	char		text[1024];

	va_start( argptr, msg );
	Q_vsnprintf( text, sizeof( text ), msg, argptr );
	va_end( argptr );
	trap_Print( text );
}

static void G_RegisterCvars( void ) {
	trap_Cvar_Register( &g_gametype, "g_gametype", "0", CVAR_SERVERINFO | CVAR_LATCH );
	trap_Cvar_Register( &g_ggKills, "hl_ggKills", "2", CVAR_SERVERINFO | CVAR_ARCHIVE );
	trap_Cvar_Register( &g_fraglimit, "fraglimit", "30", CVAR_SERVERINFO | CVAR_ARCHIVE );
	trap_Cvar_Register( &g_timelimit, "timelimit", "10", CVAR_SERVERINFO | CVAR_ARCHIVE );
	trap_Cvar_Register( &g_maxclients, "sv_maxclients", "16", CVAR_SERVERINFO | CVAR_LATCH | CVAR_ARCHIVE );
	trap_Cvar_Register( &g_bots, "hl_bots", "7", CVAR_ARCHIVE );
	trap_Cvar_Register( &g_botSkill, "hl_skill", "2", CVAR_ARCHIVE );
	trap_Cvar_Register( &g_gravity, "g_gravity", "800", 0 );
	trap_Cvar_Register( &g_speed, "g_speed", "240", 0 );
	trap_Cvar_Register( &g_friendlyFire, "g_friendlyFire", "0", CVAR_ARCHIVE );
}

static void G_UpdateCvars( void ) {
	trap_Cvar_Update( &g_ggKills );
	trap_Cvar_Update( &g_fraglimit );
	trap_Cvar_Update( &g_timelimit );
	trap_Cvar_Update( &g_bots );
	trap_Cvar_Update( &g_botSkill );
	trap_Cvar_Update( &g_gravity );
	trap_Cvar_Update( &g_speed );
	trap_Cvar_Update( &g_friendlyFire );
	trap_Cvar_Update( &g_sndRounds );
}

// reads the map's entity string: spawn points and bot navigation nodes
static void G_ParseEntities( void ) {
	char	key[MAX_TOKEN_CHARS], value[MAX_TOKEN_CHARS];
	char	classname[64], links[128];
	vec3_t	origin;
	float	angle;
	char	*p, *tok;

	while ( trap_GetEntityToken( key, sizeof( key ) ) ) {
		if ( key[0] != '{' ) {
			trap_Error( "G_ParseEntities: expected {" );
		}
		classname[0] = links[0] = 0;
		VectorClear( origin );
		angle = 0;
		while ( 1 ) {
			if ( !trap_GetEntityToken( key, sizeof( key ) ) ) {
				trap_Error( "G_ParseEntities: EOF" );
			}
			if ( key[0] == '}' ) {
				break;
			}
			trap_GetEntityToken( value, sizeof( value ) );
			if ( !Q_stricmp( key, "classname" ) ) {
				Q_strncpyz( classname, value, sizeof( classname ) );
			} else if ( !Q_stricmp( key, "origin" ) ) {
				p = value;
				origin[0] = atof( COM_Parse( &p ) );
				origin[1] = atof( COM_Parse( &p ) );
				origin[2] = atof( COM_Parse( &p ) );
			} else if ( !Q_stricmp( key, "angle" ) ) {
				angle = atof( value );
			} else if ( !Q_stricmp( key, "links" ) ) {
				Q_strncpyz( links, value, sizeof( links ) );
			}
		}
		if ( !Q_stricmp( classname, "info_player_deathmatch" ) && level.numSpawns < 64 ) {
			VectorCopy( origin, level.spawnOrigin[level.numSpawns] );
			level.spawnAngle[level.numSpawns] = angle;
			level.numSpawns++;
		} else if ( !Q_stricmp( classname, "hl_attack" ) || !Q_stricmp( classname, "hl_defend" ) ) {
			int		side = !Q_stricmp( classname, "hl_defend" );

			if ( level.numSideSpawns[side] < 16 ) {
				VectorCopy( origin, level.sideOrigin[side][level.numSideSpawns[side]] );
				level.sideAngle[side][level.numSideSpawns[side]] = angle;
				level.numSideSpawns[side]++;
			}
		} else if ( !Q_stricmp( classname, "hl_site_a" ) || !Q_stricmp( classname, "hl_site_b" ) ) {
			VectorCopy( origin, level.siteOrigin[!Q_stricmp( classname, "hl_site_b" )] );
		} else if ( !Q_stricmp( classname, "hl_node" ) && level.numNodes < MAX_NODES ) {
			VectorCopy( origin, level.nodeOrigin[level.numNodes] );
			p = links;
			while ( level.nodeNumLinks[level.numNodes] < MAX_LINKS ) {
				tok = COM_Parse( &p );
				if ( !tok[0] ) {
					break;
				}
				level.nodeLinks[level.numNodes][level.nodeNumLinks[level.numNodes]++] = atoi( tok );
			}
			level.numNodes++;
		}
	}
}

static void G_InitGame( int levelTime, int randomSeed, int restart ) {
	int		i;

	srand( randomSeed );
	memset( &level, 0, sizeof( level ) );
	memset( g_entities, 0, sizeof( g_entities ) );
	memset( g_clients, 0, sizeof( g_clients ) );
	level.time = level.startTime = levelTime;

	G_RegisterCvars();
	if ( g_gametype.integer != GT_FFA && g_gametype.integer != GT_TEAM
		&& g_gametype.integer != GT_GUNGAME && g_gametype.integer != GT_SND ) {
		trap_Cvar_Set( "g_gametype", "0" );
		g_gametype.integer = GT_FFA;
	}

	for ( i = 0 ; i < MAX_CLIENTS ; i++ ) {
		g_entities[i].client = &g_clients[i];
	}
	level.numEntities = MAX_CLIENTS;
	g_entities[ENTITYNUM_WORLD].s.number = ENTITYNUM_WORLD;
	Q_strncpyz( g_entities[ENTITYNUM_WORLD].classname, "worldspawn", 24 );

	trap_LocateGameData( g_entities, level.numEntities, sizeof( gentity_t ), &g_clients[0].ps, sizeof( g_clients[0] ) );

	G_ParseEntities();
	G_InitStreaks();
	G_SndReset();
	G_Printf( "HARDLINE: %i spawns, %i nav nodes\n", level.numSpawns, level.numNodes );

	trap_SetConfigstring( CS_SCORES1, "0" );
	trap_SetConfigstring( CS_SCORES2, "0" );
	trap_SetConfigstring( CS_LEVEL_START_TIME, va( "%i", level.startTime ) );
	trap_SetConfigstring( CS_INTERMISSION, "" );
	level.nextBotCheck = levelTime + 500;
}

gentity_t *G_Spawn( void ) {
	int			i, force;
	gentity_t	*e;

	e = NULL;
	for ( force = 0 ; force < 2 ; force++ ) {
		for ( i = MAX_CLIENTS ; i < level.numEntities ; i++ ) {
			e = &g_entities[i];
			if ( e->inuse ) {
				continue;
			}
			// avoid reusing a slot a client may still be interpolating
			if ( !force && e->freetime > level.startTime + 2000 && level.time - e->freetime < 1000 ) {
				continue;
			}
			break;
		}
		if ( i < level.numEntities ) {
			break;
		}
		if ( level.numEntities < ENTITYNUM_MAX_NORMAL ) {
			e = &g_entities[level.numEntities++];
			trap_LocateGameData( g_entities, level.numEntities, sizeof( gentity_t ), &g_clients[0].ps, sizeof( g_clients[0] ) );
			break;
		}
	}
	if ( !e || e->inuse ) {
		trap_Error( "G_Spawn: no free entities" );
	}
	memset( e, 0, sizeof( *e ) );
	e->inuse = qtrue;
	e->s.number = e - g_entities;
	e->r.ownerNum = ENTITYNUM_NONE;
	return e;
}

void G_FreeEntity( gentity_t *e ) {
	trap_UnlinkEntity( e );
	memset( e, 0, sizeof( *e ) );
	e->freetime = level.time;
}

void G_SetOrigin( gentity_t *ent, vec3_t origin ) {
	VectorCopy( origin, ent->s.pos.trBase );
	ent->s.pos.trType = TR_STATIONARY;
	ent->s.pos.trTime = 0;
	ent->s.pos.trDuration = 0;
	VectorClear( ent->s.pos.trDelta );
	VectorCopy( origin, ent->r.currentOrigin );
}

gentity_t *G_TempEntity( vec3_t origin, int event ) {
	gentity_t	*e;
	vec3_t		snapped;

	e = G_Spawn();
	e->s.eType = ET_EVENTS + event;
	Q_strncpyz( e->classname, "tempEntity", 24 );
	e->eventTime = level.time;
	e->freeAfterEvent = qtrue;
	VectorCopy( origin, snapped );
	SnapVector( snapped );
	G_SetOrigin( e, snapped );
	trap_LinkEntity( e );
	return e;
}

void G_SendScores( gentity_t *ent ) {
	char		string[1024];
	char		entry[64];
	int			i, len, count;
	gclient_t	*cl;

	string[0] = 0;
	len = 0;
	count = 0;
	for ( i = 0 ; i < g_maxclients.integer ; i++ ) {
		cl = &g_clients[i];
		if ( cl->connected != 2 ) {
			continue;
		}
		Com_sprintf( entry, sizeof( entry ), " %i %i %i", i, cl->ps.persistant[PERS_SCORE], cl->deaths );
		if ( len + strlen( entry ) >= 980 ) {
			break;
		}
		strcpy( string + len, entry );
		len += strlen( entry );
		count++;
	}
	trap_SendServerCommand( ent ? ent - g_entities : -1, va( "scores %i %i %i%s", count,
		level.teamScores[TEAM_RED], level.teamScores[TEAM_BLUE], string ) );
}

// keeps rank, team scores and the leader configstrings current
void G_CalculateRanks( void ) {
	int			i, j, rank, best, second;
	gclient_t	*cl;

	best = second = 0;
	for ( i = 0 ; i < g_maxclients.integer ; i++ ) {
		cl = &g_clients[i];
		if ( cl->connected != 2 || cl->team == TEAM_SPECTATOR ) {
			continue;
		}
		rank = 0;
		for ( j = 0 ; j < g_maxclients.integer ; j++ ) {
			if ( g_clients[j].connected == 2 && g_clients[j].team != TEAM_SPECTATOR
				&& g_clients[j].ps.persistant[PERS_SCORE] > cl->ps.persistant[PERS_SCORE] ) {
				rank++;
			}
		}
		cl->ps.persistant[PERS_RANK] = rank;
		if ( cl->ps.persistant[PERS_SCORE] > best ) {
			second = best;
			best = cl->ps.persistant[PERS_SCORE];
		} else if ( cl->ps.persistant[PERS_SCORE] > second ) {
			second = cl->ps.persistant[PERS_SCORE];
		}
	}
	if ( TEAM_GAME( g_gametype.integer ) ) {
		best = level.teamScores[TEAM_RED];
		second = level.teamScores[TEAM_BLUE];
	}
	trap_SetConfigstring( CS_SCORES1, va( "%i", best ) );
	trap_SetConfigstring( CS_SCORES2, va( "%i", second ) );
}

// career stats are gathered up and sent once a frame, so a MOAB cannot flood anyone
void G_Stat( gentity_t *ent, int stat, int amount ) {
	if ( !ent->client || ent->client->isBot ) {
		return;
	}
	if ( stat == ST_BESTSTREAK ) {
		if ( amount > ent->client->stat[stat] ) {
			ent->client->stat[stat] = amount;
		}
	} else {
		ent->client->stat[stat] += amount;
	}
}

static void G_SendStats( void ) {
	char	msg[256];
	int		i, k, any;

	for ( i = 0 ; i < g_maxclients.integer ; i++ ) {
		if ( g_clients[i].connected != 2 ) {
			continue;
		}
		any = 0;
		Q_strncpyz( msg, "st", sizeof( msg ) );
		for ( k = 0 ; k < NUM_STATS ; k++ ) {
			any |= g_clients[i].stat[k];
			Q_strcat( msg, sizeof( msg ), va( " %i", g_clients[i].stat[k] ) );
		}
		if ( any ) {
			trap_SendServerCommand( i, msg );
			memset( g_clients[i].stat, 0, sizeof( g_clients[i].stat ) );
		}
	}
}

void G_EndMatch( const char *reason ) {
	int		i, won, winner;

	// the winning team, or whoever has the most points
	winner = level.teamScores[TEAM_RED] > level.teamScores[TEAM_BLUE] ? TEAM_RED
		: level.teamScores[TEAM_BLUE] > level.teamScores[TEAM_RED] ? TEAM_BLUE : -1;
	for ( i = 0 ; i < g_maxclients.integer ; i++ ) {
		if ( g_clients[i].connected == 2 && g_clients[i].team != TEAM_SPECTATOR ) {
			won = TEAM_GAME( g_gametype.integer ) ? g_clients[i].team == winner
				: g_clients[i].ps.persistant[PERS_RANK] == 0;
			G_GiveXP( &g_entities[i], won ? XP_MATCH + XP_WIN : XP_MATCH, won ? "Victory" : "Match Complete" );
			G_Stat( &g_entities[i], ST_MATCHES, 1 );
			G_Stat( &g_entities[i], ST_WINS, won ? 1 : 0 );
		}
	}

	// print first: reason may live in a va() buffer that gets reused below
	if ( trap_Cvar_VariableIntegerValue( "dedicated" ) ) {
		G_Printf( "Match over: %s\n", reason );
	}
	level.intermission = level.time;
	G_ClearStreakObjects();
	trap_SetConfigstring( CS_INTERMISSION, reason );
	// everyone watches the last kill before the scoreboard, if it just happened
	level.finalHold = 0;
	if ( level.killTime && level.time - level.killTime <= 1500 ) {
		level.finalHold = 5000;
		trap_SendServerCommand( -1, va( "fk %i %i %i %i", level.killAttacker, level.killVictim,
			level.killMod, level.time - level.killTime ) );
	}
	for ( i = 0 ; i < g_maxclients.integer ; i++ ) {
		if ( g_clients[i].connected == 2 ) {
			g_clients[i].ps.pm_type = PM_INTERMISSION;
			g_entities[i].takedamage = qfalse;
		}
	}
	G_SendScores( NULL );
}

static void G_NewMatch( void ) {
	int		i;

	level.intermission = 0;
	level.winKill = qfalse;
	level.killTime = 0;
	level.teamScores[TEAM_RED] = level.teamScores[TEAM_BLUE] = 0;
	level.startTime = level.time;
	trap_SetConfigstring( CS_LEVEL_START_TIME, va( "%i", level.startTime ) );
	trap_SetConfigstring( CS_INTERMISSION, "" );
	G_SndReset();
	for ( i = 0 ; i < g_maxclients.integer ; i++ ) {
		if ( g_clients[i].connected != 2 ) {
			continue;
		}
		g_clients[i].ps.persistant[PERS_SCORE] = 0;
		g_clients[i].ps.persistant[PERS_GG_KILLS] = 0;
		g_clients[i].deaths = 0;
		g_clients[i].streak = 0;
		memset( g_clients[i].held, 0, sizeof( g_clients[i].held ) );
		g_clients[i].botStreakTime = 0;
		G_SendStreaks( &g_entities[i], -1 );
		if ( g_clients[i].team != TEAM_SPECTATOR ) {
			ClientSpawn( &g_entities[i] );
		}
	}
	G_CalculateRanks();
}

static void G_CheckExitRules( void ) {
	int			i;
	gclient_t	*cl;

	if ( level.intermission ) {
		if ( level.time - level.intermission > 10000 + level.finalHold ) {
			G_NewMatch();
		}
		return;
	}
	if ( g_gametype.integer == GT_SND ) {
		return;		// rounds decide it, see g_snd.c
	}
	if ( g_gametype.integer == GT_GUNGAME ) {
		for ( i = 0 ; i < g_maxclients.integer ; i++ ) {
			cl = &g_clients[i];
			if ( cl->connected == 2 && cl->ps.persistant[PERS_SCORE] >= NUM_GG_LEVELS ) {
				G_EndMatch( va( "%s^7 wins", cl->name ) );
				return;
			}
		}
	} else if ( g_fraglimit.integer > 0 ) {
		if ( g_gametype.integer == GT_TEAM ) {
			if ( level.teamScores[TEAM_RED] >= g_fraglimit.integer ) {
				G_EndMatch( "Red team wins" );
				return;
			}
			if ( level.teamScores[TEAM_BLUE] >= g_fraglimit.integer ) {
				G_EndMatch( "Blue team wins" );
				return;
			}
		} else {
			for ( i = 0 ; i < g_maxclients.integer ; i++ ) {
				cl = &g_clients[i];
				if ( cl->connected == 2 && cl->ps.persistant[PERS_SCORE] >= g_fraglimit.integer ) {
					G_EndMatch( va( "%s^7 wins", cl->name ) );
					return;
				}
			}
		}
	}
	if ( g_timelimit.integer > 0 && level.time - level.startTime >= g_timelimit.integer * 60000 ) {
		G_EndMatch( "Time limit hit" );
	}
}

// Snapshots only hold what a player could see. When the match is about to end,
// send everyone to everyone so the final kill cam has the whole story.
static void G_FinalCamVisibility( void ) {
	int			i, best;
	qboolean	near_;

	best = level.teamScores[TEAM_RED] > level.teamScores[TEAM_BLUE]
		? level.teamScores[TEAM_RED] : level.teamScores[TEAM_BLUE];
	for ( i = 0 ; !TEAM_GAME( g_gametype.integer ) && i < g_maxclients.integer ; i++ ) {
		if ( g_clients[i].connected == 2 && g_clients[i].ps.persistant[PERS_SCORE] > best ) {
			best = g_clients[i].ps.persistant[PERS_SCORE];
		}
	}
	near_ = level.intermission || level.moabTime
		|| ( g_timelimit.integer > 0 && level.time - level.startTime >= g_timelimit.integer * 60000 - 8000 );
	if ( g_gametype.integer == GT_GUNGAME ) {
		near_ = near_ || best >= NUM_GG_LEVELS - 2;
	} else {
		near_ = near_ || ( g_fraglimit.integer > 0 && best >= g_fraglimit.integer - 3 );
	}
	for ( i = 0 ; i < g_maxclients.integer ; i++ ) {
		if ( !g_entities[i].inuse ) {
			continue;
		}
		if ( near_ ) {
			g_entities[i].r.svFlags |= SVF_BROADCAST;
		} else {
			g_entities[i].r.svFlags &= ~SVF_BROADCAST;
		}
	}
}

static void G_RunFrame( int levelTime ) {
	int			i;
	gentity_t	*ent;

	level.framenum++;
	level.previousTime = level.time;
	level.time = levelTime;
	G_UpdateCvars();

	for ( i = 0 ; i < level.numEntities ; i++ ) {
		ent = &g_entities[i];
		if ( !ent->inuse ) {
			continue;
		}
		if ( ent->s.event && level.time - ent->eventTime > EVENT_VALID_MSEC ) {
			ent->s.event = 0;
			if ( ent->client ) {
				ent->client->ps.externalEvent = 0;
			}
		}
		if ( ent->freeAfterEvent ) {
			if ( level.time - ent->eventTime > EVENT_VALID_MSEC ) {
				G_FreeEntity( ent );
			}
			continue;
		}
		if ( i < MAX_CLIENTS ) {
			if ( ent->client->connected == 2 && ent->client->isBot ) {
				G_BotThink( ent );
				ClientThink_real( ent );
			}
			continue;
		}
		if ( ent->s.eType == ET_MISSILE ) {
			G_RunMissile( ent );
			continue;
		}
		if ( ent->nextthink && ent->nextthink <= level.time && ent->think ) {
			ent->nextthink = 0;
			ent->think( ent );
		}
	}

	G_StreakFrame();
	G_SndFrame();
	G_SendStats();

	for ( i = 0 ; i < g_maxclients.integer ; i++ ) {
		if ( g_entities[i].inuse && g_clients[i].connected == 2 ) {
			ClientEndFrame( &g_entities[i] );
		}
	}

	if ( level.time >= level.nextBotCheck ) {
		level.nextBotCheck = level.time + 400;
		G_CheckBots();
	}
	G_CheckExitRules();
	G_FinalCamVisibility();
}

static qboolean ConsoleCommand( void ) {
	return qfalse;
}
