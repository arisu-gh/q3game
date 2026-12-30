// Killstreaks: air strike, attack helicopter, AC-130 and MOAB.
#include "g_local.h"

#define HELI_TIME		30000
#define GUNSHIP_TIME	30000
#define MOAB_FALL		4000

static const int	shipCooldown[NUM_SHIP_GUNS] = { 2600, 600, 110 };
static const int	shipDelay[NUM_SHIP_GUNS] = { 700, 450, 250 };
static const int	shipDamage[NUM_SHIP_GUNS] = { 240, 115, 45 };
static const int	shipRadius[NUM_SHIP_GUNS] = { 340, 180, 85 };

// where aircraft fly, worked out from the map's navigation nodes
void G_InitStreaks( void ) {
	int			i;
	float		minz, ceiling, d, far_;
	vec3_t		sum, end, delta;
	trace_t		tr;

	VectorClear( sum );
	minz = 0;
	ceiling = 0;
	for ( i = 0 ; i < level.numNodes ; i++ ) {
		VectorAdd( sum, level.nodeOrigin[i], sum );
		if ( !i || level.nodeOrigin[i][2] < minz ) {
			minz = level.nodeOrigin[i][2];
		}
		VectorCopy( level.nodeOrigin[i], end );
		end[2] += 4000;
		trap_Trace( &tr, level.nodeOrigin[i], NULL, NULL, end, ENTITYNUM_NONE, CONTENTS_SOLID );
		if ( !tr.startsolid && tr.endpos[2] > ceiling ) {
			ceiling = tr.endpos[2];
		}
	}
	if ( level.numNodes ) {
		VectorScale( sum, 1.0f / level.numNodes, level.mapCenter );
	}
	far_ = 0;
	for ( i = 0 ; i < level.numNodes ; i++ ) {
		VectorSubtract( level.nodeOrigin[i], level.mapCenter, delta );
		delta[2] = 0;
		d = VectorLength( delta );
		if ( d > far_ ) {
			far_ = d;
		}
	}
	level.mapRadius = far_ * 0.45f;
	if ( level.mapRadius < 300 ) {
		level.mapRadius = 300;
	}
	level.airHeight = ceiling > minz + 300 ? ceiling - 40 : minz + 700;
}

void G_SendStreaks( gentity_t *ent, int earned ) {
	gclient_t	*cl = ent->client;

	if ( cl->isBot || cl->connected != 2 ) {
		return;
	}
	trap_SendServerCommand( ent - g_entities, va( "ks %i %i %i %i %i %i", cl->held[0], cl->held[1],
		cl->held[2], cl->held[3], earned, cl->streak ) );
}

// streaks saved in the player's config from earlier matches
void G_LoadStreaks( gentity_t *ent ) {
	char		userinfo[MAX_INFO_STRING];
	const char	*s;
	int			i, n;

	if ( ent->client->isBot ) {
		return;
	}
	trap_GetUserinfo( ent - g_entities, userinfo, sizeof( userinfo ) );
	s = Info_ValueForKey( userinfo, "hl_streaks" );
	for ( i = 0 ; i < NUM_STREAKS ; i++ ) {
		while ( *s == ' ' ) {
			s++;
		}
		n = atoi( s );
		ent->client->held[i] = n < 0 ? 0 : n > MAX_HELD ? MAX_HELD : n;
		while ( *s && *s != ' ' ) {
			s++;
		}
	}
	G_SendStreaks( ent, -1 );
}

void G_StreakKill( gentity_t *attacker ) {
	gclient_t	*cl = attacker->client;
	int			i, earned;

	if ( !cl || cl->connected != 2 || g_gametype.integer == GT_GUNGAME ) {
		return;
	}
	cl->streak++;
	earned = -1;
	for ( i = 0 ; i < NUM_STREAKS ; i++ ) {
		if ( cl->streak % STREAK_CYCLE == bg_streakKills[i] % STREAK_CYCLE && cl->held[i] < MAX_HELD ) {
			cl->held[i]++;
			earned = i;
		}
	}
	G_SendStreaks( attacker, earned );
}

static gentity_t *FindObject( const char *name ) {
	int		i;

	for ( i = MAX_CLIENTS ; i < level.numEntities ; i++ ) {
		if ( g_entities[i].inuse && !Q_stricmp( g_entities[i].classname, name ) ) {
			return &g_entities[i];
		}
	}
	return NULL;
}

