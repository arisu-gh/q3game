#include "g_local.h"

qboolean G_OnSameTeam( gentity_t *a, gentity_t *b ) {
	if ( !TEAM_GAME( g_gametype.integer ) || !a->client || !b->client ) {
		return qfalse;
	}
	return a->client->team == b->client->team;
}

void G_GiveXP( gentity_t *ent, int amount, const char *reason ) {
	if ( ent->client->isBot || ent->client->connected != 2 || ent->client->team == TEAM_SPECTATOR ) {
		return;
	}
	trap_SendServerCommand( ent - g_entities, va( "xp %i \"%s\"", amount, reason ) );
}

qboolean G_IsStreakMod( int mod ) {
	return mod == MOD_BFG_SPLASH || mod == MOD_ROCKET_SPLASH || mod == MOD_PLASMA_SPLASH || mod == MOD_NAIL;
}

// which gun's challenges a kill counts towards
static int ModWeapon( int mod ) {
	return mod >= MOD_GUN && IS_GUN( mod - MOD_GUN ) ? mod - MOD_GUN : WP_NONE;
}

static void KillXP( gentity_t *self, gentity_t *attacker, int mod ) {
	int			amount;
	const char	*reason;

	if ( attacker == self || G_OnSameTeam( self, attacker ) ) {
		return;
	}
	amount = XP_KILL;
	reason = "Kill";
	if ( mod == MOD_GAUNTLET ) {
		amount += XP_KNIFE;
		reason = "Knife Kill";
	} else if ( self->client->headshot ) {
		amount += XP_HEADSHOT;
		reason = "Headshot";
	}
	G_GiveXP( attacker, amount, reason );
	G_Stat( attacker, ST_KILLS, 1 );
	if ( mod == MOD_GAUNTLET ) {
		G_Stat( attacker, ST_KNIFE, 1 );
	} else if ( self->client->headshot && mod != MOD_CHAINGUN ) {
		G_Stat( attacker, ST_HEADSHOTS, 1 );
	}

	if ( !attacker->client->isBot && ModWeapon( mod ) != WP_NONE ) {
		trap_SendServerCommand( attacker - g_entities, va( "wk %i %i", ModWeapon( mod ),
			self->client->headshot && mod != MOD_CHAINGUN ) );
	}
}

static void ChangeLevel( gentity_t *ent, int delta ) {
	int		*level_ = &ent->client->ps.persistant[PERS_SCORE];

	ent->client->ps.persistant[PERS_GG_KILLS] = 0;
	*level_ += delta;
	if ( *level_ < 0 ) {
		*level_ = 0;
	}
	// the new weapon goes straight into the player's hands
	if ( *level_ < NUM_GG_LEVELS && ent->health > 0 ) {
		GiveLoadout( ent );
	}
}

// a knife kill takes a level off the victim, and so does killing yourself
static void GunGameKill( gentity_t *self, gentity_t *attacker, int mod ) {
	gclient_t	*cl;

	if ( attacker == self ) {
		ChangeLevel( self, -1 );
		return;
	}
	cl = attacker->client;
	if ( mod == MOD_GAUNTLET ) {
		ChangeLevel( self, -1 );
	}
	// the last level is a single knife kill
	if ( cl->ps.persistant[PERS_SCORE] >= NUM_GG_LEVELS - 1 ) {
		if ( mod == MOD_GAUNTLET ) {
			ChangeLevel( attacker, 1 );
		}
		return;
	}
	if ( ++cl->ps.persistant[PERS_GG_KILLS] >= g_ggKills.integer ) {
		ChangeLevel( attacker, 1 );
	}
}

// remember the kill the final kill cam should show
static void G_NoteKill( gentity_t *victim, gentity_t *attacker, int mod, qboolean wins ) {
	if ( level.winKill ) {
		return;
	}
	level.winKill = wins;
	level.killVictim = victim - g_entities;
	level.killAttacker = attacker - g_entities;
	level.killMod = mod;
	level.killTime = level.time;
}

