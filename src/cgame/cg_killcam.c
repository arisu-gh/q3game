// Kill cam: the client keeps the last few seconds of where everyone was and,
// after a death, plays them back through the killer's eyes.
#include "cg_local.h"

#define KC_FRAMES	180
#define KC_PLAYERS	16
#define KC_STEP		33		// msec between recorded frames
#define KC_DELAY	1200	// death to start of replay
#define KC_BEFORE	3000	// footage before the death
#define KC_AFTER	800		// and after it

typedef struct {
	int		num, weapon, solid, ads, fired, att, camo;
	vec3_t	origin, angles;
} kcPlayer_t;

typedef struct {
	int			time, count;
	kcPlayer_t	p[KC_PLAYERS];
} kcFrame_t;

static kcFrame_t	frames[KC_FRAMES];
static int			head, numFrames, lastSelfMuzzle;
static centity_t	ghosts[MAX_CLIENTS];		// stand-ins with their own walk cycles
static int			lastPlayed;
static float		ads;

static kcFrame_t *Frame( int i ) {		// 0 is the oldest
	return &frames[( head - numFrames + i + KC_FRAMES ) % KC_FRAMES];
}

void CG_KillcamReset( void ) {
	numFrames = 0;
	cg.kcState = KC_OFF;
	cg.kcFinal = qfalse;
}

static void Add( kcFrame_t *f, int num, const vec3_t origin, const vec3_t angles, int weapon, int solid, int aim, int fired, int att, int camo ) {
	kcPlayer_t	*p;

	if ( f->count >= KC_PLAYERS ) {
		return;
	}
	p = &f->p[f->count++];
	p->num = num;
	VectorCopy( origin, p->origin );
	VectorCopy( angles, p->angles );
	p->weapon = weapon;
	p->solid = solid;
	p->ads = aim;
	p->fired = fired;
	p->att = att;
	p->camo = camo;
}

void CG_KillcamRecord( void ) {
	kcFrame_t		*f;
	centity_t		*cent;
	entityState_t	*es;
	playerState_t	*ps;
	int				i, last;

	// while a replay runs the buffer is what is being shown
	if ( cg.kcState == KC_PLAYING ) {
		return;
	}
	last = numFrames ? Frame( numFrames - 1 )->time : 0;
	if ( cg.time < last ) {
		numFrames = 0;
	} else if ( numFrames && cg.time - last < KC_STEP ) {
		return;
	}
	f = &frames[head];
	head = ( head + 1 ) % KC_FRAMES;
	if ( numFrames < KC_FRAMES ) {
		numFrames++;
	}
	f->time = cg.time;
	f->count = 0;

	ps = &cg.predicted;
	if ( ps->stats[STAT_HEALTH] > 0 && ps->persistant[PERS_TEAM] != TEAM_SPECTATOR ) {
		Add( f, ps->clientNum, ps->origin, ps->viewangles, ps->weapon,
			( ( ps->pm_flags & PMF_DUCKED ) ? 16 + 32 : 32 + 32 ) << 16,
			ps->stats[STAT_ADS] > 500, cg.muzzleTime > lastSelfMuzzle,
			BG_Attachment( ps, ps->weapon ), BG_Camo( ps, ps->weapon ) );
		lastSelfMuzzle = cg.muzzleTime;
	}
	for ( i = 0 ; i < cg.snap->numEntities ; i++ ) {
		cent = &cg_entities[cg.snap->entities[i].number];
		es = &cent->currentState;
		if ( es->eType != ET_PLAYER || ( es->eFlags & EF_DEAD ) || es->clientNum == ps->clientNum ) {
			continue;
		}
		Add( f, es->clientNum, cent->lerpOrigin, cent->lerpAngles, es->weapon, es->solid, es->generic1,
			cent->muzzleTime > last, es->modelindex, es->modelindex2 );
	}
}

void CG_KillcamStart( int killer, int mod ) {
	// the final kill cam takes priority
	if ( !cg_killcam.integer || cg.kcFinal || killer < 0 || killer >= MAX_CLIENTS ) {
		return;
	}
	cg.kcVictim = cg.predicted.clientNum;
	cg.kcState = KC_WAITING;
	cg.kcKiller = killer;
	cg.kcMod = mod;
	cg.kcDeath = cg.time;
}

void CG_KillcamFinal( int killer, int victim, int mod, int age ) {
	if ( !cg_killcam.integer || killer < 0 || killer >= MAX_CLIENTS || victim < 0 || victim >= MAX_CLIENTS
		|| age < 0 || age > 2000 ) {
		return;
	}
	cg.kcFinal = qtrue;
	cg.kcState = KC_WAITING;
	cg.kcKiller = killer;
	cg.kcVictim = victim;
	cg.kcMod = mod;
	cg.kcDeath = cg.time - age;
}

