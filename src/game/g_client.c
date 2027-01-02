#include "g_local.h"

static const vec3_t	playerMins = { -15, -15, -24 };
static const vec3_t	playerMaxs = { 15, 15, 32 };

team_t PickTeam( int ignore ) {
	int		i, count[TEAM_NUM_TEAMS];

	memset( count, 0, sizeof( count ) );
	for ( i = 0 ; i < g_maxclients.integer ; i++ ) {
		if ( i != ignore && g_clients[i].connected ) {
			count[g_clients[i].team]++;
		}
	}
	if ( count[TEAM_BLUE] < count[TEAM_RED] ) {
		return TEAM_BLUE;
	}
	if ( count[TEAM_RED] < count[TEAM_BLUE] ) {
		return TEAM_RED;
	}
	return level.teamScores[TEAM_BLUE] < level.teamScores[TEAM_RED] ? TEAM_BLUE : TEAM_RED;
}

void ClientUserinfoChanged( int clientNum ) {
	char		userinfo[MAX_INFO_STRING];
	gclient_t	*cl;
	const char	*s;

	cl = &g_clients[clientNum];
	trap_GetUserinfo( clientNum, userinfo, sizeof( userinfo ) );
	s = Info_ValueForKey( userinfo, "name" );
	Q_strncpyz( cl->name, *s ? s : "Recruit", sizeof( cl->name ) );
	Q_CleanStr( cl->name );
	if ( !cl->isBot ) {
		cl->xp = atoi( Info_ValueForKey( userinfo, "hl_xp" ) );
		cl->prestige = atoi( Info_ValueForKey( userinfo, "hl_prestige" ) );
	}
	trap_SetConfigstring( CS_PLAYERS + clientNum, va( "n\\%s\\t\\%i\\bot\\%i\\x\\%i\\p\\%i",
		cl->name, cl->team, cl->isBot, cl->xp, cl->prestige ) );
}

char *ClientConnect( int clientNum, qboolean firstTime, qboolean isBot ) {
	gclient_t	*cl;

	cl = &g_clients[clientNum];
	memset( cl, 0, sizeof( *cl ) );
	cl->connected = 1;
	cl->isBot = isBot;
	cl->bot.target = -1;
	cl->lastKiller = -1;
	if ( isBot ) {
		// bots get a believable spread of ranks, a few of them prestiged
		cl->xp = rand() % ( BG_XPForRank( NUM_RANKS - 1 ) / 2 );
		cl->prestige = rand() % 5 ? 0 : 1 + rand() % 4;
	}
	cl->team = TEAM_GAME( g_gametype.integer ) ? PickTeam( clientNum ) : TEAM_FREE;
	ClientUserinfoChanged( clientNum );
	if ( firstTime ) {
		trap_SendServerCommand( -1, va( "print \"%s^7 joined\n\"", cl->name ) );
	}
	return NULL;
}

void ClientBegin( int clientNum ) {
	gentity_t	*ent;
	gclient_t	*cl;

	ent = &g_entities[clientNum];
	cl = &g_clients[clientNum];
	ent->client = cl;
	ent->s.number = clientNum;
	ent->inuse = qtrue;
	cl->connected = 2;
	cl->enterTime = level.time;
	ClientSpawn( ent );
	G_CalculateRanks();
	G_SendStreaks( ent, -1 );
}

void ClientDisconnect( int clientNum ) {
	gentity_t	*ent;
	int			i;

	ent = &g_entities[clientNum];
	if ( !g_clients[clientNum].connected ) {
		return;
	}
	G_EndGunship( ent );
	trap_SendServerCommand( -1, va( "print \"%s^7 left\n\"", g_clients[clientNum].name ) );
	trap_UnlinkEntity( ent );
	ent->inuse = qfalse;
	ent->s.eType = ET_GENERAL;
	ent->takedamage = qfalse;
	g_clients[clientNum].connected = 0;
	g_clients[clientNum].isBot = 0;
	g_clients[clientNum].ps.persistant[PERS_TEAM] = TEAM_FREE;
	trap_SetConfigstring( CS_PLAYERS + clientNum, "" );
	for ( i = 0 ; i < MAX_CLIENTS ; i++ ) {
		if ( g_clients[i].bot.target == clientNum ) {
			g_clients[i].bot.target = -1;
		}
	}
	G_CalculateRanks();
}