static void G_Die( gentity_t *self, gentity_t *attacker, int mod ) {
	gentity_t	*ev, *body;
	int			killer, points, limit, *score;

	killer = ( attacker && attacker->client ) ? attacker - g_entities : ENTITYNUM_WORLD;

	ev = G_TempEntity( self->r.currentOrigin, EV_OBITUARY );
	ev->s.eventParm = mod;
	ev->s.otherEntityNum = self - g_entities;
	ev->s.otherEntityNum2 = killer;
	ev->r.svFlags = SVF_BROADCAST;

	// server log only: a listen server would print this over the HUD
	if ( trap_Cvar_VariableIntegerValue( "dedicated" ) ) {
		G_Printf( "Kill: %s -> %s (mod %i)\n", killer == ENTITYNUM_WORLD ? "world" : attacker->client->name, self->client->name, mod );
	}

	if ( !level.intermission && killer != ENTITYNUM_WORLD ) {
		KillXP( self, attacker, mod );
	}

	points = 1;
	if ( killer == ENTITYNUM_WORLD || attacker == self ) {
		points = -1;
		attacker = self;
	} else if ( G_OnSameTeam( self, attacker ) ) {
		points = -1;
	}
	if ( !level.intermission && g_gametype.integer == GT_SND ) {
		// team scores count rounds, so kills only go on the player
		if ( G_SndLive() ) {
			attacker->client->ps.persistant[PERS_SCORE] += points;
			if ( points > 0 ) {
				G_NoteKill( self, attacker, mod, qfalse );
			}
		}
		self->client->deaths++;
	} else if ( !level.intermission && g_gametype.integer == GT_GUNGAME ) {
		GunGameKill( self, attacker, mod );
		if ( attacker != self ) {
			G_NoteKill( self, attacker, mod, attacker->client->ps.persistant[PERS_SCORE] >= NUM_GG_LEVELS );
		}
		self->client->deaths++;
	} else if ( !level.intermission ) {
		score = &attacker->client->ps.persistant[PERS_SCORE];
		limit = g_fraglimit.integer;
		if ( g_gametype.integer == GT_TEAM ) {
			score = &level.teamScores[attacker->client->team];
		}
		attacker->client->ps.persistant[PERS_SCORE] += points;
		if ( g_gametype.integer == GT_TEAM ) {
			level.teamScores[attacker->client->team] += points;
		}
		if ( points > 0 ) {
			G_NoteKill( self, attacker, mod, limit > 0 && *score >= limit );
		}
		self->client->deaths++;
	}
	self->client->streak = 0;
	if ( !level.intermission ) {
		G_Stat( self, ST_DEATHS, 1 );
	}
	// streak kills count towards the streak too
	if ( !level.intermission && attacker != self && !G_OnSameTeam( self, attacker ) ) {
		G_StreakKill( attacker );
	}
	G_SendStreaks( self, -1 );
	self->client->ps.persistant[PERS_KILLED]++;
	// there is no kill cam for air support, so no reason to wait
	self->client->lastKiller = attacker == self || G_IsStreakMod( mod ) ? -1 : killer;
	self->client->ps.persistant[PERS_ATTACKER] = killer;

	// leave a body behind that stays after the player respawns
	body = G_Spawn();
	Q_strncpyz( body->classname, "body", 24 );
	body->s = self->s;
	body->s.number = body - g_entities;
	body->s.eType = ET_PLAYER;
	body->s.eFlags = EF_DEAD;
	body->s.event = 0;
	body->s.powerups = 0;
	body->s.time = level.time;		// drives the fall animation
	body->s.clientNum = self - g_entities;
	VectorCopy( self->client->ps.viewangles, body->s.apos.trBase );
	body->s.apos.trType = TR_STATIONARY;
	G_SetOrigin( body, self->client->ps.origin );
	VectorCopy( self->r.mins, body->r.mins );
	VectorCopy( self->r.maxs, body->r.maxs );
	body->r.contents = 0;
	body->think = G_FreeEntity;
	// with one life a round the bodies stay until the next one
	body->nextthink = level.time + ( g_gametype.integer == GT_SND ? 180000 : 6000 );
	trap_LinkEntity( body );

	self->takedamage = qfalse;
	self->r.contents = 0;
	self->health = 0;
	self->client->ps.stats[STAT_HEALTH] = 0;
	self->client->ps.pm_type = PM_DEAD;
	self->client->ps.weapon = WP_NONE;
	self->client->ps.stats[STAT_DEAD_YAW] = self->client->ps.viewangles[YAW];
	self->client->respawnTime = level.time + 1500;
	self->client->damageTaken = 0;
	if ( g_gametype.integer == GT_SND ) {
		self->r.svFlags |= SVF_NOCLIENT;		// the body above is enough
	}
	trap_LinkEntity( self );

	G_CalculateRanks();
	G_SendScores( NULL );
}

