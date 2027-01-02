// Search and Destroy: one life a round. Attackers carry a bomb to site A or B
// and set it off; defenders stop them. Sides swap every few rounds.
#include "g_local.h"

#define PLANT_MSEC		5000
#define DEFUSE_MSEC		7000
#define BOMB_MSEC		45000
#define OVER_MSEC		6000
#define JOIN_GRACE		10000	// late joiners still spawn this long into a round
#define SITE_HALF		104			// square, a little larger than the painted outline
#define DEFUSE_RADIUS	72

vmCvar_t	g_sndRounds, g_sndTime, g_sndSwap;

static struct {
	int			state, timer, roundStart, round;
	int			attack;				// which team is on offence
	int			carrier;			// client with the bomb, -1 if nobody
	int			site;				// planted at, else the one the bots are going for
	gentity_t	*bomb;				// lying on the ground or planted
	vec3_t		bombPos;
} snd;

static int Other( int team ) {
	return team == TEAM_RED ? TEAM_BLUE : TEAM_RED;
}

static void Publish( void ) {
	vec3_t	p;

	VectorClear( p );
	if ( snd.bomb ) {
		VectorCopy( snd.bombPos, p );
	}
	trap_SetConfigstring( CS_SND, va( "%i %i %i %i %i %i %i %i %i %i", snd.state, snd.timer, snd.attack,
		snd.carrier, snd.site, snd.round, snd.bomb != NULL, (int)p[0], (int)p[1], (int)p[2] ) );
}

static void Say( const char *text ) {
	trap_SendServerCommand( -1, va( "cp \"%s\"", text ) );
}

static void RemoveBomb( void ) {
	if ( snd.bomb ) {
		G_FreeEntity( snd.bomb );
		snd.bomb = NULL;
	}
}

static void PlaceBomb( const vec3_t from ) {
	trace_t		tr;
	vec3_t		start, end;

	RemoveBomb();
	VectorCopy( from, start );
	VectorCopy( from, end );
	end[2] -= 256;
	trap_Trace( &tr, start, NULL, NULL, end, ENTITYNUM_NONE, CONTENTS_SOLID );
	VectorCopy( tr.endpos, snd.bombPos );
	snd.bomb = G_Spawn();
	Q_strncpyz( snd.bomb->classname, "bomb", sizeof( snd.bomb->classname ) );
	snd.bomb->s.eType = ET_GENERAL;
	snd.bomb->s.modelindex = PROP_BOMB;
	snd.bomb->r.svFlags = SVF_BROADCAST;
	G_SetOrigin( snd.bomb, snd.bombPos );
	trap_LinkEntity( snd.bomb );
}

void G_SndReset( void ) {
	trap_Cvar_Register( &g_sndRounds, "hl_sndRounds", "6", CVAR_SERVERINFO | CVAR_ARCHIVE );
	trap_Cvar_Register( &g_sndTime, "hl_sndTime", "120", CVAR_ARCHIVE );
	trap_Cvar_Register( &g_sndSwap, "hl_sndSwap", "3", CVAR_ARCHIVE );
	RemoveBomb();
	memset( &snd, 0, sizeof( snd ) );
	snd.attack = TEAM_RED;
	snd.carrier = -1;
	snd.timer = level.time + 3000;		// give everyone a moment to join
	if ( g_gametype.integer == GT_SND ) {
		trap_SetConfigstring( CS_SND_SITES, va( "%i %i %i %i %i %i",
			(int)level.siteOrigin[0][0], (int)level.siteOrigin[0][1], (int)level.siteOrigin[0][2],
			(int)level.siteOrigin[1][0], (int)level.siteOrigin[1][1], (int)level.siteOrigin[1][2] ) );
		Publish();
	}
}

// 0 for the attackers' end of the map, 1 for the defenders'
int G_SndSide( int team ) {
	return team == snd.attack ? 0 : 1;
}

// is a kill worth points right now
qboolean G_SndLive( void ) {
	return snd.state != SND_OVER;
}

// someone who turns up in the middle of a round waits for the next one
qboolean G_SndMustWait( void ) {
	if ( g_gametype.integer != GT_SND ) {
		return qfalse;
	}
	return snd.state == SND_PLANTED || snd.state == SND_OVER
		|| ( snd.state == SND_PLAY && level.time - snd.roundStart > JOIN_GRACE );
}

static qboolean Alive( int i ) {
	return g_entities[i].inuse && g_clients[i].connected == 2 && g_clients[i].team != TEAM_SPECTATOR
		&& g_entities[i].health > 0;
}

static void GiveBomb( void ) {
	int		i, n, humans, list[MAX_CLIENTS], count;

	count = humans = 0;
	for ( i = 0 ; i < g_maxclients.integer ; i++ ) {
		if ( Alive( i ) && g_clients[i].team == snd.attack ) {
			list[count++] = i;
			humans += !g_clients[i].isBot;
		}
	}
	snd.carrier = -1;
	if ( !count ) {
		return;
	}
	n = list[rand() % count];
	// a person on the attacking side always gets it
	if ( humans ) {
		for ( i = 0 ; i < count ; i++ ) {
			if ( !g_clients[list[i]].isBot ) {
				n = list[i];
				break;
			}
		}
	}
	snd.carrier = n;
}