// a free spot at this team's end
static void SideSpawn( gentity_t *ent, vec3_t origin, vec3_t angles ) {
	int			side, i, j, k, n;
	gentity_t	*o;

	side = G_SndSide( ent->client->team );
	n = level.numSideSpawns[side];
	if ( !n ) {
		return;
	}
	k = rand() % n;
	for ( i = 0 ; i < n ; i++ ) {
		for ( j = 0 ; j < g_maxclients.integer ; j++ ) {
			o = &g_entities[j];
			if ( o != ent && o->inuse && o->health > 0 && Distance( o->r.currentOrigin, level.sideOrigin[side][( k + i ) % n] ) < 64 ) {
				break;
			}
		}
		if ( j == g_maxclients.integer ) {
			break;
		}
	}
	k = ( k + i ) % n;
	VectorCopy( level.sideOrigin[side][k], origin );
	origin[2] += 9;
	angles[YAW] = level.sideAngle[side][k];
}

// pick the spawn point furthest from anyone who would shoot you, with some randomness
static int SelectSpawn( gentity_t *ent ) {
	int			i, j, best, second;
	float		d, nearest, bestD, secondD;
	vec3_t		delta;
	gentity_t	*o;

	best = second = 0;
	bestD = secondD = -1;
	for ( i = 0 ; i < level.numSpawns ; i++ ) {
		nearest = 100000;
		for ( j = 0 ; j < g_maxclients.integer ; j++ ) {
			o = &g_entities[j];
			if ( o == ent || !o->inuse || o->health <= 0 || o->client->team == TEAM_SPECTATOR ) {
				continue;
			}
			VectorSubtract( o->r.currentOrigin, level.spawnOrigin[i], delta );
			d = VectorLength( delta );
			if ( d < 64 ) {
				d = -1000;		// occupied
			} else if ( G_OnSameTeam( ent, o ) ) {
				continue;
			}
			if ( d < nearest ) {
				nearest = d;
			}
		}
		if ( nearest > 1400 ) {
			nearest = 1400;
		}
		nearest += random() * 500;
		if ( nearest > bestD ) {
			second = best;
			secondD = bestD;
			best = i;
			bestD = nearest;
		} else if ( nearest > secondD ) {
			second = i;
			secondD = nearest;
		}
	}
	return ( secondD > 0 && random() < 0.3f ) ? second : best;
}

static void SetViewAngle( gentity_t *ent, vec3_t angle ) {
	int		i;

	for ( i = 0 ; i < 3 ; i++ ) {
		ent->client->ps.delta_angles[i] = ANGLE2SHORT( angle[i] ) - ent->client->cmd.angles[i];
	}
	VectorCopy( angle, ent->s.angles );
	VectorCopy( angle, ent->client->ps.viewangles );
}