void G_Damage( gentity_t *targ, gentity_t *inflictor, gentity_t *attacker, vec3_t dir, int damage, int mod ) {
	gclient_t	*cl;
	vec3_t		kick;

	if ( !targ->takedamage || !targ->client || targ->health <= 0 || level.intermission ) {
		return;
	}
	cl = targ->client;
	if ( attacker && attacker != targ && G_OnSameTeam( targ, attacker ) && !g_friendlyFire.integer ) {
		return;
	}
	// your own air support never hurts you
	if ( attacker == targ && G_IsStreakMod( mod ) ) {
		return;
	}
	if ( attacker == targ && ( mod == MOD_GRENADE_SPLASH || mod == MOD_GUN + WP_RPG ) ) {
		damage /= 2;
	}
	if ( cl->ps.stats[STAT_PERK] == PERK_VEST && mod != MOD_FALLING && mod != MOD_SUICIDE && mod != MOD_NAIL ) {
		damage = damage * 4 / 5;
	}
	if ( damage < 1 ) {
		damage = 1;
	}
	if ( dir && ( mod == MOD_GRENADE_SPLASH || mod == MOD_GUN + WP_RPG ) ) {
		VectorNormalize2( dir, kick );
		VectorMA( cl->ps.velocity, damage * 3.0f, kick, cl->ps.velocity );
		cl->ps.pm_time = 120;
		cl->ps.pm_flags |= PMF_TIME_KNOCKBACK;
	}
	cl->lastHurt = level.time;
	if ( attacker && attacker->client ) {
		cl->damageTaken += damage;
		VectorCopy( attacker->r.currentOrigin, cl->damageFrom );
		if ( attacker != targ ) {
			attacker->client->ps.persistant[PERS_HITS]++;
			// bots turn toward whoever hurt them
			if ( cl->isBot && cl->bot.target < 0 ) {
				VectorCopy( attacker->r.currentOrigin, cl->bot.lastPos );
				cl->bot.lastSeen = level.time;
				cl->bot.target = attacker - g_entities;
				cl->bot.seenTime = level.time;
			}
		}
	}
	targ->health -= damage;
	cl->ps.stats[STAT_HEALTH] = targ->health > 0 ? targ->health : 0;
	if ( targ->health <= 0 ) {
		G_Die( targ, attacker, mod );
	}
}

static qboolean CanDamage( gentity_t *targ, vec3_t origin ) {
	vec3_t	dest;
	trace_t	tr;
	int		i;

	VectorCopy( targ->r.currentOrigin, dest );
	for ( i = 0 ; i < 3 ; i++ ) {
		dest[2] = targ->r.currentOrigin[2] + ( i - 1 ) * 18;
		trap_Trace( &tr, origin, NULL, NULL, dest, ENTITYNUM_NONE, MASK_SOLID );
		if ( tr.fraction == 1.0f ) {
			return qtrue;
		}
	}
	return qfalse;
}

void G_RadiusDamage( vec3_t origin, gentity_t *attacker, float damage, float radius, int mod ) {
	int			i;
	float		dist, points, core;
	gentity_t	*ent;
	vec3_t		dir;

	// frags and rockets keep full force over their inner third
	core = mod == MOD_GRENADE_SPLASH || mod == MOD_GUN + WP_RPG ? radius * 0.35f : 0;

	for ( i = 0 ; i < g_maxclients.integer ; i++ ) {
		ent = &g_entities[i];
		if ( !ent->inuse || !ent->takedamage ) {
			continue;
		}
		VectorSubtract( ent->r.currentOrigin, origin, dir );
		dist = VectorLength( dir );
		if ( dist >= radius || !CanDamage( ent, origin ) ) {
			continue;
		}
		if ( core ) {
			points = dist < core ? damage : damage * ( 1.0f - ( dist - core ) / ( radius - core ) * 0.75f );
		} else {
			points = damage * ( 1.0f - dist / radius * 0.8f );
		}
		dir[2] += 24;
		G_Damage( ent, NULL, attacker, dir, (int)points, mod );
	}
}