static void StartRound( void ) {
	int			i;
	gentity_t	*ent;

	G_ClearStreakObjects();
	RemoveBomb();
	for ( i = MAX_CLIENTS ; i < level.numEntities ; i++ ) {
		if ( g_entities[i].inuse && !Q_stricmp( g_entities[i].classname, "body" ) ) {
			G_FreeEntity( &g_entities[i] );
		}
	}
	if ( snd.round && g_sndSwap.integer > 0 && snd.round % g_sndSwap.integer == 0 ) {
		snd.attack = Other( snd.attack );
		Say( "Switching sides" );
	}
	snd.round++;
	snd.state = SND_PLAY;
	snd.roundStart = level.time;
	snd.timer = level.time + ( g_sndTime.integer < 30 ? 30 : g_sndTime.integer ) * 1000;
	snd.site = rand() & 1;
	for ( i = 0 ; i < g_maxclients.integer ; i++ ) {
		ent = &g_entities[i];
		g_clients[i].useStart = 0;
		if ( g_clients[i].connected == 2 && g_clients[i].team != TEAM_SPECTATOR ) {
			ent->health = 0;		// so nobody blocks a spawn point
		}
	}
	for ( i = 0 ; i < g_maxclients.integer ; i++ ) {
		if ( g_clients[i].connected == 2 && g_clients[i].team != TEAM_SPECTATOR ) {
			ClientSpawn( &g_entities[i] );
		}
	}
	GiveBomb();
	Publish();
}

static void RoundWin( int team, const char *why ) {
	level.teamScores[team]++;
	if ( trap_Cvar_VariableIntegerValue( "dedicated" ) ) {
		G_Printf( "SND: round %i to %s (%s), %i-%i\n", snd.round, team == TEAM_RED ? "red" : "blue", why,
		level.teamScores[TEAM_RED], level.teamScores[TEAM_BLUE] );
	}
	snd.state = SND_OVER;
	snd.timer = level.time + OVER_MSEC;
	snd.carrier = -1;
	Publish();
	G_CalculateRanks();
	G_SendScores( NULL );
	if ( level.teamScores[team] >= g_sndRounds.integer ) {
		G_EndMatch( team == TEAM_RED ? "Red team wins" : "Blue team wins" );
		return;
	}
	Say( va( "%s take the round  -  %s", team == TEAM_RED ? "Red" : "Blue", why ) );
}

static void Progress( gclient_t *cl, int msec ) {
	if ( !cl->isBot ) {
		trap_SendServerCommand( cl - g_clients, va( "prog %i", msec ) );
	}
}

static void Reward( gentity_t *ent, const char *what ) {
	ent->client->ps.persistant[PERS_SCORE] += 2;
	G_GiveXP( ent, 150, what );
}

// holding the use key to plant or to defuse
static void Use( int i ) {
	gentity_t	*ent = &g_entities[i];
	gclient_t	*cl = &g_clients[i];
	int			k, site, msec;
	float		dx, dy;
	qboolean	can;

	can = Alive( i ) && ( cl->cmd.buttons & BUTTON_USE ) && !( cl->cmd.buttons & BUTTON_ATTACK ) && !cl->gunshipEnd;
	site = -1;
	msec = 0;
	if ( can && snd.state == SND_PLAY && snd.carrier == i && cl->ps.groundEntityNum != ENTITYNUM_NONE ) {
		for ( k = 0 ; k < 2 ; k++ ) {
			dx = cl->ps.origin[0] - level.siteOrigin[k][0];
			dy = cl->ps.origin[1] - level.siteOrigin[k][1];
			if ( fabs( dx ) < SITE_HALF && fabs( dy ) < SITE_HALF && fabs( cl->ps.origin[2] - level.siteOrigin[k][2] ) < 64 ) {
				site = k;
				msec = PLANT_MSEC;
			}
		}
	} else if ( can && snd.state == SND_PLANTED && cl->team != snd.attack
		&& Distance( cl->ps.origin, snd.bombPos ) < DEFUSE_RADIUS ) {
		msec = DEFUSE_MSEC;
	}
	if ( !msec || ( cl->useStart && Distance( cl->ps.origin, cl->useOrigin ) > 24 ) ) {
		if ( cl->useStart ) {
			cl->useStart = 0;
			Progress( cl, 0 );
		}
		return;
	}
	if ( !cl->useStart ) {
		cl->useStart = level.time;
		VectorCopy( cl->ps.origin, cl->useOrigin );
		Progress( cl, msec );
		return;
	}
	if ( level.time - cl->useStart < msec ) {
		return;
	}
	cl->useStart = 0;
	Progress( cl, 0 );
	if ( snd.state == SND_PLAY ) {
		PlaceBomb( cl->ps.origin );
		snd.state = SND_PLANTED;
		snd.site = site;
		snd.timer = level.time + BOMB_MSEC;
		snd.carrier = -1;
		Publish();
		Reward( ent, "Bomb Planted" );
		G_Stat( ent, ST_PLANTS, 1 );
		if ( trap_Cvar_VariableIntegerValue( "dedicated" ) ) {
			G_Printf( "SND: planted at %s\n", site ? "B" : "A" );
		}
		Say( va( "Bomb planted at %s", site ? "B" : "A" ) );
	} else {
		Reward( ent, "Bomb Defused" );
		G_Stat( ent, ST_DEFUSES, 1 );
		RemoveBomb();
		RoundWin( cl->team, "bomb defused" );
	}
}