// Gun Game: a knife and whatever the current level hands out
static void GiveLevelWeapon( gentity_t *ent ) {
	gclient_t	*cl;
	int			level_, w;

	cl = ent->client;
	level_ = cl->ps.persistant[PERS_SCORE];
	if ( level_ < 0 ) level_ = 0;
	if ( level_ >= NUM_GG_LEVELS ) level_ = NUM_GG_LEVELS - 1;
	w = bg_ggLadder[level_];

	cl->ps.stats[STAT_PRIMARY] = w;
	cl->ps.stats[STAT_SECONDARY] = w;
	cl->ps.stats[STAT_PERK] = NUM_PERKS;		// none
	memset( cl->ps.ammo, 0, HL_ATT_PRI * sizeof( cl->ps.ammo[0] ) );
	*BG_Clip( &cl->ps, w ) = bg_weapons[w].mag;
	cl->ps.stats[STAT_RESERVE_PRI] = cl->ps.stats[STAT_RESERVE_SEC] = bg_weapons[w].reserve;
	cl->ps.stats[STAT_GRENADES] = 0;
	cl->ps.stats[STAT_BLOOM] = 0;
	for ( level_ = HL_ATT_PRI ; level_ <= HL_GL_AMMO ; level_++ ) {
		cl->ps.ammo[level_] = 0;
	}
	// one knife kill to go: make it a gold one
	if ( w == WP_KNIFE ) {
		cl->ps.ammo[HL_CAMOS] = CAMO_GOLD;
	}
	cl->ps.weapon = w;
	cl->ps.weaponstate = WEAPON_RAISING;
	cl->ps.weaponTime = 250;
}

// bots show off the odd attachment and camo
static void BotKit( loadout_t *l ) {
	int		i, a, w;

	l->primary = rand() % NUM_PRIMARIES;
	l->secondary = rand() % NUM_SECONDARIES;
	l->perk = rand() % NUM_PERKS;
	for ( i = 0 ; i < 2 ; i++ ) {
		w = i ? bg_secondaries[l->secondary] : bg_primaries[l->primary];
		a = rand() % NUM_ATTACHMENTS;
		l->att[i] = a != ATT_LAUNCHER && rand() % 2 && BG_AttachKills( w, a ) > 0 ? a : ATT_NONE;
		l->camo[i] = rand() % 3 ? 0 : 1 + rand() % ( NUM_CAMOS - 1 );
	}
}

void GiveLoadout( gentity_t *ent ) {
	gclient_t			*cl;
	char				userinfo[MAX_INFO_STRING];
	loadout_t			l;
	int					i, weapon, reserve;

	cl = ent->client;
	if ( g_gametype.integer == GT_GUNGAME ) {
		GiveLevelWeapon( ent );
		return;
	}
	if ( cl->isBot ) {
		BotKit( &l );
	} else {
		trap_GetUserinfo( ent - g_entities, userinfo, sizeof( userinfo ) );
		BG_ParseLoadout( Info_ValueForKey( userinfo, "hl_loadout" ), &l );
		// a gun not yet earned falls back to the starter
		if ( !BG_Unlocked( bg_primaries[l.primary], atoi( Info_ValueForKey( userinfo, "hl_xp" ) ) ) ) {
			l.primary = 0;
			l.att[0] = l.camo[0] = 0;
		}
		if ( !BG_Unlocked( bg_secondaries[l.secondary], atoi( Info_ValueForKey( userinfo, "hl_xp" ) ) ) ) {
			l.secondary = 0;
			l.att[1] = l.camo[1] = 0;
		}
	}
	cl->ps.stats[STAT_PRIMARY] = bg_primaries[l.primary];
	cl->ps.stats[STAT_SECONDARY] = bg_secondaries[l.secondary];
	cl->ps.stats[STAT_PERK] = l.perk;
	cl->ps.ammo[HL_ATT_PRI] = l.att[0];
	cl->ps.ammo[HL_ATT_SEC] = l.att[1];
	cl->ps.ammo[HL_CAMOS] = l.camo[0] | ( l.camo[1] << 8 );
	cl->ps.ammo[HL_GL_AMMO] = l.att[0] == ATT_LAUNCHER ? ( l.perk == PERK_BANDOLIER ? 3 : 2 ) : 0;
	for ( i = 0 ; i < 2 ; i++ ) {
		weapon = i ? bg_secondaries[l.secondary] : bg_primaries[l.primary];
		reserve = bg_weapons[weapon].reserve * ( l.perk == PERK_BANDOLIER ? 2 : 1 );
		if ( l.att[i] == ATT_EXTMAG ) {
			reserve += reserve / 4;
		}
		cl->ps.ammo[i ? HL_CLIP_SEC : HL_CLIP_PRI] = BG_MagSize( weapon, l.att[i] );
		cl->ps.stats[i ? STAT_RESERVE_SEC : STAT_RESERVE_PRI] = reserve;
	}
	cl->ps.stats[STAT_GRENADES] = l.perk == PERK_BANDOLIER ? 4 : 2;
	cl->ps.weapon = cl->ps.stats[STAT_PRIMARY];
	cl->ps.weaponstate = WEAPON_RAISING;
	cl->ps.weaponTime = 250;
}