/*
Lag compensation: remember where everyone was, and when a human fires,
put other players back where the shooter saw them for the duration of the trace.
*/
void G_StoreHistory( gentity_t *ent ) {
	gclient_t	*cl;
	history_t	*h;

	cl = ent->client;
	cl->historyHead = ( cl->historyHead + 1 ) % HISTORY;
	h = &cl->history[cl->historyHead];
	h->time = level.time;
	VectorCopy( cl->ps.origin, h->origin );
	VectorCopy( ent->r.mins, h->mins );
	VectorCopy( ent->r.maxs, h->maxs );
}

static history_t	saved[MAX_CLIENTS];
static qboolean		moved[MAX_CLIENTS];

static void G_Rewind( gentity_t *shooter, int time ) {
	int			i, k, idx;
	gentity_t	*ent;
	history_t	*older, *newer;
	float		frac;

	memset( moved, 0, sizeof( moved ) );
	if ( shooter->client->isBot ) {
		return;
	}
	if ( time < level.time - 400 ) {
		time = level.time - 400;
	}
	for ( i = 0 ; i < g_maxclients.integer ; i++ ) {
		ent = &g_entities[i];
		if ( ent == shooter || !ent->inuse || !ent->takedamage ) {
			continue;
		}
		newer = NULL;
		older = NULL;
		for ( k = 0 ; k < HISTORY ; k++ ) {
			idx = ( ent->client->historyHead - k + HISTORY ) % HISTORY;
			older = &ent->client->history[idx];
			if ( !older->time ) {
				older = NULL;
				break;
			}
			if ( older->time <= time ) {
				break;
			}
			newer = older;
		}
		if ( !older || !newer ) {
			continue;
		}
		VectorCopy( ent->r.currentOrigin, saved[i].origin );
		VectorCopy( ent->r.mins, saved[i].mins );
		VectorCopy( ent->r.maxs, saved[i].maxs );
		moved[i] = qtrue;
		frac = (float)( time - older->time ) / ( newer->time - older->time );
		for ( k = 0 ; k < 3 ; k++ ) {
			ent->r.currentOrigin[k] = older->origin[k] + frac * ( newer->origin[k] - older->origin[k] );
		}
		VectorCopy( older->mins, ent->r.mins );
		VectorCopy( older->maxs, ent->r.maxs );
		trap_LinkEntity( ent );
	}
}

static void G_Restore( void ) {
	int			i;
	gentity_t	*ent;

	for ( i = 0 ; i < g_maxclients.integer ; i++ ) {
		if ( !moved[i] ) {
			continue;
		}
		ent = &g_entities[i];
		VectorCopy( saved[i].origin, ent->r.currentOrigin );
		// a kill during the rewind already changed contents and bounds
		if ( ent->health > 0 ) {
			VectorCopy( saved[i].mins, ent->r.mins );
			VectorCopy( saved[i].maxs, ent->r.maxs );
		}
		trap_LinkEntity( ent );
	}
}

static int WeaponMod( int weapon ) {
	return weapon == WP_KNIFE ? MOD_GAUNTLET : MOD_GUN + weapon;
}