void G_SndFrame( void ) {
	int		i, alive[TEAM_NUM_TEAMS], members[TEAM_NUM_TEAMS], defend;
	vec3_t	pos;

	if ( g_gametype.integer != GT_SND || level.intermission ) {
		return;
	}
	memset( alive, 0, sizeof( alive ) );
	memset( members, 0, sizeof( members ) );
	for ( i = 0 ; i < g_maxclients.integer ; i++ ) {
		if ( g_clients[i].connected == 2 ) {
			members[g_clients[i].team]++;
			alive[g_clients[i].team] += Alive( i );
		}
	}
	defend = Other( snd.attack );

	if ( snd.state == SND_WAIT || snd.state == SND_OVER ) {
		if ( level.time >= snd.timer && members[TEAM_RED] && members[TEAM_BLUE] ) {
			StartRound();
		}
		return;
	}

	for ( i = 0 ; i < g_maxclients.integer && ( snd.state == SND_PLAY || snd.state == SND_PLANTED ) ; i++ ) {
		if ( g_clients[i].connected == 2 ) {
			Use( i );
		}
	}
	if ( level.intermission || snd.state == SND_OVER ) {
		return;
	}

	if ( snd.state == SND_PLANTED ) {
		if ( level.time >= snd.timer ) {
			VectorCopy( snd.bombPos, pos );
			pos[2] += 16;
			snd.state = SND_OVER;		// the blast itself scores nothing
			G_Explosion( pos, NULL, 600, 900, MOD_GRENADE_SPLASH );
			RemoveBomb();
			RoundWin( snd.attack, "target destroyed" );
		} else if ( !alive[defend] ) {
			RoundWin( snd.attack, "defenders eliminated" );
		}
		return;
	}

	// the bomb falls with whoever was carrying it
	if ( snd.carrier >= 0 && ( !Alive( snd.carrier ) || g_clients[snd.carrier].team != snd.attack ) ) {
		PlaceBomb( g_clients[snd.carrier].ps.origin );
		snd.carrier = -1;
		Publish();
	}
	if ( snd.carrier < 0 && snd.bomb ) {
		for ( i = 0 ; i < g_maxclients.integer ; i++ ) {
			if ( Alive( i ) && g_clients[i].team == snd.attack && Distance( g_clients[i].ps.origin, snd.bombPos ) < 56 ) {
				RemoveBomb();
				snd.carrier = i;
				Publish();
				break;
			}
		}
	}

	if ( !alive[snd.attack] ) {
		RoundWin( defend, "attackers eliminated" );
	} else if ( !alive[defend] ) {
		RoundWin( snd.attack, "defenders eliminated" );
	} else if ( level.time >= snd.timer ) {
		RoundWin( defend, "time ran out" );
	}
}

// what a bot should be doing about the objective
qboolean G_SndBotGoal( gentity_t *ent, vec3_t goal, int *flags ) {
	gclient_t	*cl = ent->client;
	int			num = ent - g_entities;

	*flags = 0;
	if ( g_gametype.integer != GT_SND || ( snd.state != SND_PLAY && snd.state != SND_PLANTED ) ) {
		return qfalse;
	}
	if ( snd.state == SND_PLANTED ) {
		VectorCopy( snd.bombPos, goal );
		goal[2] += 24;
		if ( cl->team != snd.attack ) {
			*flags = SNDBOT_URGENT | SNDBOT_USE;
		}
		return qtrue;
	}
	if ( cl->team != snd.attack ) {
		// half to each site
		VectorCopy( level.siteOrigin[( num / 2 ) & 1], goal );
		return qtrue;
	}
	if ( snd.carrier == num ) {
		VectorCopy( level.siteOrigin[snd.site], goal );
		*flags = SNDBOT_URGENT | SNDBOT_USE;
	} else if ( snd.bomb ) {
		VectorCopy( snd.bombPos, goal );
		goal[2] += 24;
		*flags = SNDBOT_URGENT;
	} else if ( snd.carrier >= 0 && !g_clients[snd.carrier].isBot ) {
		VectorCopy( g_clients[snd.carrier].ps.origin, goal );		// cover the player
	} else {
		VectorCopy( level.siteOrigin[snd.site], goal );
	}
	return qtrue;
}