void ClientSpawn( gentity_t *ent ) {
	gclient_t	*cl;
	int			i, spawn, flags, hits, spawnCount, eventSequence;
	int			persistant[MAX_PERSISTANT];
	vec3_t		origin, angles;
	usercmd_t	cmd;

	cl = ent->client;
	spawn = SelectSpawn( ent );
	ent->r.svFlags &= ~SVF_NOCLIENT;

	// wipe the player state but keep scores
	for ( i = 0 ; i < MAX_PERSISTANT ; i++ ) {
		persistant[i] = cl->ps.persistant[i];
	}
	flags = cl->ps.eFlags & EF_TELEPORT_BIT;
	hits = cl->ps.persistant[PERS_HITS];
	spawnCount = cl->ps.persistant[PERS_SPAWN_COUNT];
	eventSequence = cl->ps.eventSequence;
	cmd = cl->cmd;
	memset( &cl->ps, 0, sizeof( cl->ps ) );
	for ( i = 0 ; i < MAX_PERSISTANT ; i++ ) {
		cl->ps.persistant[i] = persistant[i];
	}
	cl->ps.persistant[PERS_HITS] = hits;
	cl->ps.persistant[PERS_SPAWN_COUNT] = spawnCount + 1;
	cl->ps.persistant[PERS_TEAM] = cl->team;
	cl->ps.eventSequence = eventSequence;
	cl->ps.eFlags = flags ^ EF_TELEPORT_BIT;
	cl->ps.clientNum = ent - g_entities;
	cl->ps.commandTime = level.time - 100;
	cl->ps.groundEntityNum = ENTITYNUM_NONE;
	cl->historyHead = 0;
	memset( cl->history, 0, sizeof( cl->history ) );
	cl->damageTaken = 0;
	cl->regenTime = 0;

	ent->s.number = ent - g_entities;
	ent->r.ownerNum = ENTITYNUM_NONE;
	Q_strncpyz( ent->classname, "player", 24 );
	VectorCopy( playerMins, ent->r.mins );
	VectorCopy( playerMaxs, ent->r.maxs );

	VectorCopy( level.spawnOrigin[spawn], origin );
	origin[2] += 9;
	VectorClear( angles );
	angles[YAW] = level.spawnAngle[spawn];
	// each side has its own end of the map in Search and Destroy
	if ( g_gametype.integer == GT_SND && cl->team != TEAM_SPECTATOR ) {
		SideSpawn( ent, origin, angles );
	}

	trap_UnlinkEntity( ent );

	if ( cl->team == TEAM_SPECTATOR ) {
		cl->ps.pm_type = PM_SPECTATOR;
		cl->ps.speed = 400;
		ent->health = cl->ps.stats[STAT_HEALTH] = BASE_HEALTH;
		ent->takedamage = qfalse;
		ent->r.contents = 0;
		VectorCopy( origin, cl->ps.origin );
		SetViewAngle( ent, angles );
		return;
	}

	ent->takedamage = qtrue;
	ent->r.contents = CONTENTS_BODY;
	ent->health = cl->ps.stats[STAT_HEALTH] = cl->ps.stats[STAT_MAX_HEALTH] = BASE_HEALTH;
	cl->ps.gravity = g_gravity.integer;
	GiveLoadout( ent );
	cl->ps.ammo[HL_STAMINA] = STAMINA_MAX;
	cl->ps.speed = g_speed.integer;
	if ( cl->ps.stats[STAT_PERK] == PERK_LIGHTWEIGHT ) {
		cl->ps.speed = cl->ps.speed * 11 / 10;
	}
	VectorCopy( origin, cl->ps.origin );
	VectorCopy( origin, ent->r.currentOrigin );
	cl->ps.pm_flags |= PMF_RESPAWNED;
	cl->respawnTime = level.time;
	SetViewAngle( ent, angles );
	cl->bot.target = -1;
	cl->bot.pathLen = 0;
	cl->bot.yaw = angles[YAW];
	cl->bot.pitch = 0;
	trap_LinkEntity( ent );

	if ( G_SndMustWait() ) {
		ent->health = cl->ps.stats[STAT_HEALTH] = 0;
		ent->takedamage = qfalse;
		ent->r.contents = 0;
		ent->r.svFlags |= SVF_NOCLIENT;
		cl->ps.weapon = WP_NONE;
		cl->ps.pm_type = PM_DEAD;
		cl->lastKiller = -1;
	}

	if ( level.intermission ) {
		cl->ps.pm_type = PM_INTERMISSION;
	}
}