static void FireBullet( gentity_t *ent, vec3_t muzzle, vec3_t forward, vec3_t right, vec3_t up, float spread, int weapon ) {
	const weaponDef_t	*w;
	trace_t				tr;
	vec3_t				end, dir, normal;
	float				r, a, dist, damage, scale, head, nearRange;
	gentity_t			*hit, *ev;

	w = &bg_weapons[weapon];
	nearRange = w->nearRange;
	if ( BG_Attachment( &ent->client->ps, weapon ) == ATT_SILENCER ) {
		nearRange *= 0.7f;
	}

	r = tan( DEG2RAD( spread ) ) * random();
	a = random() * M_PI * 2;
	VectorMA( forward, cos( a ) * r, right, dir );
	VectorMA( dir, sin( a ) * r, up, dir );
	VectorNormalize( dir );
	VectorMA( muzzle, 8192, dir, end );

	trap_Trace( &tr, muzzle, NULL, NULL, end, ent - g_entities, MASK_SHOT );
	if ( tr.surfaceFlags & SURF_NOIMPACT ) {
		ev = G_TempEntity( tr.endpos, EV_BULLET_HIT_WALL );
		ev->s.otherEntityNum = ent - g_entities;
		ev->s.weapon = weapon;
		ev->s.generic1 = 1;		// tracer only
		return;
	}
	hit = &g_entities[tr.entityNum];

	if ( hit->client && hit->takedamage ) {
		ev = G_TempEntity( tr.endpos, EV_BULLET_HIT_FLESH );
		ev->s.eventParm = hit->s.number;
		dist = tr.fraction * 8192;
		scale = 1.0f;
		if ( dist > w->farRange ) {
			scale = w->farScale;
		} else if ( dist > nearRange ) {
			scale = 1.0f - ( 1.0f - w->farScale ) * ( dist - nearRange ) / ( w->farRange - nearRange );
		}
		// head is the top of the hull; works standing and crouched
		head = hit->r.currentOrigin[2] + hit->r.maxs[2] - 11;
		damage = w->damage * scale;
		hit->client->headshot = tr.endpos[2] >= head;
		if ( hit->client->headshot ) {
			damage *= w->headScale;
		} else if ( weapon == WP_SNIPER && tr.endpos[2] < hit->r.currentOrigin[2] - 4 ) {
			damage = 70;		// legs
		}
		if ( ( w->flags & WF_SCOPE ) && ent->client->ps.stats[STAT_ADS] < 900 ) {
			damage *= 0.7f;
		}
		G_Damage( hit, ent, ent, dir, (int)damage, WeaponMod( weapon ) );
		hit->client->headshot = qfalse;
	} else {
		ev = G_TempEntity( tr.endpos, EV_BULLET_HIT_WALL );
		VectorCopy( tr.plane.normal, normal );
		ev->s.eventParm = DirToByte( normal );
	}
	ev->s.otherEntityNum = ent - g_entities;
	ev->s.weapon = weapon;
}

static void EyeAxis( gentity_t *ent, vec3_t muzzle, vec3_t forward, vec3_t right, vec3_t up ) {
	VectorCopy( ent->client->ps.origin, muzzle );
	muzzle[2] += ent->client->ps.viewheight;
	AngleVectors( ent->client->ps.viewangles, forward, right, up );
}

static void FireRocket( gentity_t *ent );

void FireWeapon( gentity_t *ent ) {
	vec3_t				muzzle, forward, right, up;
	const weaponDef_t	*w;
	float				spread;
	int					i, weapon;

	// a kill can swap the weapon in Gun Game before the last pellet is traced
	weapon = ent->client->ps.weapon;
	w = &bg_weapons[weapon];
	if ( w->flags & WF_ROCKET ) {
		FireRocket( ent );
		return;
	}
	EyeAxis( ent, muzzle, forward, right, up );
	// the bloom from this very shot should not widen it
	i = ent->client->ps.stats[STAT_BLOOM];
	ent->client->ps.stats[STAT_BLOOM] -= (int)( w->kickPitch * 90 ) + 20;
	if ( ent->client->ps.stats[STAT_BLOOM] < 0 ) {
		ent->client->ps.stats[STAT_BLOOM] = 0;
	}
	spread = BG_Spread( &ent->client->ps );
	ent->client->ps.stats[STAT_BLOOM] = i;

	G_Rewind( ent, ent->client->cmd.serverTime );
	for ( i = 0 ; i < w->pellets ; i++ ) {
		FireBullet( ent, muzzle, forward, right, up, spread, weapon );
	}
	G_Restore();
}