static qboolean IsEnemy( gentity_t *owner, gentity_t *o ) {
	return o != owner && o->inuse && o->health > 0 && o->client->team != TEAM_SPECTATOR && !G_OnSameTeam( owner, o );
}

// tell each side what is coming
static void Announce( gentity_t *owner, const char *what ) {
	int		i;

	for ( i = 0 ; i < g_maxclients.integer ; i++ ) {
		if ( g_clients[i].connected != 2 || g_clients[i].isBot ) {
			continue;
		}
		trap_SendServerCommand( i, va( "air \"%s %s\" %i", &g_entities[i] == owner || G_OnSameTeam( owner, &g_entities[i] )
			? "Friendly" : "Enemy", what, &g_entities[i] == owner || G_OnSameTeam( owner, &g_entities[i] ) ) );
	}
}

static gentity_t *SpawnProp( const char *name, int prop, const vec3_t origin, float yaw ) {
	gentity_t	*e;
	vec3_t		org;

	e = G_Spawn();
	Q_strncpyz( e->classname, name, sizeof( e->classname ) );
	e->s.eType = ET_GENERAL;
	e->s.modelindex = prop;
	e->r.svFlags = SVF_BROADCAST;
	VectorCopy( origin, org );
	G_SetOrigin( e, org );
	e->s.apos.trBase[YAW] = yaw;
	trap_LinkEntity( e );
	return e;
}

// ---------------- air strike ----------------

static void BombRun( gentity_t *self ) {
	vec3_t		top, bottom, hit;
	trace_t		tr;
	float		along;

	if ( !self->parent->inuse ) {
		G_FreeEntity( self );
		return;
	}
	along = ( self->s.time - 3 ) * 135.0f + 67;
	VectorMA( self->s.origin2, along, self->s.angles2, top );
	top[0] += crandom() * 30;
	top[1] += crandom() * 30;
	top[2] = level.airHeight;
	VectorCopy( top, bottom );
	bottom[2] -= 4000;
	trap_Trace( &tr, top, NULL, NULL, bottom, ENTITYNUM_NONE, CONTENTS_SOLID );
	VectorCopy( tr.endpos, hit );
	hit[2] += 8;
	G_Explosion( hit, self->parent, 220, 300, MOD_BFG_SPLASH );
	if ( ++self->s.time >= 7 ) {
		G_FreeEntity( self );
		return;
	}
	self->nextthink = level.time + 140;
}

static void AirStrike( gentity_t *ent, const vec3_t target, float yaw ) {
	gentity_t	*run, *jet;
	vec3_t		dir, start, angles;

	VectorSet( angles, 0, yaw, 0 );
	AngleVectors( angles, dir, NULL, NULL );

	run = G_Spawn();
	Q_strncpyz( run->classname, "airstrike", sizeof( run->classname ) );
	run->parent = ent;
	VectorCopy( target, run->s.origin2 );
	VectorCopy( dir, run->s.angles2 );
	run->think = BombRun;
	run->nextthink = level.time + 1800;

	VectorMA( target, -3600, dir, start );
	start[2] = level.airHeight - 30;
	jet = SpawnProp( "jet", PROP_JET, start, yaw );
	jet->s.pos.trType = TR_LINEAR;
	jet->s.pos.trTime = level.time;
	VectorScale( dir, 2000, jet->s.pos.trDelta );
	jet->think = G_FreeEntity;
	jet->nextthink = level.time + 3600;
}

// ---------------- attack helicopter ----------------