static void ClientEvents( gentity_t *ent, int oldEventSequence ) {
	int		i, event, damage;
	vec3_t	up;

	if ( oldEventSequence < ent->client->ps.eventSequence - MAX_PS_EVENTS ) {
		oldEventSequence = ent->client->ps.eventSequence - MAX_PS_EVENTS;
	}
	for ( i = oldEventSequence ; i < ent->client->ps.eventSequence ; i++ ) {
		event = ent->client->ps.events[i & ( MAX_PS_EVENTS - 1 )];
		switch ( event ) {
		case EV_FALL_MEDIUM:
		case EV_FALL_FAR:
			damage = event == EV_FALL_FAR ? 30 : 10;
			VectorSet( up, 0, 0, 1 );
			G_Damage( ent, NULL, NULL, up, damage, MOD_FALLING );
			break;
		case EV_FIRE_WEAPON:
			FireWeapon( ent );
			break;
		case EV_MELEE:
			FireMelee( ent );
			break;
		case EV_THROW:
			ThrowGrenade( ent );
			break;
		case EV_USE_ITEM0:
			FireLauncher( ent );
			break;
		default:
			break;
		}
	}
}

void ClientThink_real( gentity_t *ent ) {
	gclient_t	*cl;
	pmove_t		pm;
	int			msec, oldEventSequence;
	usercmd_t	*ucmd;

	cl = ent->client;
	if ( cl->connected != 2 ) {
		return;
	}
	ucmd = &cl->cmd;

	if ( ucmd->serverTime > level.time + 200 ) {
		ucmd->serverTime = level.time + 200;
	}
	if ( ucmd->serverTime < level.time - 1000 ) {
		ucmd->serverTime = level.time - 1000;
	}
	msec = ucmd->serverTime - cl->ps.commandTime;
	if ( msec < 1 ) {
		return;
	}

	if ( level.intermission ) {
		cl->ps.pm_type = PM_INTERMISSION;
		cl->oldButtons = ucmd->buttons;
		return;
	}

	if ( cl->team == TEAM_SPECTATOR ) {
		cl->ps.pm_type = PM_SPECTATOR;
	} else if ( cl->ps.stats[STAT_HEALTH] <= 0 ) {
		cl->ps.pm_type = PM_DEAD;
		// respawn on a fresh click, or automatically after a few seconds. Someone
		// who was killed by another player gets long enough to watch the kill cam
		// no respawn while still on the AC-130's guns
		if ( !cl->gunshipEnd && g_gametype.integer != GT_SND && ( ( level.time > cl->respawnTime && ( ucmd->buttons & BUTTON_ATTACK ) && !( cl->oldButtons & BUTTON_ATTACK ) )
			|| level.time > cl->respawnTime + ( !cl->isBot && cl->lastKiller >= 0 ? 4500 : 3000 ) ) ) {
			ClientSpawn( ent );
			return;
		}
	} else {
		cl->ps.pm_type = PM_NORMAL;
	}

	oldEventSequence = cl->ps.eventSequence;

	memset( &pm, 0, sizeof( pm ) );
	pm.ps = &cl->ps;
	pm.cmd = *ucmd;
	pm.tracemask = cl->ps.pm_type == PM_DEAD ? ( MASK_PLAYERSOLID & ~CONTENTS_BODY ) : MASK_PLAYERSOLID;
	if ( cl->team == TEAM_SPECTATOR ) {
		pm.tracemask = MASK_PLAYERSOLID & ~CONTENTS_BODY;
	}
	pm.trace = trap_Trace;
	pm.pointcontents = trap_PointContents;
	Pmove( &pm );

	BG_PlayerStateToEntityState( &cl->ps, &ent->s, qtrue );
	if ( cl->ps.eventSequence != oldEventSequence ) {
		ent->eventTime = level.time;
	}
	VectorCopy( ent->s.pos.trBase, ent->r.currentOrigin );
	VectorCopy( pm.mins, ent->r.mins );
	VectorCopy( pm.maxs, ent->r.maxs );

	if ( cl->team != TEAM_SPECTATOR ) {
		trap_LinkEntity( ent );
		ClientEvents( ent, oldEventSequence );
	}
	// link again: the origin may have been used by lag compensation
	VectorCopy( cl->ps.origin, ent->r.currentOrigin );
	cl->oldButtons = ucmd->buttons;
}