void FireMelee( gentity_t *ent ) {
	vec3_t		muzzle, forward, right, up, end;
	vec3_t		mins = { -8, -8, -8 };
	vec3_t		maxs = { 8, 8, 8 };
	trace_t		tr;
	gentity_t	*hit, *ev;

	EyeAxis( ent, muzzle, forward, right, up );
	VectorMA( muzzle, 56, forward, end );
	G_Rewind( ent, ent->client->cmd.serverTime );
	trap_Trace( &tr, muzzle, mins, maxs, end, ent - g_entities, MASK_SHOT );
	hit = &g_entities[tr.entityNum];
	if ( hit->client && hit->takedamage ) {
		ev = G_TempEntity( tr.endpos, EV_BULLET_HIT_FLESH );
		ev->s.eventParm = hit->s.number;
		ev->s.otherEntityNum = ent - g_entities;
		ev->s.weapon = WP_KNIFE;
		G_Damage( hit, ent, ent, forward, bg_weapons[WP_KNIFE].damage, MOD_GAUNTLET );
	}
	G_Restore();
}

// a blast everyone can see and hear
void G_Explosion( vec3_t origin, gentity_t *attacker, int damage, int radius, int mod ) {
	vec3_t		up;
	gentity_t	*ev;

	VectorSet( up, 0, 0, 1 );
	ev = G_TempEntity( origin, EV_MISSILE_MISS );
	ev->s.eventParm = DirToByte( up );
	ev->s.weapon = WP_GRENADE;
	ev->s.generic1 = radius;
	ev->r.svFlags |= SVF_BROADCAST;
	G_RadiusDamage( origin, attacker, damage, radius, mod );
}

static void G_Explode( gentity_t *ent ) {
	vec3_t		origin;

	VectorCopy( ent->r.currentOrigin, origin );
	origin[2] += 4;
	if ( !Q_stricmp( ent->classname, "rocket" ) ) {
		G_Explosion( origin, ent->parent, bg_weapons[WP_RPG].damage, 320, MOD_GUN + WP_RPG );
	} else if ( !Q_stricmp( ent->classname, "40mm" ) ) {
		G_Explosion( origin, ent->parent, 160, 280, MOD_CHAINGUN );
	} else {
		G_Explosion( origin, ent->parent, bg_weapons[WP_GRENADE].damage, 380, MOD_GRENADE_SPLASH );
	}
	G_FreeEntity( ent );
}

void FireLauncher( gentity_t *ent ) {
	gentity_t	*g;
	vec3_t		muzzle, forward, right, up;

	EyeAxis( ent, muzzle, forward, right, up );
	g = G_Spawn();
	Q_strncpyz( g->classname, "40mm", 24 );
	g->s.eType = ET_MISSILE;
	g->s.weapon = WP_GRENADE;
	g->parent = ent;
	g->r.ownerNum = ent - g_entities;
	VectorSet( g->r.mins, -2, -2, -2 );
	VectorSet( g->r.maxs, 2, 2, 2 );
	g->explodeTime = level.time + 5000;
	g->s.pos.trType = TR_GRAVITY;
	g->s.pos.trTime = level.time - 25;
	VectorCopy( muzzle, g->s.pos.trBase );
	VectorCopy( muzzle, g->r.currentOrigin );
	VectorScale( forward, 1700, g->s.pos.trDelta );
	g->s.pos.trDelta[2] += 60;
	SnapVector( g->s.pos.trDelta );
	trap_LinkEntity( g );
}

static void FireRocket( gentity_t *ent ) {
	gentity_t	*g;
	vec3_t		muzzle, forward, right, up;

	EyeAxis( ent, muzzle, forward, right, up );
	g = G_Spawn();
	Q_strncpyz( g->classname, "rocket", 24 );
	g->s.eType = ET_MISSILE;
	g->s.weapon = WP_RPG;
	g->parent = ent;
	g->r.ownerNum = ent - g_entities;
	VectorSet( g->r.mins, -2, -2, -2 );
	VectorSet( g->r.maxs, 2, 2, 2 );
	g->explodeTime = level.time + 6000;
	g->s.pos.trType = TR_LINEAR;
	g->s.pos.trTime = level.time - 25;
	VectorCopy( muzzle, g->s.pos.trBase );
	VectorCopy( muzzle, g->r.currentOrigin );
	VectorScale( forward, 1900, g->s.pos.trDelta );
	SnapVector( g->s.pos.trDelta );
	trap_LinkEntity( g );
}