qboolean CG_KillcamActive( void ) {
	// the next match has started
	if ( cg.kcFinal && !CG_ConfigString( CS_INTERMISSION )[0] ) {
		cg.kcFinal = qfalse;
		cg.kcState = KC_OFF;
		numFrames = 0;
	}
	if ( cg.kcState == KC_OFF ) {
		return qfalse;
	}
	// respawned (or changed team): back to live
	if ( !cg.kcFinal && ( cg.predicted.stats[STAT_HEALTH] > 0 || cg.predicted.persistant[PERS_TEAM] == TEAM_SPECTATOR
		|| cg.time < cg.kcDeath ) ) {
		cg.kcState = KC_OFF;
		numFrames = 0;
		return qfalse;
	}
	if ( cgs.gametype == GT_SND && !cg.kcFinal && cg.kcState == KC_PLAYING && cg.time - cg.kcStart > 300 ) {
		usercmd_t	cmd;

		trap_GetUserCmd( trap_GetCurrentCmdNumber(), &cmd );
		if ( cmd.buttons & BUTTON_ATTACK ) {
			cg.kcState = KC_OFF;
			numFrames = 0;
			return qfalse;
		}
	}
	if ( cg.kcState == KC_WAITING && cg.time - cg.kcDeath >= ( cg.kcFinal ? KC_AFTER : KC_DELAY ) && numFrames > 1 ) {
		cg.kcState = KC_PLAYING;
		cg.kcStart = cg.time;
		cg.kcFrom = cg.kcDeath - KC_BEFORE;
		if ( cg.kcFrom < Frame( 0 )->time ) {
			cg.kcFrom = Frame( 0 )->time;
		}
		lastPlayed = cg.kcFrom;
		ads = 0;
		memset( ghosts, 0, sizeof( ghosts ) );
		CG_ClearEffects();
	}
	if ( cg.kcState == KC_PLAYING && cg.kcFrom + cg.time - cg.kcStart > cg.kcDeath + KC_AFTER ) {
		cg.kcState = KC_OFF;
		numFrames = 0;
	}
	return cg.kcState == KC_PLAYING;
}

static kcPlayer_t *Find( kcFrame_t *f, int num ) {
	int		i;

	for ( i = 0 ; i < f->count ; i++ ) {
		if ( f->p[i].num == num ) {
			return &f->p[i];
		}
	}
	return NULL;
}

// a player at a replay time, blended between the two nearest frames
static qboolean Sample( int num, int time, kcPlayer_t *out ) {
	kcPlayer_t	*a, *b;
	kcFrame_t	*fa, *fb;
	float		frac;
	int			i, k;

	for ( i = numFrames - 1 ; i > 0 && Frame( i )->time > time ; i-- ) {
	}
	fa = Frame( i );
	fb = Frame( i + 1 < numFrames ? i + 1 : i );
	a = Find( fa, num );
	if ( !a ) {
		return qfalse;
	}
	*out = *a;
	b = Find( fb, num );
	if ( b && fb->time > fa->time && time > fa->time ) {
		frac = (float)( time - fa->time ) / ( fb->time - fa->time );
		if ( frac > 1 ) {
			frac = 1;
		}
		for ( k = 0 ; k < 3 ; k++ ) {
			out->origin[k] = a->origin[k] + frac * ( b->origin[k] - a->origin[k] );
			out->angles[k] = LerpAngle( a->angles[k], b->angles[k], frac );
		}
	}
	return qtrue;
}

// the victim or killer may vanish from the recording: use the last sighting
static qboolean LastSeen( int num, int time, kcPlayer_t *out ) {
	int		i;
	kcPlayer_t	*p;

	for ( i = numFrames - 1 ; i >= 0 ; i-- ) {
		if ( Frame( i )->time <= time && ( p = Find( Frame( i ), num ) ) != NULL ) {
			*out = *p;
			return qtrue;
		}
	}
	return qfalse;
}

static void Ghost( const kcPlayer_t *p, int deadSince ) {
	centity_t	*cent;

	cent = &ghosts[p->num];
	if ( !cent->currentValid ) {
		VectorCopy( p->origin, cent->lastOrigin );
		cent->currentValid = qtrue;
	}
	cent->currentState.eType = ET_PLAYER;
	cent->currentState.number = p->num;
	cent->currentState.clientNum = p->num;
	cent->currentState.weapon = p->weapon;
	cent->currentState.modelindex = p->att;
	cent->currentState.modelindex2 = p->camo;
	cent->currentState.solid = p->solid;
	cent->currentState.eFlags = deadSince ? EF_DEAD : 0;
	cent->currentState.time = deadSince;
	VectorCopy( p->origin, cent->lerpOrigin );
	VectorCopy( p->angles, cent->lerpAngles );
	CG_AddSoldier( cent );
}