static void HeliThink( gentity_t *self ) {
	gentity_t	*owner = self->parent, *o, *best, *ev;
	vec3_t		pos, eye, aim, dir, end;
	trace_t		tr;
	float		age, a, radius, d, bestD;
	int			i;

	age = level.time - self->s.time;
	if ( !owner->inuse || age > HELI_TIME ) {
		G_FreeEntity( self );
		return;
	}
	a = age * 0.00024f;
	radius = level.mapRadius;
	if ( age < 2500 ) {
		radius *= 1.0f + ( 2500 - age ) / 1200.0f;
	} else if ( age > HELI_TIME - 2500 ) {
		radius *= 1.0f + ( age - HELI_TIME + 2500 ) / 1200.0f;
	}
	pos[0] = level.mapCenter[0] + cos( a ) * radius;
	pos[1] = level.mapCenter[1] + sin( a ) * radius;
	pos[2] = level.airHeight - 90 + sin( age * 0.0021f ) * 14;
	VectorCopy( pos, self->s.pos.trBase );
	VectorCopy( pos, self->r.currentOrigin );
	self->s.apos.trBase[YAW] = a * 180 / M_PI + 90;
	trap_LinkEntity( self );
	self->nextthink = level.time + 1;

	if ( level.time < self->explodeTime ) {
		return;
	}
	VectorCopy( pos, eye );
	eye[2] -= 24;
	best = NULL;
	bestD = 1e9;
	for ( i = 0 ; i < g_maxclients.integer ; i++ ) {
		o = &g_entities[i];
		if ( !IsEnemy( owner, o ) || o->client->gunshipEnd ) {
			continue;
		}
		VectorCopy( o->r.currentOrigin, aim );
		aim[2] += 16;
		trap_Trace( &tr, eye, NULL, NULL, aim, self->s.number, CONTENTS_SOLID );
		d = Distance( eye, aim );
		if ( tr.fraction == 1.0f && d < bestD ) {
			best = o;
			bestD = d;
		}
	}
	if ( !best ) {
		self->explodeTime = level.time + 400;
		return;
	}
	VectorCopy( best->r.currentOrigin, aim );
	aim[0] += crandom() * 36;
	aim[1] += crandom() * 36;
	aim[2] += crandom() * 30;
	VectorSubtract( aim, eye, dir );
	VectorNormalize( dir );
	VectorMA( eye, 4096, dir, end );
	trap_Trace( &tr, eye, NULL, NULL, end, self->s.number, MASK_SHOT );
	o = &g_entities[tr.entityNum];
	if ( o->client && o->takedamage ) {
		ev = G_TempEntity( tr.endpos, EV_BULLET_HIT_FLESH );
		ev->s.eventParm = o->s.number;
		G_Damage( o, self, owner, dir, 24, MOD_ROCKET_SPLASH );
	} else {
		ev = G_TempEntity( tr.endpos, EV_BULLET_HIT_WALL );
		ev->s.eventParm = DirToByte( tr.plane.normal );
	}
	ev->s.otherEntityNum = self->s.number;
	ev->s.weapon = WP_LMG;
	ev->r.svFlags |= SVF_BROADCAST;
	// bursts of eight
	self->s.time2 = ( self->s.time2 + 1 ) % 8;
	self->explodeTime = level.time + ( self->s.time2 ? 100 : 900 );
}

static void Helicopter( gentity_t *ent ) {
	gentity_t	*h;
	vec3_t		start;

	VectorCopy( level.mapCenter, start );
	start[0] += level.mapRadius * 3;
	start[2] = level.airHeight - 90;
	h = SpawnProp( "heli", PROP_HELI, start, 90 );
	h->parent = ent;
	h->s.time = level.time;
	h->explodeTime = level.time + 3000;
	h->think = HeliThink;
	h->nextthink = level.time + 1;
}

// ---------------- AC-130 ----------------

static void SetView( gentity_t *ent, const vec3_t angle ) {
	int		i;

	for ( i = 0 ; i < 3 ; i++ ) {
		ent->client->ps.delta_angles[i] = ANGLE2SHORT( angle[i] ) - ent->client->cmd.angles[i];
		ent->client->ps.viewangles[i] = angle[i];
	}
}

static void GunshipPosition( vec3_t out ) {
	float	a = level.time * 0.00016f;

	out[0] = level.mapCenter[0] + cos( a ) * level.mapRadius;
	out[1] = level.mapCenter[1] + sin( a ) * level.mapRadius;
	out[2] = level.airHeight;
}