void ClientEndFrame( gentity_t *ent ) {
	gclient_t	*cl;
	vec3_t		dir, angles;

	cl = ent->client;
	if ( cl->team == TEAM_SPECTATOR ) {
		return;
	}

	// health regeneration after a few quiet seconds
	if ( ent->health > 0 && ent->health < BASE_HEALTH && level.time - cl->lastHurt > 4500 && !level.intermission ) {
		if ( level.time >= cl->regenTime ) {
			cl->regenTime = level.time + 40;
			ent->health += 2;
			if ( ent->health > BASE_HEALTH ) {
				ent->health = BASE_HEALTH;
			}
		}
	}
	cl->ps.stats[STAT_HEALTH] = ent->health;

	// damage direction feedback
	if ( cl->damageTaken && cl->ps.pm_type != PM_DEAD ) {
		VectorSubtract( cl->damageFrom, cl->ps.origin, dir );
		vectoangles( dir, angles );
		cl->ps.damagePitch = 0;
		cl->ps.damageYaw = (int)( angles[YAW] / 360.0 * 256 ) & 255;
		cl->ps.damageCount = cl->damageTaken > 255 ? 255 : cl->damageTaken;
		cl->ps.damageEvent++;
		cl->damageTaken = 0;
	}

	BG_PlayerStateToEntityState( &cl->ps, &ent->s, qtrue );
	G_StoreHistory( ent );
}

void SetTeam( gentity_t *ent, team_t team ) {
	gclient_t	*cl;
	int			num;

	cl = ent->client;
	num = ent - g_entities;
	if ( cl->team == team ) {
		return;
	}
	if ( cl->team != TEAM_SPECTATOR && ent->health > 0 ) {
		ent->health = 0;
	}
	G_EndGunship( ent );
	cl->streak = 0;
	cl->team = team;
	cl->ps.persistant[PERS_SCORE] = 0;
	cl->deaths = 0;
	ClientUserinfoChanged( num );
	ClientSpawn( ent );
	trap_SendServerCommand( -1, va( "print \"%s^7 joined %s\n\"", cl->name,
		team == TEAM_RED ? "red" : team == TEAM_BLUE ? "blue" : team == TEAM_SPECTATOR ? "the spectators" : "the fight" ) );
	G_CalculateRanks();
}