// sounds, muzzle flashes and tracers for every shot between two replay times
static void Shots( int from, int to, int killer ) {
	int			i, j;
	kcFrame_t	*f;
	kcPlayer_t	*p;
	vec3_t		forward, up, start, end, zero;
	trace_t		tr;
	sfxHandle_t	sfx;

	VectorClear( zero );
	for ( i = 0 ; i < numFrames ; i++ ) {
		f = Frame( i );
		if ( f->time <= from || f->time > to ) {
			continue;
		}
		for ( j = 0 ; j < f->count ; j++ ) {
			p = &f->p[j];
			if ( !p->fired || p->weapon <= 0 || p->weapon >= WP_GRENADE ) {
				continue;
			}
			sfx = p->att == ATT_SILENCER ? media.silenced[p->weapon] : media.fire_s[p->weapon];
			if ( p->att != ATT_SILENCER ) {
				ghosts[p->num].muzzleTime = cg.time;
			}
			if ( p->num == killer ) {
				if ( p->att != ATT_SILENCER ) {
					cg.kcMuzzle = cg.time;
				}
				cg.kcShot = cg.time;
				trap_S_StartLocalSound( sfx, CHAN_WEAPON );
			} else {
				trap_S_StartSound( p->origin, ENTITYNUM_WORLD, CHAN_WEAPON, sfx );
			}
			if ( p->weapon == WP_KNIFE ) {
				continue;
			}
			AngleVectors( p->angles, forward, NULL, up );
			VectorCopy( p->origin, start );
			start[2] += 22;
			VectorMA( start, 4096, forward, end );
			trap_CM_BoxTrace( &tr, start, end, zero, zero, 0, CONTENTS_SOLID );
			VectorMA( start, 30, forward, start );
			VectorMA( start, -5, up, start );
			CG_Tracer( start, tr.endpos );
		}
	}
}

static void KillerWeapon( int w, int att, int camo ) {
	const weaponData_t	*wd;
	refEntity_t			gun, flash;
	float				a, x, y, z, kick, eye;
	const float			*sight;
	int					i;

	if ( w <= 0 || w >= WP_GRENADE || ( w == WP_SNIPER && ads > 0.9f ) ) {
		return;
	}
	wd = &weaponData[w];
	a = ads * ads * ( 3 - 2 * ads );
	kick = cg.time - cg.kcShot < 120 ? ( 120 - ( cg.time - cg.kcShot ) ) / 120.0f : 0;
	sight = att == ATT_REDDOT ? wd->dot : att == ATT_ACOG ? wd->acog : wd->sight;
	eye = att == ATT_ACOG ? wd->eye - 3 : wd->eye;
	x = wd->hip[0] * ( 1 - a ) + ( eye - sight[0] ) * a - kick;
	y = wd->hip[1] * ( 1 - a );
	z = wd->hip[2] * ( 1 - a ) - sight[1] * a;

	memset( &gun, 0, sizeof( gun ) );
	for ( i = 0 ; i < 3 ; i++ ) {
		gun.origin[i] = cg.refdef.vieworg[i] + cg.refdef.viewaxis[0][i] * x
			+ cg.refdef.viewaxis[1][i] * y + cg.refdef.viewaxis[2][i] * z;
		VectorCopy( cg.refdef.viewaxis[i], gun.axis[i] );
	}
	gun.hModel = media.vweap[w];
	gun.renderfx = RF_DEPTHHACK | RF_FIRST_PERSON | RF_MINLIGHT | RF_LIGHTING_ORIGIN;
	VectorCopy( cg.refdef.vieworg, gun.lightingOrigin );
	CG_AddGun( &gun, w, att, camo, 1 );

	if ( cg.time - cg.kcMuzzle < 45 && w != WP_KNIFE ) {
		memset( &flash, 0, sizeof( flash ) );
		flash.reType = RT_SPRITE;
		VectorMA( gun.origin, wd->muzzle[0] + 1.5f, gun.axis[0], flash.origin );
		VectorMA( flash.origin, wd->muzzle[1], gun.axis[2], flash.origin );
		flash.radius = 3.2f * ( 1 - a * 0.55f );
		flash.rotation = rand() % 360;
		flash.customShader = media.flash;
		flash.renderfx = RF_DEPTHHACK | RF_FIRST_PERSON;
		flash.shaderRGBA[0] = 255;
		flash.shaderRGBA[1] = 215;
		flash.shaderRGBA[2] = 150;
		flash.shaderRGBA[3] = 255;
		trap_R_AddRefEntityToScene( &flash );
	}
}