static void Gunship( gentity_t *ent ) {
	gclient_t	*cl = ent->client;
	vec3_t		pos, dir, angles;

	cl->gunshipEnd = level.time + GUNSHIP_TIME;
	cl->gunshipNext = level.time + 800;
	VectorCopy( cl->ps.viewangles, cl->gunshipReturn );
	cl->ps.stats[STAT_FLAGS] |= FLAG_GUNSHIP;
	cl->ps.ammo[HL_GUNSHIP_TIME] = GUNSHIP_TIME / 1000;
	VectorClear( cl->ps.velocity );
	GunshipPosition( pos );
	VectorCopy( pos, cl->ps.grapplePoint );
	VectorSubtract( level.mapCenter, pos, dir );
	vectoangles( dir, angles );
	angles[PITCH] = AngleNormalize180( angles[PITCH] );
	angles[ROLL] = 0;
	SetView( ent, angles );
}

void G_EndGunship( gentity_t *ent ) {
	gclient_t	*cl = ent->client;

	if ( !cl || !cl->gunshipEnd ) {
		return;
	}
	cl->gunshipEnd = 0;
	cl->ps.stats[STAT_FLAGS] &= ~FLAG_GUNSHIP;
	cl->ps.ammo[HL_GUNSHIP_TIME] = 0;
	cl->lastHurt = level.time;
	SetView( ent, cl->gunshipReturn );
}

static void ShellThink( gentity_t *self ) {
	if ( self->parent->inuse ) {
		G_Explosion( self->r.currentOrigin, self->parent, shipDamage[self->s.time], shipRadius[self->s.time], MOD_PLASMA_SPLASH );
	}
	G_FreeEntity( self );
}

static void GunshipFire( gentity_t *ent ) {
	gclient_t	*cl = ent->client;
	gentity_t	*shell;
	vec3_t		forward, end;
	trace_t		tr;
	int			gun;

	gun = cl->cmd.weapon - 1;
	if ( gun < 0 || gun >= NUM_SHIP_GUNS ) {
		gun = GUN_105;
	}
	cl->gunshipNext = level.time + shipCooldown[gun];
	AngleVectors( cl->ps.viewangles, forward, NULL, NULL );
	if ( gun == GUN_25 ) {
		forward[0] += crandom() * 0.02f;
		forward[1] += crandom() * 0.02f;
		VectorNormalize( forward );
	}
	VectorMA( cl->ps.grapplePoint, 8192, forward, end );
	trap_Trace( &tr, cl->ps.grapplePoint, NULL, NULL, end, ent - g_entities, MASK_SHOT );

	shell = G_Spawn();
	Q_strncpyz( shell->classname, "shell", sizeof( shell->classname ) );
	shell->parent = ent;
	VectorMA( tr.endpos, 8, tr.plane.normal, shell->r.currentOrigin );
	shell->s.time = gun;
	shell->think = ShellThink;
	shell->nextthink = level.time + shipDelay[gun];
	trap_SendServerCommand( ent - g_entities, va( "acfire %i %i", gun, shipCooldown[gun] ) );
}

// ---------------- use and upkeep ----------------

void G_UseStreak( gentity_t *ent, int streak ) {
	gclient_t	*cl = ent->client;
	gentity_t	*o;
	vec3_t		eye, forward, end, target;
	trace_t		tr;
	float		yaw;
	int			i, n;

	if ( streak < 0 || streak >= NUM_STREAKS || cl->held[streak] <= 0 || ent->health <= 0 || cl->gunshipEnd
		|| cl->team == TEAM_SPECTATOR || level.intermission || g_gametype.integer == GT_GUNGAME ) {
		return;
	}
	if ( ( streak == STREAK_HELI && FindObject( "heli" ) ) || ( streak == STREAK_MOAB && level.moabTime ) ) {
		if ( !cl->isBot ) {
			trap_SendServerCommand( ent - g_entities, "cp \"Airspace is busy\"" );
		}
		return;
	}
	if ( streak == STREAK_GUNSHIP ) {
		for ( i = 0 ; i < g_maxclients.integer ; i++ ) {
			if ( g_clients[i].connected == 2 && g_clients[i].gunshipEnd ) {
				trap_SendServerCommand( ent - g_entities, "cp \"Airspace is busy\"" );
				return;
			}
		}
	}

	switch ( streak ) {
	case STREAK_AIRSTRIKE:
		yaw = cl->ps.viewangles[YAW];
		if ( cl->isBot ) {
			// call it on somebody
			n = rand() % g_maxclients.integer;
			for ( i = 0 ; i < g_maxclients.integer ; i++ ) {
				o = &g_entities[( n + i ) % g_maxclients.integer];
				if ( IsEnemy( ent, o ) ) {
					break;
				}
			}
			if ( i == g_maxclients.integer ) {
				return;
			}
			VectorCopy( o->r.currentOrigin, target );
		} else {
			// wherever the crosshair is
			VectorCopy( cl->ps.origin, eye );
			eye[2] += cl->ps.viewheight;
			AngleVectors( cl->ps.viewangles, forward, NULL, NULL );
			VectorMA( eye, 8192, forward, end );
			trap_Trace( &tr, eye, NULL, NULL, end, ent - g_entities, MASK_SHOT );
			VectorCopy( tr.endpos, target );
		}
		AirStrike( ent, target, yaw );
		Announce( ent, "air strike inbound" );
		break;
	case STREAK_HELI:
		Helicopter( ent );
		Announce( ent, "attack helicopter inbound" );
		break;
	case STREAK_GUNSHIP:
		Gunship( ent );
		Announce( ent, "AC-130 overhead" );
		break;
	case STREAK_MOAB:
		level.moabTime = level.time + MOAB_FALL;
		level.moabOwner = ent - g_entities;
		Announce( ent, "MOAB incoming" );
		trap_SendServerCommand( -1, va( "moab %i", level.moabTime ) );
		break;
	}
	cl->held[streak]--;
	G_SendStreaks( ent, -1 );
}