void ThrowGrenade( gentity_t *ent ) {
	gentity_t	*g;
	vec3_t		muzzle, forward, right, up, mins, maxs;
	trace_t		tr;

	EyeAxis( ent, muzzle, forward, right, up );
	g = G_Spawn();
	Q_strncpyz( g->classname, "frag", 24 );
	g->s.eType = ET_MISSILE;
	g->s.weapon = WP_GRENADE;
	g->parent = ent;
	g->r.ownerNum = ent - g_entities;
	VectorSet( mins, -3, -3, -3 );
	VectorSet( maxs, 3, 3, 3 );
	VectorCopy( mins, g->r.mins );
	VectorCopy( maxs, g->r.maxs );
	g->explodeTime = level.time + 2600;

	// do not let the grenade start inside a wall
	{
		vec3_t	start;

		VectorMA( muzzle, 20, forward, start );
		trap_Trace( &tr, muzzle, mins, maxs, start, ent - g_entities, MASK_SOLID );
		g->s.pos.trType = TR_GRAVITY;
		g->s.pos.trTime = level.time - 25;
		VectorCopy( tr.endpos, g->s.pos.trBase );
		VectorCopy( tr.endpos, g->r.currentOrigin );
	}
	VectorScale( forward, 750, g->s.pos.trDelta );
	g->s.pos.trDelta[2] += 160;
	SnapVector( g->s.pos.trDelta );
	trap_LinkEntity( g );
}

void G_RunMissile( gentity_t *ent ) {
	vec3_t		origin, velocity;
	trace_t		tr;
	float		dot;
	int			hitTime;
	gentity_t	*ev;

	if ( level.time >= ent->explodeTime ) {
		G_Explode( ent );
		return;
	}
	if ( ent->s.pos.trType == TR_STATIONARY ) {
		return;
	}
	BG_EvaluateTrajectory( &ent->s.pos, level.time, origin );
	trap_Trace( &tr, ent->r.currentOrigin, ent->r.mins, ent->r.maxs, origin, ent->r.ownerNum, MASK_SHOT );
	if ( tr.startsolid ) {
		tr.fraction = 0;
	}
	VectorCopy( tr.endpos, ent->r.currentOrigin );
	trap_LinkEntity( ent );

	if ( tr.fraction == 1.0f ) {
		return;
	}
	// rockets that leave the map are gone
	if ( ( tr.surfaceFlags & SURF_NOIMPACT ) && !Q_stricmp( ent->classname, "rocket" ) ) {
		G_FreeEntity( ent );
		return;
	}
	// launcher rounds go off where they land
	if ( !Q_stricmp( ent->classname, "40mm" ) || !Q_stricmp( ent->classname, "rocket" ) ) {
		VectorAdd( ent->r.currentOrigin, tr.plane.normal, ent->r.currentOrigin );
		G_Explode( ent );
		return;
	}
	// bounce
	hitTime = level.previousTime + ( level.time - level.previousTime ) * tr.fraction;
	BG_EvaluateTrajectoryDelta( &ent->s.pos, hitTime, velocity );
	dot = DotProduct( velocity, tr.plane.normal );
	VectorMA( velocity, -2 * dot, tr.plane.normal, ent->s.pos.trDelta );
	VectorScale( ent->s.pos.trDelta, 0.45f, ent->s.pos.trDelta );
	if ( tr.plane.normal[2] > 0.2f && VectorLength( ent->s.pos.trDelta ) < 60 ) {
		G_SetOrigin( ent, tr.endpos );
		return;
	}
	VectorAdd( ent->r.currentOrigin, tr.plane.normal, ent->r.currentOrigin );
	VectorCopy( ent->r.currentOrigin, ent->s.pos.trBase );
	ent->s.pos.trTime = level.time;
	if ( VectorLength( ent->s.pos.trDelta ) > 100 ) {
		ev = G_TempEntity( ent->r.currentOrigin, EV_GRENADE_BOUNCE );
		ev->s.weapon = WP_GRENADE;
	}
}