static char *ConcatArgs( int start ) {
	static char	line[256];
	char		arg[256];
	int			i, c;

	line[0] = 0;
	c = trap_Argc();
	for ( i = start ; i < c ; i++ ) {
		trap_Argv( i, arg, sizeof( arg ) );
		Q_strcat( line, 150, arg );
		if ( i != c - 1 ) {
			Q_strcat( line, 150, " " );
		}
	}
	return line;
}

void ClientCommand( int clientNum ) {
	gentity_t	*ent;
	char		cmd[64], arg[64];
	char		*text;
	int			i;
	qboolean	teamOnly;

	ent = &g_entities[clientNum];
	if ( ent->client->connected != 2 ) {
		return;
	}
	trap_Argv( 0, cmd, sizeof( cmd ) );

	if ( !Q_stricmp( cmd, "say" ) || !Q_stricmp( cmd, "say_team" ) ) {
		teamOnly = !Q_stricmp( cmd, "say_team" ) && TEAM_GAME( g_gametype.integer );
		text = ConcatArgs( 1 );
		for ( i = 0 ; text[i] ; i++ ) {
			if ( text[i] == '"' ) {
				text[i] = '\'';
			}
		}
		for ( i = 0 ; i < g_maxclients.integer ; i++ ) {
			if ( g_clients[i].connected == 2 && ( !teamOnly || g_clients[i].team == ent->client->team ) ) {
				trap_SendServerCommand( i, va( "chat \"%s^7: ^2%s\"", ent->client->name, text ) );
			}
		}
	} else if ( !Q_stricmp( cmd, "streak" ) ) {
		trap_Argv( 1, arg, sizeof( arg ) );
		G_UseStreak( ent, atoi( arg ) - 1 );
	} else if ( !Q_stricmp( cmd, "givestreaks" ) && trap_Cvar_VariableIntegerValue( "sv_cheats" ) ) {
		for ( i = 0 ; i < NUM_STREAKS ; i++ ) {
			ent->client->held[i]++;
		}
		G_SendStreaks( ent, -1 );
	} else if ( !Q_stricmp( cmd, "score" ) ) {
		G_SendScores( ent );
	} else if ( !Q_stricmp( cmd, "setviewpos" ) && trap_Cvar_VariableIntegerValue( "sv_cheats" ) ) {
		// x y z yaw [pitch], for framing screenshots
		vec3_t	angles;
		int		i;

		for ( i = 0 ; i < 3 ; i++ ) {
			trap_Argv( i + 1, arg, sizeof( arg ) );
			ent->client->ps.origin[i] = atof( arg );
		}
		VectorClear( ent->client->ps.velocity );
		trap_Argv( 4, arg, sizeof( arg ) );
		VectorSet( angles, 0, atof( arg ), 0 );
		trap_Argv( 5, arg, sizeof( arg ) );
		angles[PITCH] = atof( arg );
		for ( i = 0 ; i < 3 ; i++ ) {
			ent->client->ps.delta_angles[i] = ANGLE2SHORT( angles[i] ) - ent->client->cmd.angles[i];
		}
	} else if ( !Q_stricmp( cmd, "team" ) ) {
		trap_Argv( 1, arg, sizeof( arg ) );
		if ( arg[0] == 's' ) {
			SetTeam( ent, TEAM_SPECTATOR );
		} else if ( !TEAM_GAME( g_gametype.integer ) ) {
			SetTeam( ent, TEAM_FREE );
		} else if ( arg[0] == 'r' ) {
			SetTeam( ent, TEAM_RED );
		} else if ( arg[0] == 'b' ) {
			SetTeam( ent, TEAM_BLUE );
		} else {
			SetTeam( ent, PickTeam( clientNum ) );
		}
	} else if ( !Q_stricmp( cmd, "kill" ) ) {
		if ( ent->health > 0 && ent->client->team != TEAM_SPECTATOR && !level.intermission ) {
			G_Damage( ent, ent, ent, NULL, 1000, MOD_SUICIDE );
		}
	} else {
		trap_SendServerCommand( clientNum, va( "print \"unknown cmd %s\n\"", cmd ) );
	}
}