static void DetonateMoab( void ) {
	gentity_t	*owner = &g_entities[level.moabOwner];
	int			i;

	level.moabTime = 0;
	if ( !owner->inuse || owner->client->team == TEAM_SPECTATOR ) {
		return;
	}
	for ( i = 0 ; i < g_maxclients.integer ; i++ ) {
		if ( IsEnemy( owner, &g_entities[i] ) ) {
			G_Damage( &g_entities[i], owner, owner, NULL, 10000, MOD_NAIL );
		}
	}
}

void G_StreakFrame( void ) {
	gentity_t	*ent;
	gclient_t	*cl;
	int			i;

	if ( level.intermission ) {
		return;
	}
	if ( level.moabTime && level.time >= level.moabTime ) {
		DetonateMoab();
	}
	for ( i = 0 ; i < g_maxclients.integer ; i++ ) {
		ent = &g_entities[i];
		cl = &g_clients[i];
		if ( !ent->inuse || cl->connected != 2 ) {
			continue;
		}
		if ( cl->isBot && ( cl->held[STREAK_AIRSTRIKE] || cl->held[STREAK_HELI] ) && ent->health > 0 ) {
			if ( !cl->botStreakTime ) {
				cl->botStreakTime = level.time + 2000 + rand() % 4000;
			} else if ( level.time >= cl->botStreakTime ) {
				cl->botStreakTime = 0;
				G_UseStreak( ent, cl->held[STREAK_HELI] && !FindObject( "heli" ) ? STREAK_HELI : STREAK_AIRSTRIKE );
			}
		}
		if ( !cl->gunshipEnd ) {
			continue;
		}
		if ( level.time >= cl->gunshipEnd || ent->health <= 0 ) {
			G_EndGunship( ent );
			continue;
		}
		GunshipPosition( cl->ps.grapplePoint );
		cl->ps.ammo[HL_GUNSHIP_TIME] = ( cl->gunshipEnd - level.time + 999 ) / 1000;
		if ( ( cl->cmd.buttons & BUTTON_ATTACK ) && level.time >= cl->gunshipNext ) {
			GunshipFire( ent );
		}
	}
}

void G_ClearStreakObjects( void ) {
	int			i;
	const char	*n;

	level.moabTime = 0;
	for ( i = MAX_CLIENTS ; i < level.numEntities ; i++ ) {
		n = g_entities[i].classname;
		if ( g_entities[i].inuse && ( !Q_stricmp( n, "heli" ) || !Q_stricmp( n, "jet" ) || !Q_stricmp( n, "airstrike" ) || !Q_stricmp( n, "shell" ) ) ) {
			G_FreeEntity( &g_entities[i] );
		}
	}
	for ( i = 0 ; i < g_maxclients.integer ; i++ ) {
		if ( g_entities[i].inuse ) {
			G_EndGunship( &g_entities[i] );
		}
	}
}