// behind and above whoever was hit, pulled in if a wall is in the way
static void VictimView( const kcPlayer_t *v ) {
	vec3_t		angles, forward, from, to, mins, maxs;
	trace_t		tr;

	VectorClear( angles );
	angles[YAW] = v->angles[YAW];
	AngleVectors( angles, forward, NULL, NULL );
	VectorCopy( v->origin, from );
	from[2] += 24;
	VectorMA( from, -170, forward, to );
	to[2] += 110;
	VectorSet( mins, -6, -6, -6 );
	VectorSet( maxs, 6, 6, 6 );
	trap_CM_BoxTrace( &tr, from, to, mins, maxs, 0, CONTENTS_SOLID );
	VectorCopy( tr.endpos, cg.refdef.vieworg );
	VectorSubtract( v->origin, tr.endpos, forward );
	vectoangles( forward, angles );
	AnglesToAxis( angles, cg.refdef.viewaxis );
}

void CG_DrawKillcam( void ) {
	kcPlayer_t	killer, p;
	int			time, i, self, w;
	qboolean	streak;
	float		base, fov, x, step;
	vec3_t		origin;

	time = cg.kcFrom + cg.time - cg.kcStart;
	self = cg.predicted.clientNum;
	streak = cg.kcMod == MOD_BFG_SPLASH || cg.kcMod == MOD_ROCKET_SPLASH
		|| cg.kcMod == MOD_PLASMA_SPLASH || cg.kcMod == MOD_NAIL;
	i = streak ? cg.kcVictim : cg.kcKiller;
	if ( !Sample( i, time, &killer ) && !LastSeen( i, time < cg.kcDeath ? time : cg.kcDeath, &killer ) ) {
		cg.kcState = KC_OFF;
		return;
	}

	memset( &cg.refdef, 0, sizeof( cg.refdef ) );
	cg.refdef.width = cgs.glconfig.vidWidth;
	cg.refdef.height = cgs.glconfig.vidHeight;
	cg.refdef.time = cg.time;
	memcpy( cg.refdef.areamask, cg.snap->areamask, sizeof( cg.refdef.areamask ) );
	VectorCopy( killer.origin, origin );
	origin[2] += ( ( killer.solid >> 16 ) & 255 ) - 32 < 24 ? 12 : 26;
	VectorCopy( origin, cg.refdef.vieworg );
	AnglesToAxis( killer.angles, cg.refdef.viewaxis );

	step = cg.frametime > 100 ? 1 : cg.frametime * 0.006f;
	ads += ( ( killer.ads ? 1.0f : 0.0f ) - ads ) * step;
	cg.kcAds = ads;
	cg.kcWeapon = w = streak ? 0 : killer.weapon;
	cg.kcAtt = killer.att;
	if ( streak ) {
		ads = cg.kcAds = 0;
		VictimView( &killer );
	}

	base = cg_fov.value < 60 ? 60 : cg_fov.value > 110 ? 110 : cg_fov.value;
	fov = base;
	if ( w > 0 && w < WP_GRENADE ) {
		fov = base + ( bg_weapons[w].adsFov * base / 90.0f - base ) * ads;
	}
	x = 320 / tan( fov * M_PI / 360 );
	cg.refdef.fov_y = atan2( 240, x ) * 360 / M_PI;
	x = cg.refdef.height / tan( cg.refdef.fov_y * M_PI / 360 );
	cg.refdef.fov_x = atan2( cg.refdef.width, x ) * 360 / M_PI;

	// the blast that did it
	if ( streak && cg.kcMod != MOD_ROCKET_SPLASH && lastPlayed < cg.kcDeath && time >= cg.kcDeath ) {
		CG_Explosion( killer.origin, 260 );
	}
	Shots( lastPlayed, time, streak ? -1 : cg.kcKiller );
	lastPlayed = time;

	for ( i = 0 ; i < MAX_CLIENTS ; i++ ) {
		if ( i == cg.kcKiller && !streak ) {
			continue;		// the camera
		}
		if ( i == cg.kcVictim && time >= cg.kcDeath ) {
			if ( LastSeen( i, cg.kcDeath, &p ) ) {
				Ghost( &p, cg.time - ( time - cg.kcDeath ) );
			}
		} else if ( Sample( i, time, &p ) ) {
			Ghost( &p, 0 );
		}
	}
	if ( !streak ) {
		KillerWeapon( w, killer.att, killer.camo );
	}
	CG_AddEffects();
	trap_S_Respatialize( self, cg.refdef.vieworg, cg.refdef.viewaxis, qfalse );
	trap_R_RenderScene( &cg.refdef );
}
