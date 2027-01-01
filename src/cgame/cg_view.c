// the 3D side: camera, viewmodel, soldiers, effects and events
#include "cg_local.h"
#include "cg_modeldata.h"

static localEnt_t	locals[MAX_LOCALS];
static int			nextLocal;
static mark_t		marks[MAX_MARKS];
static int			nextMark;

static localEnt_t *AllocLocal( int type, int msec ) {
	localEnt_t	*le;

	le = &locals[nextLocal];
	nextLocal = ( nextLocal + 1 ) % MAX_LOCALS;
	memset( le, 0, sizeof( *le ) );
	le->type = type;
	le->start = cg.time;
	le->end = cg.time + msec;
	le->color[0] = le->color[1] = le->color[2] = le->color[3] = 1;
	return le;
}

static localEnt_t *Puff( vec3_t origin, vec3_t vel, float radius, float grow, float gravity,
						int msec, qhandle_t shader, float r, float g, float b, float a ) {
	localEnt_t	*le;

	le = AllocLocal( LE_SPRITE, msec );
	VectorCopy( origin, le->origin );
	VectorCopy( vel, le->vel );
	le->radius = radius;
	le->grow = grow;
	le->gravity = gravity;
	le->shader = shader;
	Vector4Set( le->color, r, g, b, a );
	return le;
}

static void ImpactMark( qhandle_t shader, vec3_t origin, vec3_t dir, float radius ) {
	vec3_t			axis[3], points[4], projection, markPoints[64];
	markFragment_t	fragments[8], *mf;
	int				i, j, num;
	mark_t			*m;
	vec3_t			delta;
	float			scale;

	VectorNormalize2( dir, axis[0] );
	PerpendicularVector( axis[1], axis[0] );
	CrossProduct( axis[0], axis[1], axis[2] );
	for ( i = 0 ; i < 3 ; i++ ) {
		points[0][i] = origin[i] - radius * axis[1][i] - radius * axis[2][i];
		points[1][i] = origin[i] + radius * axis[1][i] - radius * axis[2][i];
		points[2][i] = origin[i] + radius * axis[1][i] + radius * axis[2][i];
		points[3][i] = origin[i] - radius * axis[1][i] + radius * axis[2][i];
	}
	VectorScale( axis[0], -20, projection );
	num = trap_CM_MarkFragments( 4, (const vec3_t *)points, projection, 64, markPoints[0], 8, fragments );
	scale = 0.5f / radius;
	for ( i = 0, mf = fragments ; i < num ; i++, mf++ ) {
		m = &marks[nextMark];
		nextMark = ( nextMark + 1 ) % MAX_MARKS;
		m->shader = shader;
		m->time = cg.time;
		m->numVerts = mf->numPoints > 10 ? 10 : mf->numPoints;
		for ( j = 0 ; j < m->numVerts ; j++ ) {
			VectorCopy( markPoints[mf->firstPoint + j], m->verts[j].xyz );
			VectorSubtract( m->verts[j].xyz, origin, delta );
			m->verts[j].st[0] = 0.5f + DotProduct( delta, axis[1] ) * scale;
			m->verts[j].st[1] = 0.5f + DotProduct( delta, axis[2] ) * scale;
			m->verts[j].modulate[0] = m->verts[j].modulate[1] = m->verts[j].modulate[2] = 255;
			m->verts[j].modulate[3] = 255;
		}
	}
}

static void AddMarks( void ) {
	int		i;

	for ( i = 0 ; i < MAX_MARKS ; i++ ) {
		if ( marks[i].shader && cg.time - marks[i].time < 20000 && marks[i].numVerts >= 3 ) {
			trap_R_AddPolyToScene( marks[i].shader, marks[i].numVerts, marks[i].verts );
		}
	}
}

static void AddBeamQuad( vec3_t a, vec3_t b, float width, qhandle_t shader, int alpha ) {
	vec3_t		dir, toEye, side;
	polyVert_t	v[4];
	int			i;

	VectorSubtract( b, a, dir );
	VectorSubtract( a, cg.refdef.vieworg, toEye );
	CrossProduct( dir, toEye, side );
	if ( VectorNormalize( side ) == 0 ) {
		return;
	}
	VectorMA( a, width, side, v[0].xyz );
	VectorMA( b, width, side, v[1].xyz );
	VectorMA( b, -width, side, v[2].xyz );
	VectorMA( a, -width, side, v[3].xyz );
	for ( i = 0 ; i < 4 ; i++ ) {
		v[i].st[0] = ( i == 1 || i == 2 );
		v[i].st[1] = ( i >= 2 );
		v[i].modulate[0] = 255;
		v[i].modulate[1] = 220;
		v[i].modulate[2] = 150;
		v[i].modulate[3] = alpha;
	}
	trap_R_AddPolyToScene( shader, 4, v );
}

static void AddLocals( void ) {
	int			i;
	localEnt_t	*le;
	refEntity_t	re;
	float		t, f, len;
	vec3_t		a, b, dir;

	for ( i = 0 ; i < MAX_LOCALS ; i++ ) {
		le = &locals[i];
		if ( le->type == LE_FREE ) {
			continue;
		}
		if ( cg.time >= le->end || cg.time < le->start ) {
			le->type = LE_FREE;
			continue;
		}
		t = ( cg.time - le->start ) * 0.001f;
		f = (float)( le->end - cg.time ) / ( le->end - le->start );
		if ( le->type == LE_TRACER ) {
			// origin = start, vel = end
			VectorSubtract( le->vel, le->origin, dir );
			len = VectorNormalize( dir );
			VectorMA( le->origin, t * 14000, dir, a );
			if ( t * 14000 >= len ) {
				le->type = LE_FREE;
				continue;
			}
			VectorMA( le->origin, ( t * 14000 + 220 > len ? len : t * 14000 + 220 ), dir, b );
			AddBeamQuad( a, b, 0.7f, media.tracer, 255 );
			continue;
		}
		memset( &re, 0, sizeof( re ) );
		re.reType = RT_SPRITE;
		VectorMA( le->origin, t, le->vel, re.origin );
		re.origin[2] -= 0.5f * le->gravity * t * t;
		re.radius = le->radius + le->grow * t;
		re.customShader = le->shader;
		re.shaderRGBA[0] = 255 * le->color[0];
		re.shaderRGBA[1] = 255 * le->color[1];
		re.shaderRGBA[2] = 255 * le->color[2];
		re.shaderRGBA[3] = 255 * le->color[3] * ( f < 0.6f ? f / 0.6f : 1 );
		// additive shaders ignore alpha, so fade their color
		if ( le->shader == media.flash || le->shader == media.fire || le->shader == media.spark ) {
			re.shaderRGBA[0] = re.shaderRGBA[0] * f;
			re.shaderRGBA[1] = re.shaderRGBA[1] * f;
			re.shaderRGBA[2] = re.shaderRGBA[2] * f;
		}
		trap_R_AddRefEntityToScene( &re );
	}
}

static void Explosion( vec3_t origin, int size ) {
	int			i;
	vec3_t		v, p, up, d;
	float		dist;

	trap_S_StartSound( origin, ENTITYNUM_WORLD, CHAN_AUTO, media.explode );
	VectorClear( v );
	VectorSet( up, 0, 0, 1 );
	if ( size && size < 120 ) {		// a small cannon shell
		Puff( origin, v, 14, 90, 0, 140, media.flash, 1, 0.9f, 0.7f, 1 );
		for ( i = 0 ; i < 5 ; i++ ) {
			VectorSet( v, crandom() * 70, crandom() * 70, random() * 90 );
			Puff( origin, v, 10, 30, -10, 500 + rand() % 400, media.smoke, 0.45f, 0.4f, 0.33f, 0.7f );
			Puff( origin, v, 1.4f, 0, 800, 300, media.spark, 1, 0.8f, 0.45f, 1 );
		}
		ImpactMark( media.scorch, origin, up, 20 );
		return;
	}
	Puff( origin, v, 30, 260, 0, 180, media.flash, 1, 0.9f, 0.7f, 1 );
	for ( i = 0 ; i < 14 ; i++ ) {
		VectorSet( v, crandom() * 130, crandom() * 130, random() * 130 );
		VectorMA( origin, 0.12f, v, p );
		Puff( p, v, 16 + random() * 14, 40, 0, 250 + rand() % 250, media.fire, 1, 0.75f, 0.4f, 1 );
	}
	for ( i = 0 ; i < 12 ; i++ ) {
		VectorSet( v, crandom() * 90, crandom() * 90, 20 + random() * 80 );
		VectorMA( origin, 0.2f, v, p );
		Puff( p, v, 18, 36, -10, 1100 + rand() % 900, media.smoke, 0.28f, 0.26f, 0.24f, 0.75f );
	}
	for ( i = 0 ; i < 24 ; i++ ) {
		VectorSet( v, crandom() * 450, crandom() * 450, random() * 500 );
		Puff( origin, v, 1.6f, 0, 900, 500 + rand() % 400, media.spark, 1, 0.8f, 0.45f, 1 );
	}
	ImpactMark( media.scorch, origin, up, 56 );
	VectorSubtract( origin, cg.predicted.origin, d );
	dist = VectorLength( d );
	if ( dist < 700 ) {
		cg.shake += ( 700 - dist ) / 700 * 4;
	}
}

void CG_Tracer( const vec3_t start, const vec3_t end ) {
	localEnt_t	*le = AllocLocal( LE_TRACER, 800 );

	VectorCopy( start, le->origin );
	VectorCopy( end, le->vel );
}

void CG_AddEffects( void ) {
	AddLocals();
}

void CG_Explosion( vec3_t origin, int size ) {
	Explosion( origin, size );
}

void CG_ClearEffects( void ) {
	memset( locals, 0, sizeof( locals ) );
}

// ---------------- events ----------------

const char *CG_ModName( int mod ) {
	switch ( mod ) {
	case MOD_GAUNTLET: return "Knife";
	case MOD_SHOTGUN: return "M870";
	case MOD_RAILGUN: return "M24";
	case MOD_PLASMA: return "MP5";
	case MOD_BFG: return "M249";
	case MOD_LIGHTNING: return "M9";
	case MOD_ROCKET: return ".44";
	case MOD_MACHINEGUN: return "M4";
	case MOD_GRENADE_SPLASH: return "Frag";
	case MOD_FALLING: return "fell";
	case MOD_CHAINGUN: return "M203";
	case MOD_BFG_SPLASH: return "Air Strike";
	case MOD_ROCKET_SPLASH: return "Helicopter";
	case MOD_PLASMA_SPLASH: return "AC-130";
	case MOD_NAIL: return "MOAB";
	default: return "died";
	}
}

static void Obituary( entityState_t *es ) {
	int			target, attacker;
	const char	*tn, *an, *tc, *ac;

	target = es->otherEntityNum;
	attacker = es->otherEntityNum2;
	if ( target < 0 || target >= MAX_CLIENTS ) {
		return;
	}
	tn = cgs.clients[target].name;
	tc = target == cg.snap->ps.clientNum ? "^3" : CG_Team( target ) == TEAM_RED ? "^1" : CG_Team( target ) == TEAM_BLUE ? "^4" : "^7";
	if ( attacker < 0 || attacker >= MAX_CLIENTS || attacker == target ) {
		CG_AddFeed( cg.feed, va( "%s%s ^7[%s]", tc, tn, CG_ModName( es->eventParm ) ) );
	} else {
		an = cgs.clients[attacker].name;
		ac = attacker == cg.snap->ps.clientNum ? "^3" : CG_Team( attacker ) == TEAM_RED ? "^1" : CG_Team( attacker ) == TEAM_BLUE ? "^4" : "^7";
		CG_AddFeed( cg.feed, va( "%s%s ^7[%s] %s%s", ac, an, CG_ModName( es->eventParm ), tc, tn ) );
	}
	if ( attacker == cg.snap->ps.clientNum && target != attacker ) {
		cg.killTime = cg.time;
		Q_strncpyz( cg.killText, tn, sizeof( cg.killText ) );
		trap_S_StartLocalSound( media.kill, CHAN_LOCAL_SOUND );
	}
	if ( target == cg.snap->ps.clientNum ) {
		cg.deathTime = cg.time;
		if ( attacker != target && es->eventParm != MOD_BFG_SPLASH && es->eventParm != MOD_ROCKET_SPLASH
			&& es->eventParm != MOD_PLASMA_SPLASH && es->eventParm != MOD_NAIL
			&& !( cg.snap->ps.stats[STAT_FLAGS] & FLAG_GUNSHIP ) ) {
			CG_KillcamStart( attacker, es->eventParm );
		}
		if ( attacker >= 0 && attacker < MAX_CLIENTS && attacker != target ) {
			Com_sprintf( cg.centerText, sizeof( cg.centerText ), "Killed by %s  [%s]", cgs.clients[attacker].name, CG_ModName( es->eventParm ) );
		} else {
			Q_strncpyz( cg.centerText, "You died", sizeof( cg.centerText ) );
		}
		cg.centerTime = cg.time;
	}
}

static void BulletImpact( entityState_t *es, vec3_t end, qboolean flesh ) {
	int			shooter, i;
	vec3_t		start, normal, v, p, dir;
	centity_t	*cent;
	localEnt_t	*le;

	shooter = es->otherEntityNum;
	if ( es->weapon != WP_KNIFE && cg_tracers.integer ) {
		if ( shooter == cg.snap->ps.clientNum ) {
			VectorCopy( cg.muzzleWorld, start );
		} else if ( shooter >= MAX_CLIENTS ) {		// the helicopter's gun
			VectorCopy( cg_entities[shooter].lerpOrigin, start );
			start[2] -= 14;
			trap_S_StartSound( start, shooter, CHAN_WEAPON, media.fire_s[WP_LMG] );
		} else {
			cent = &cg_entities[shooter];
			VectorCopy( cent->lerpOrigin, start );
			AngleVectors( cent->lerpAngles, dir, NULL, NULL );
			start[2] += 18;
			VectorMA( start, 30, dir, start );
		}
		VectorSubtract( end, start, v );
		if ( VectorLength( v ) > 120 ) {
			le = AllocLocal( LE_TRACER, 800 );
			VectorCopy( start, le->origin );
			VectorCopy( end, le->vel );
		}
	}
	if ( es->generic1 ) {
		return;
	}
	if ( flesh ) {
		for ( i = 0 ; i < 4 ; i++ ) {
			VectorSet( v, crandom() * 50, crandom() * 50, crandom() * 40 );
			Puff( end, v, 2.2f, 9, 200, 260 + rand() % 160, media.blood, 0.55f, 0.02f, 0.02f, 0.9f );
		}
		return;
	}
	ByteToDir( es->eventParm, normal );
	VectorMA( end, 2, normal, p );
	for ( i = 0 ; i < 5 ; i++ ) {
		VectorScale( normal, 80 + random() * 140, v );
		v[0] += crandom() * 90;
		v[1] += crandom() * 90;
		v[2] += crandom() * 90;
		Puff( p, v, 0.7f, 0, 600, 120 + rand() % 200, media.spark, 1, 0.75f, 0.35f, 1 );
	}
	VectorScale( normal, 25, v );
	Puff( p, v, 3, 18, -8, 500, media.smoke, 0.65f, 0.6f, 0.52f, 0.55f );
	ImpactMark( media.hole, end, normal, 2.4f );
	if ( rand() % 3 == 0 ) {
		trap_S_StartSound( end, ENTITYNUM_WORLD, CHAN_AUTO, media.impact );
	}
}

void CG_EntityEvent( centity_t *cent, int event, int parm, vec3_t origin ) {
	entityState_t	*es;
	int				num;

	es = &cent->currentState;
	// live impacts would be out of place in a replay
	if ( cg.kcState == KC_PLAYING && ( event == EV_BULLET_HIT_FLESH || event == EV_BULLET_HIT_WALL || event == EV_MISSILE_MISS ) ) {
		return;
	}
	num = es->number;
	if ( es->eType == ET_PLAYER ) {
		num = es->clientNum;
	}
	switch ( event ) {
	case EV_FOOTSTEP:
	case EV_FOOTSTEP_METAL:
	case EV_FOOTSPLASH:
		trap_S_StartSound( NULL, es->number, CHAN_BODY, media.step[rand() & 3] );
		break;
	case EV_JUMP:
		trap_S_StartSound( NULL, es->number, CHAN_VOICE, media.jump );
		break;
	case EV_FALL_SHORT:
	case EV_FALL_MEDIUM:
	case EV_FALL_FAR:
		trap_S_StartSound( NULL, es->number, CHAN_AUTO, media.land );
		break;
	case EV_FIRE_WEAPON:
		if ( es->weapon > 0 && es->weapon < WP_GRENADE ) {
			if ( es->modelindex == ATT_SILENCER ) {
				trap_S_StartSound( NULL, es->number, CHAN_WEAPON, media.silenced[es->weapon] );
			} else {
				trap_S_StartSound( NULL, es->number, CHAN_WEAPON, media.fire_s[es->weapon] );
				cent->muzzleTime = cg.time;
			}
		}
		break;
	case EV_USE_ITEM0:
		trap_S_StartSound( NULL, es->number, CHAN_WEAPON, media.thunk );
		break;
	case EV_RELOAD:
		trap_S_StartSound( NULL, es->number, CHAN_ITEM, media.reload );
		break;
	case EV_THROW:
		trap_S_StartSound( NULL, es->number, CHAN_ITEM, media.throw_s );
		break;
	case EV_MELEE:
		trap_S_StartSound( NULL, es->number, CHAN_ITEM, media.melee );
		break;
	case EV_BULLET_HIT_FLESH:
		BulletImpact( es, origin, qtrue );
		break;
	case EV_BULLET_HIT_WALL:
		BulletImpact( es, origin, qfalse );
		break;
	case EV_MISSILE_MISS:
		Explosion( origin, es->generic1 );
		break;
	case EV_GRENADE_BOUNCE:
		trap_S_StartSound( origin, es->number, CHAN_AUTO, media.bounce );
		break;
	case EV_OBITUARY:
		Obituary( es );
		if ( es->otherEntityNum != cg.snap->ps.clientNum ) {
			trap_S_StartSound( origin, ENTITYNUM_WORLD, CHAN_AUTO, media.death );
		}
		break;
	default:
		break;
	}
}

void CG_PlayerEvent( int event, int parm ) {
	int		w, num;
	float	fall;

	num = cg.predicted.clientNum;
	w = cg.predicted.weapon;
	switch ( event ) {
	case EV_FOOTSTEP:
	case EV_FOOTSTEP_METAL:
	case EV_FOOTSPLASH:
		if ( cg.ads < 0.5f ) {
			trap_S_StartSound( NULL, num, CHAN_BODY, media.step[rand() & 3] );
		}
		break;
	case EV_JUMP:
		trap_S_StartSound( NULL, num, CHAN_VOICE, media.jump );
		break;
	case EV_FALL_SHORT:
	case EV_FALL_MEDIUM:
	case EV_FALL_FAR:
		fall = event == EV_FALL_SHORT ? 3 : event == EV_FALL_MEDIUM ? 7 : 12;
		cg.landChange = fall;
		cg.landTime = cg.time;
		trap_S_StartSound( NULL, num, CHAN_AUTO, media.land );
		break;
	case EV_FIRE_WEAPON:
		if ( w > 0 && w < WP_GRENADE ) {
			if ( BG_Attachment( &cg.predicted, w ) == ATT_SILENCER ) {
				trap_S_StartSound( NULL, num, CHAN_WEAPON, media.silenced[w] );
			} else {
				trap_S_StartSound( NULL, num, CHAN_WEAPON, media.fire_s[w] );
				cg.muzzleTime = cg.time;
			}
			cg.kick += w == WP_SHOTGUN || w == WP_SNIPER || w == WP_MAGNUM ? 1.8f : 0.7f;
			if ( cg.kick > 2.5f ) {
				cg.kick = 2.5f;
			}
		}
		break;
	case EV_USE_ITEM0:
		trap_S_StartSound( NULL, num, CHAN_WEAPON, media.thunk );
		cg.kick = 2.5f;
		break;
	case EV_NOAMMO:
		trap_S_StartSound( NULL, num, CHAN_WEAPON, media.empty );
		break;
	case EV_RELOAD:
		cg.reloadStart = cg.time;
		cg.reloadLen = cg.predicted.weaponTime;
		trap_S_StartSound( NULL, num, CHAN_ITEM, media.reload );
		break;
	case EV_CHANGE_WEAPON:
		trap_S_StartSound( NULL, num, CHAN_AUTO, media.raise );
		break;
	case EV_THROW:
		cg.throwTime = cg.time;
		trap_S_StartSound( NULL, num, CHAN_ITEM, media.throw_s );
		break;
	case EV_MELEE:
		cg.meleeTime = cg.time;
		trap_S_StartSound( NULL, num, CHAN_ITEM, media.melee );
		break;
	default:
		break;
	}
}

// ---------------- soldiers ----------------

// attach a part to a parent transform
static void Attach( refEntity_t *out, const vec3_t origin, vec3_t axis[3], float x, float y, float z,
					float pitch, float yaw, float roll ) {
	vec3_t	angles, local[3];
	int		i;

	memset( out, 0, sizeof( *out ) );
	for ( i = 0 ; i < 3 ; i++ ) {
		out->origin[i] = origin[i] + axis[0][i] * x + axis[1][i] * y + axis[2][i] * z;
	}
	VectorSet( angles, pitch, yaw, roll );
	AnglesToAxis( angles, local );
	MatrixMultiply( local, axis, out->axis );
}

qboolean CG_Gunship( void ) {
	return cg.snap && ( cg.predicted.stats[STAT_FLAGS] & FLAG_GUNSHIP );
}

// a gun with its sights, attachment and camo
void CG_AddGun( refEntity_t *gun, int weapon, int att, int camo, int view ) {
	refEntity_t		part;

	if ( camo > 0 && camo < NUM_CAMOS ) {
		gun->customSkin = media.skin[weapon][camo][view];
	}
	trap_R_AddRefEntityToScene( gun );
	part = *gun;
	part.customSkin = 0;
	if ( att != ATT_REDDOT && att != ATT_ACOG && media.att[weapon][0] ) {
		part.hModel = media.att[weapon][0];
		trap_R_AddRefEntityToScene( &part );
	}
	if ( att > 0 && att < NUM_ATTACHMENTS && media.att[weapon][att] ) {
		part.hModel = media.att[weapon][att];
		trap_R_AddRefEntityToScene( &part );
	}
}

static void AddPart( refEntity_t *re, qhandle_t model, qhandle_t shader, const vec3_t light ) {
	re->hModel = model;
	re->customShader = CG_Gunship() ? media.thermal : shader;
	re->renderfx = RF_LIGHTING_ORIGIN | RF_MINLIGHT;
	VectorCopy( light, re->lightingOrigin );
	trap_R_AddRefEntityToScene( re );
}

void CG_AddSoldier( centity_t *cent ) {
	entityState_t	*es;
	refEntity_t		root, pelvis, torso, head, part, knee, elbow;
	vec3_t			feet, axis[3], angles, vel, move, light;
	float			speed, swing, swing2, crouch, pitch, fall, legYaw, hip;
	qhandle_t		cloth, band;
	int				side, team, num, w;
	qboolean		dead;

	es = &cent->currentState;
	num = es->clientNum;
	dead = ( es->eFlags & EF_DEAD ) != 0;
	team = CG_Team( num );
	cloth = team == TEAM_RED ? media.skinRed : team == TEAM_BLUE ? media.skinBlue : media.skinFfa[num & 1];
	band = team == TEAM_RED ? media.bandRed : team == TEAM_BLUE ? media.bandBlue : 0;

	VectorCopy( cent->lerpOrigin, feet );
	feet[2] -= 24;
	VectorCopy( cent->lerpOrigin, light );
	light[2] += 8;

	// walk cycle from how far we actually moved
	VectorSubtract( cent->lerpOrigin, cent->lastOrigin, move );
	VectorCopy( cent->lerpOrigin, cent->lastOrigin );
	move[2] = 0;
	speed = cg.frametime ? VectorLength( move ) * 1000 / cg.frametime : 0;
	if ( speed > 600 ) {
		speed = 0;
	}
	cent->walkPhase += VectorLength( move ) * 0.075f;
	cent->walkBlend += ( ( speed > 30 ? 1.0f : 0.0f ) - cent->walkBlend ) * ( cg.frametime > 100 ? 1 : cg.frametime * 0.01f );
	swing = sin( cent->walkPhase ) * cent->walkBlend;
	swing2 = cos( cent->walkPhase ) * cent->walkBlend;

	// crouching shrinks the hull
	crouch = ( !dead && ( ( es->solid >> 16 ) & 255 ) - 32 < 24 && es->solid ) ? 1 : 0;

	legYaw = 0;
	if ( speed > 30 ) {
		vec3_t	mv;

		vectoangles( move, mv );
		legYaw = AngleNormalize180( mv[YAW] - cent->lerpAngles[YAW] );
		if ( legYaw > 90 ) {
			legYaw -= 180;
		} else if ( legYaw < -90 ) {
			legYaw += 180;
		}
		legYaw *= 0.7f;
	}
	pitch = AngleNormalize180( cent->lerpAngles[PITCH] );

	VectorClear( angles );
	angles[YAW] = cent->lerpAngles[YAW];
	fall = 0;
	if ( dead ) {
		fall = ( cg.time - es->time ) / 450.0f;
		if ( fall > 1 ) {
			fall = 1;
		}
		if ( fall < 0 ) {
			fall = 0;
		}
		fall *= fall;
		angles[PITCH] = ( es->number & 1 ) ? -88 * fall : 88 * fall;
		feet[2] += 4 * fall;
		pitch = 0;
		swing = swing2 = 0;
	}
	AnglesToAxis( angles, axis );

	hip = crouch ? 15 : 26 + fabs( swing2 ) * 1.0f;
	Attach( &pelvis, feet, axis, 0, 0, hip, 0, 0, 0 );
	AddPart( &pelvis, media.pelvis, cloth, light );

	for ( side = -1 ; side <= 1 ; side += 2 ) {
		float	thigh, shin;

		thigh = -swing * side * 38;
		shin = ( swing2 * side > 0 ? swing2 * side * 55 : 0 ) + 4;
		if ( crouch ) {
			thigh = -75 + ( side > 0 ? 12 : -5 ) - swing * side * 18;
			shin = 105 + ( side > 0 ? 8 : -12 );
		}
		if ( dead ) {
			thigh = side * 8 * fall;
			shin = 12 * fall;
		}
		Attach( &part, pelvis.origin, pelvis.axis, 0, side * 3.8f, 0, thigh, legYaw, side * ( dead ? 7 * fall : 0 ) );
		AddPart( &part, media.uleg, cloth, light );
		Attach( &knee, part.origin, part.axis, 0, 0, -12.5f, shin, 0, 0 );
		AddPart( &knee, media.lleg, cloth, light );
		Attach( &part, knee.origin, knee.axis, 0, 0, -12, -( thigh + shin ) * ( crouch ? 1.0f : 0.4f ), 0, 0 );
		AddPart( &part, media.boot, 0, light );
	}

	Attach( &torso, pelvis.origin, pelvis.axis, 0, 0, 0, pitch * 0.45f + ( crouch ? 12 : 3 ), swing * 6, 0 );
	AddPart( &torso, media.torsoCloth, cloth, light );
	part = torso;
	AddPart( &part, media.torsoGear, 0, light );

	Attach( &head, torso.origin, torso.axis, 0.5f, 0, 18.5f, pitch * 0.45f - ( crouch ? 12 : 3 ), -swing * 6, dead ? 12 * fall : 0 );
	AddPart( &head, media.head, 0, light );

	// arms hold the weapon out front
	for ( side = -1 ; side <= 1 ; side += 2 ) {
		float	up, fore, inward, out;

		// side -1 is the right arm
		up = side < 0 ? -18 : -52;
		fore = side < 0 ? -72 : -30;
		inward = side < 0 ? 12 : -30;
		out = side * 6;
		if ( dead ) {
			up = -30 * fall;
			fore = -15 * fall;
			inward = 0;
			out = side * 35 * fall;
		}
		Attach( &part, torso.origin, torso.axis, 0, side * 8.3f, 16, up, inward, out );
		AddPart( &part, media.uarm, cloth, light );
		if ( side > 0 && band ) {
			knee = part;
			AddPart( &knee, media.band, band, light );
		}
		Attach( &elbow, part.origin, part.axis, 0, 0, -9, fore, side < 0 ? 0 : -8, 0 );
		AddPart( &elbow, media.farm, cloth, light );
	}

	w = es->weapon;
	if ( !dead && w > 0 && w < WP_GRENADE ) {
		Attach( &part, torso.origin, torso.axis, 9.5f, -2.8f, 12.5f, pitch * 0.55f - 3, 0, 0 );
		part.hModel = media.wweap[w];
		part.customShader = CG_Gunship() ? media.thermal : 0;
		part.renderfx = RF_LIGHTING_ORIGIN | RF_MINLIGHT;
		VectorCopy( light, part.lightingOrigin );
		CG_AddGun( &part, w, es->modelindex, es->modelindex2, 0 );
		if ( cg.time - cent->muzzleTime < 50 && w != WP_KNIFE ) {
			memset( &root, 0, sizeof( root ) );
			root.reType = RT_SPRITE;
			VectorMA( part.origin, weaponData[w].muzzle[0], part.axis[0], root.origin );
			VectorMA( root.origin, weaponData[w].muzzle[1], part.axis[2], root.origin );
			root.radius = 6 + random() * 3;
			root.rotation = rand() % 360;
			root.customShader = media.flash;
			root.shaderRGBA[0] = 255;
			root.shaderRGBA[1] = 210;
			root.shaderRGBA[2] = 140;
			root.shaderRGBA[3] = 255;
			trap_R_AddRefEntityToScene( &root );
			trap_R_AddLightToScene( root.origin, 180, 1, 0.7f, 0.35f );
		}
	}

	// soft contact shadow
	{
		trace_t		tr;
		vec3_t		end, mins, maxs;
		polyVert_t	v[4];
		int			i;

		VectorCopy( cent->lerpOrigin, end );
		end[2] -= 120;
		VectorClear( mins );
		VectorClear( maxs );
		trap_CM_BoxTrace( &tr, cent->lerpOrigin, end, mins, maxs, 0, MASK_PLAYERSOLID & ~CONTENTS_BODY );
		if ( tr.fraction < 1 ) {
			for ( i = 0 ; i < 4 ; i++ ) {
				v[i].xyz[0] = tr.endpos[0] + ( ( i == 1 || i == 2 ) ? 18 : -18 );
				v[i].xyz[1] = tr.endpos[1] + ( ( i >= 2 ) ? -18 : 18 );
				v[i].xyz[2] = tr.endpos[2] + 0.5f;
				v[i].st[0] = ( i == 1 || i == 2 );
				v[i].st[1] = ( i >= 2 );
				v[i].modulate[0] = v[i].modulate[1] = v[i].modulate[2] = 255;
				v[i].modulate[3] = 170;
			}
			trap_R_AddPolyToScene( media.shadow, 4, v );
		}
	}
}

static void CalcEntityLerp( centity_t *cent ) {
	float	f;
	vec3_t	a, b;
	int		i;

	if ( cent->currentState.pos.trType == TR_GRAVITY ) {
		BG_EvaluateTrajectory( &cent->currentState.pos, cg.time, cent->lerpOrigin );
		return;
	}
	if ( cent->interpolate && cg.nextSnap ) {
		f = (float)( cg.time - cg.snap->serverTime ) / ( cg.nextSnap->serverTime - cg.snap->serverTime );
		BG_EvaluateTrajectory( &cent->currentState.pos, cg.snap->serverTime, a );
		BG_EvaluateTrajectory( &cent->nextState.pos, cg.nextSnap->serverTime, b );
		for ( i = 0 ; i < 3 ; i++ ) {
			cent->lerpOrigin[i] = a[i] + f * ( b[i] - a[i] );
		}
		BG_EvaluateTrajectory( &cent->currentState.apos, cg.snap->serverTime, a );
		BG_EvaluateTrajectory( &cent->nextState.apos, cg.nextSnap->serverTime, b );
		for ( i = 0 ; i < 3 ; i++ ) {
			cent->lerpAngles[i] = LerpAngle( a[i], b[i], f );
		}
		return;
	}
	BG_EvaluateTrajectory( &cent->currentState.pos, cg.snap->serverTime, cent->lerpOrigin );
	BG_EvaluateTrajectory( &cent->currentState.apos, cg.snap->serverTime, cent->lerpAngles );
}

static void AddEntities( void ) {
	int			i;
	centity_t	*cent;
	refEntity_t	re;
	vec3_t		angles;

	for ( i = 0 ; i < cg.snap->numEntities ; i++ ) {
		cent = &cg_entities[cg.snap->entities[i].number];
		if ( cent->currentState.eType >= ET_EVENTS ) {
			continue;
		}
		CalcEntityLerp( cent );
		trap_S_UpdateEntityPosition( cent->currentState.number, cent->lerpOrigin );
		if ( cent->currentState.eType == ET_PLAYER ) {
			// don't draw our own corpse around the death camera
			if ( ( cent->currentState.eFlags & EF_DEAD ) && cent->currentState.clientNum == cg.snap->ps.clientNum
				&& cg.predicted.stats[STAT_HEALTH] <= 0 ) {
				continue;
			}
			CG_AddSoldier( cent );
		} else if ( cent->currentState.eType == ET_GENERAL && cent->currentState.modelindex == PROP_BOMB ) {
			memset( &re, 0, sizeof( re ) );
			re.hModel = media.bomb;
			VectorCopy( cent->lerpOrigin, re.origin );
			AxisClear( re.axis );
			re.renderfx = RF_MINLIGHT;
			trap_R_AddRefEntityToScene( &re );
		} else if ( cent->currentState.eType == ET_GENERAL && cent->currentState.modelindex ) {
			memset( &re, 0, sizeof( re ) );
			re.hModel = cent->currentState.modelindex == PROP_JET ? media.jet : media.heli;
			VectorCopy( cent->lerpOrigin, re.origin );
			VectorSet( angles, 0, cent->lerpAngles[YAW], 0 );
			AnglesToAxis( angles, re.axis );
			re.renderfx = RF_MINLIGHT;
			trap_R_AddRefEntityToScene( &re );
			if ( cent->currentState.modelindex == PROP_HELI ) {
				re.hModel = media.rotor;
				re.origin[2] += 18;
				angles[YAW] = cg.time % 360;
				angles[YAW] *= 3;
				AnglesToAxis( angles, re.axis );
				trap_R_AddRefEntityToScene( &re );
				trap_S_AddLoopingSound( cent->currentState.number, cent->lerpOrigin, vec3_origin, media.heliLoop );
			} else if ( !cent->muzzleTime || cg.time - cent->muzzleTime > 5000 ) {
				cent->muzzleTime = cg.time;
				trap_S_StartLocalSound( media.jetPass, CHAN_AUTO );
			}
		} else if ( cent->currentState.eType == ET_MISSILE ) {
			memset( &re, 0, sizeof( re ) );
			re.hModel = media.nade;
			VectorCopy( cent->lerpOrigin, re.origin );
			VectorSet( angles, cg.time * 0.5f, cg.time * 0.3f, 0 );
			if ( cent->currentState.pos.trType == TR_STATIONARY ) {
				VectorClear( angles );
			}
			AnglesToAxis( angles, re.axis );
			re.renderfx = RF_MINLIGHT;
			trap_R_AddRefEntityToScene( &re );
		}
	}
}

// ---------------- camera and viewmodel ----------------

// Search and Destroy: once you are out, follow a teammate. Click for the next one.
static void ChaseView( vec3_t origin, vec3_t angles ) {
	usercmd_t	cmd;
	centity_t	*cent, *found, *next;
	vec3_t		forward, to, mins, maxs;
	trace_t		tr;
	int			i, num, click;

	trap_GetUserCmd( trap_GetCurrentCmdNumber(), &cmd );
	click = ( cmd.buttons & BUTTON_ATTACK ) && !( cg.chaseButtons & BUTTON_ATTACK );
	cg.chaseButtons = cmd.buttons;

	found = next = NULL;
	for ( i = 0 ; i < cg.snap->numEntities ; i++ ) {
		cent = &cg_entities[cg.snap->entities[i].number];
		num = cent->currentState.clientNum;
		if ( cent->currentState.eType != ET_PLAYER || ( cent->currentState.eFlags & EF_DEAD )
			|| num == cg.snap->ps.clientNum || CG_Team( num ) != cg.snap->ps.persistant[PERS_TEAM] ) {
			continue;
		}
		if ( !next || ( num > cg.chase && ( next->currentState.clientNum <= cg.chase || num < next->currentState.clientNum ) ) ) {
			next = cent;
		}
		if ( num == cg.chase ) {
			found = cent;
		}
	}
	if ( !found || click ) {
		found = next;
	}
	if ( !found ) {
		cg.chase = -1;
		return;
	}
	cg.chase = found->currentState.clientNum;
	VectorCopy( found->lerpAngles, angles );
	angles[ROLL] = 0;
	AngleVectors( angles, forward, NULL, NULL );
	VectorCopy( found->lerpOrigin, origin );
	origin[2] += 34;
	VectorMA( origin, -80, forward, to );
	to[2] += 12;
	VectorSet( mins, -5, -5, -5 );
	VectorSet( maxs, 5, 5, 5 );
	trap_CM_BoxTrace( &tr, origin, to, mins, maxs, 0, CONTENTS_SOLID );
	VectorCopy( tr.endpos, origin );
}

static void CalcView( void ) {
	playerState_t	*ps;
	float			x, fovX, fovY, speed, f, left, base;
	int				w, i;
	vec3_t			origin, angles;

	ps = &cg.predicted;
	memset( &cg.refdef, 0, sizeof( cg.refdef ) );
	cg.refdef.width = cgs.glconfig.vidWidth;
	cg.refdef.height = cgs.glconfig.vidHeight;
	cg.refdef.time = cg.time;
	memcpy( cg.refdef.areamask, cg.snap->areamask, sizeof( cg.refdef.areamask ) );

	cg.ads = ps->stats[STAT_ADS] * 0.001f;
	if ( ps->stats[STAT_HEALTH] <= 0 ) {
		cg.ads = 0;
	}

	VectorCopy( ps->origin, origin );
	VectorCopy( ps->viewangles, angles );
	origin[2] += ps->viewheight;

	if ( CG_Gunship() ) {
		static const float	zoom[NUM_SHIP_GUNS] = { 62, 40, 24 };

		// glide between snapshots
		VectorCopy( cg.snap->ps.grapplePoint, origin );
		if ( cg.nextSnap && ( cg.nextSnap->ps.stats[STAT_FLAGS] & FLAG_GUNSHIP ) ) {
			f = (float)( cg.time - cg.snap->serverTime ) / ( cg.nextSnap->serverTime - cg.snap->serverTime );
			for ( i = 0 ; i < 3 ; i++ ) {
				origin[i] += f * ( cg.nextSnap->ps.grapplePoint[i] - origin[i] );
			}
		}
		if ( cg.shake > 0.01f ) {
			angles[PITCH] += crandom() * cg.shake;
			angles[YAW] += crandom() * cg.shake;
			cg.shake -= cg.shake * ( cg.frametime > 100 ? 1 : cg.frametime * 0.008f );
		}
		cg.ads = 0;
		VectorCopy( angles, cg.viewangles );
		VectorCopy( origin, cg.refdef.vieworg );
		AnglesToAxis( angles, cg.refdef.viewaxis );
		left = zoom[cg.acGun];
		x = 320 / tan( left * M_PI / 360 );
		fovY = atan2( 240, x ) * 360 / M_PI;
		x = cg.refdef.height / tan( fovY * M_PI / 360 );
		cg.refdef.fov_x = atan2( cg.refdef.width, x ) * 360 / M_PI;
		cg.refdef.fov_y = fovY;
		trap_SetUserCmdValue( cg.acGun + 1, tan( left * M_PI / 360 ) );
		return;
	}

	speed = sqrt( ps->velocity[0] * ps->velocity[0] + ps->velocity[1] * ps->velocity[1] );
	f = ps->groundEntityNum != ENTITYNUM_NONE && ps->stats[STAT_HEALTH] > 0 ? speed / BASE_SPEED : 0;
	if ( f > 1.4f ) {
		f = 1.4f;
	}
	cg.bobAmt += ( f - cg.bobAmt ) * ( cg.frametime > 100 ? 1 : cg.frametime * 0.008f );
	cg.bobCycle += cg.frametime * 0.0115f * ( ps->pm_flags & PMF_SPRINTING ? 1.2f : 1.0f ) * ( f > 0.05f ? 1 : 0 );
	origin[2] += fabs( sin( cg.bobCycle ) ) * cg.bobAmt * 1.3f * ( 1 - cg.ads * 0.85f );

	if ( cg.time - cg.stepTime < 150 ) {
		origin[2] -= cg.stepChange * ( 150 - ( cg.time - cg.stepTime ) ) / 150;
	}
	if ( cg.time - cg.landTime < 300 ) {
		origin[2] -= cg.landChange * sin( ( cg.time - cg.landTime ) / 300.0f * M_PI );
	}
	if ( cg.shake > 0.01f ) {
		angles[PITCH] += crandom() * cg.shake;
		angles[YAW] += crandom() * cg.shake;
		angles[ROLL] += crandom() * cg.shake;
		cg.shake -= cg.shake * ( cg.frametime > 100 ? 1 : cg.frametime * 0.008f );
	}
	// flinch
	if ( cg.time - cg.damageTime < 250 ) {
		angles[ROLL] += sin( cg.damageYaw ) * ( 250 - ( cg.time - cg.damageTime ) ) / 250.0f * 2.5f;
	}
	if ( ps->stats[STAT_HEALTH] <= 0 && ps->pm_type == PM_DEAD ) {
		f = ( cg.time - cg.deathTime ) / 500.0f;
		if ( f > 1 || !cg.deathTime ) {
			f = 1;
		}
		angles[PITCH] = -15 * f;
		angles[ROLL] = 40 * f;
		angles[YAW] = ps->stats[STAT_DEAD_YAW];
		// the eye is already 8 above the floor: any lower and the tilted view
		// cuts through it, leaving a hole full of old frames
		origin[2] += 2 * f;
	}
	if ( cgs.gametype == GT_SND && ps->stats[STAT_HEALTH] <= 0 && ps->persistant[PERS_TEAM] != TEAM_SPECTATOR
		&& cg.time - cg.deathTime > 1500 ) {
		ChaseView( origin, angles );
	} else {
		cg.chase = -1;
	}
	VectorCopy( angles, cg.viewangles );
	VectorCopy( origin, cg.refdef.vieworg );
	AnglesToAxis( angles, cg.refdef.viewaxis );

	// horizontal fov is defined for 4:3 and widens on wider screens
	base = cg_fov.value < 60 ? 60 : cg_fov.value > 110 ? 110 : cg_fov.value;
	w = ps->weapon;
	left = base;
	if ( w > 0 && w < WP_GRENADE ) {
		left = base + ( bg_weapons[w].adsFov * base / 90.0f - base ) * cg.ads;
	}
	// ease the wider sprinting view in and out
	cg.sprintFov += ( ( ( ps->pm_flags & PMF_SPRINTING ) ? 4.0f : 0.0f ) - cg.sprintFov )
		* ( cg.frametime > 120 ? 1 : cg.frametime * 0.008f );
	left += cg.sprintFov * ( 1 - cg.ads );
	x = 320 / tan( left * M_PI / 360 );
	fovY = atan2( 240, x ) * 360 / M_PI;
	x = cg.refdef.height / tan( fovY * M_PI / 360 );
	fovX = atan2( cg.refdef.width, x ) * 360 / M_PI;
	cg.refdef.fov_x = fovX;
	cg.refdef.fov_y = fovY;

	// scale mouse sensitivity with zoom
	f = tan( left * M_PI / 360 ) / tan( base * M_PI / 360 );
	if ( cg.ads > 0.01f ) {
		f *= 1 + ( cg_sensAds.value - 1 ) * cg.ads;
	} else {
		f = 1;
	}
	trap_SetUserCmdValue( cg.weaponSelect, f );

	// weapon sway lags behind the view
	for ( i = 0 ; i < 1 ; i++ ) {
		float	dy, dp, k;

		dy = AngleNormalize180( angles[YAW] - cg.lastAngles[YAW] );
		dp = AngleNormalize180( angles[PITCH] - cg.lastAngles[PITCH] );
		VectorCopy( angles, cg.lastAngles );
		cg.swayYaw += dy * 0.12f;
		cg.swayPitch += dp * 0.12f;
		k = cg.frametime > 100 ? 1 : cg.frametime * 0.01f;
		cg.swayYaw -= cg.swayYaw * k;
		cg.swayPitch -= cg.swayPitch * k;
		if ( cg.swayYaw > 2 ) cg.swayYaw = 2;
		if ( cg.swayYaw < -2 ) cg.swayYaw = -2;
		if ( cg.swayPitch > 2 ) cg.swayPitch = 2;
		if ( cg.swayPitch < -2 ) cg.swayPitch = -2;
		cg.kick -= cg.kick * ( cg.frametime > 60 ? 1 : cg.frametime * 0.016f );
	}
}

static float sprintFrac;

static void ViewWeapon( void ) {
	playerState_t	*ps;
	const weaponData_t	*wd;
	refEntity_t		gun, flash;
	vec3_t			angles, axis[3];
	float			x, y, z, a, hip, f, t, pitch, yaw, roll, bx, by;
	int				w, i, att;
	const float		*sight;
	float			eye, muzzle;

	ps = &cg.predicted;
	w = ps->weapon;
	VectorCopy( cg.refdef.vieworg, cg.muzzleWorld );
	cg.muzzleWorld[2] -= 6;
	if ( w <= 0 || w >= WP_GRENADE || ps->stats[STAT_HEALTH] <= 0 || ps->persistant[PERS_TEAM] == TEAM_SPECTATOR || CG_Gunship() ) {
		return;
	}
	att = BG_Attachment( ps, w );
	if ( w == WP_SNIPER && cg.ads > 0.9f ) {
		return;		// looking through the scope
	}
	wd = &weaponData[w];
	a = cg.ads * cg.ads * ( 3 - 2 * cg.ads );
	hip = 1 - a;

	sprintFrac += ( ( ( ps->pm_flags & PMF_SPRINTING ) ? 1.0f : 0.0f ) - sprintFrac ) * ( cg.frametime > 90 ? 1 : cg.frametime * 0.011f );

	// forward, left, up
	sight = att == ATT_REDDOT ? wd->dot : att == ATT_ACOG ? wd->acog : wd->sight;
	eye = att == ATT_ACOG ? wd->eye - 3 : wd->eye;
	x = wd->hip[0] * hip + ( eye - sight[0] ) * a;
	y = wd->hip[1] * hip;
	z = wd->hip[2] * hip + ( -sight[1] ) * a;
	pitch = yaw = roll = 0;

	bx = cos( cg.bobCycle );
	by = -fabs( sin( cg.bobCycle ) );
	y += bx * cg.bobAmt * 0.55f * ( hip * 0.95f + 0.05f );
	z += by * cg.bobAmt * 0.45f * ( hip * 0.95f + 0.05f );
	y += cg.swayYaw * 0.35f * ( hip * 0.8f + 0.05f );
	z += cg.swayPitch * 0.3f * ( hip * 0.8f + 0.05f );
	yaw += cg.swayYaw * 1.6f * hip;
	pitch += cg.swayPitch * 1.6f * hip;
	z += sin( cg.time * 0.0017f ) * 0.08f * hip;

	// recoil pushes the gun back and tips it up
	x -= cg.kick * ( 1.1f - 0.55f * a );
	pitch -= cg.kick * ( 2.6f - 2.3f * a );

	if ( sprintFrac > 0.01f ) {
		y += 3.5f * sprintFrac;
		z -= 1.5f * sprintFrac;
		x -= 1.5f * sprintFrac;
		yaw += 42 * sprintFrac;
		pitch += 12 * sprintFrac;
		y += bx * sprintFrac * 0.9f;
	}
	if ( ps->weaponstate == WEAPON_RELOADING && cg.reloadLen > 0 ) {
		t = (float)( cg.time - cg.reloadStart ) / cg.reloadLen;
		if ( t >= 0 && t <= 1 ) {
			f = t < 0.2f ? t / 0.2f : t > 0.82f ? ( 1 - t ) / 0.18f : 1;
			z -= 3.2f * f;
			pitch += 8 * f;
			roll += 38 * f;
			yaw -= 8 * f;
			if ( t > 0.55f && t < 0.68f ) {
				z += sin( ( t - 0.55f ) / 0.13f * M_PI ) * 1.2f;
			}
		}
	}
	if ( ps->weaponstate == WEAPON_DROPPING || ps->weaponstate == WEAPON_RAISING ) {
		f = ps->weaponstate == WEAPON_DROPPING ? 1 - ps->weaponTime / 180.0f : ps->weaponTime / 220.0f;
		if ( f < 0 ) f = 0;
		if ( f > 1 ) f = 1;
		z -= 9 * f;
		pitch += 30 * f;
	}
	if ( cg.time - cg.throwTime < 600 ) {
		f = sin( ( cg.time - cg.throwTime ) / 600.0f * M_PI );
		z -= 8 * f;
		roll -= 30 * f;
	}
	if ( cg.time - cg.meleeTime < 420 ) {
		f = sin( ( cg.time - cg.meleeTime ) / 420.0f * M_PI );
		x += 7 * f;
		y += 5 * f;
		yaw += 35 * f;
		roll -= 40 * f;
	}

	memset( &gun, 0, sizeof( gun ) );
	for ( i = 0 ; i < 3 ; i++ ) {
		gun.origin[i] = cg.refdef.vieworg[i] + cg.refdef.viewaxis[0][i] * x
			+ cg.refdef.viewaxis[1][i] * y + cg.refdef.viewaxis[2][i] * z;
	}
	VectorSet( angles, pitch, yaw, roll );
	AnglesToAxis( angles, axis );
	MatrixMultiply( axis, cg.refdef.viewaxis, gun.axis );
	gun.hModel = media.vweap[w];
	gun.renderfx = RF_DEPTHHACK | RF_FIRST_PERSON | RF_MINLIGHT | RF_LIGHTING_ORIGIN;
	VectorCopy( ps->origin, gun.lightingOrigin );
	CG_AddGun( &gun, w, att, BG_Camo( ps, w ), 1 );

	muzzle = wd->muzzle[0] + ( att == ATT_SILENCER ? 4.4f : 0 );
	VectorMA( gun.origin, muzzle, gun.axis[0], cg.muzzleWorld );
	VectorMA( cg.muzzleWorld, wd->muzzle[1], gun.axis[2], cg.muzzleWorld );

	if ( cg.time - cg.muzzleTime < 45 && w != WP_KNIFE ) {
		memset( &flash, 0, sizeof( flash ) );
		flash.reType = RT_SPRITE;
		VectorMA( cg.muzzleWorld, 1.5f, gun.axis[0], flash.origin );
		flash.radius = ( w == WP_SHOTGUN || w == WP_MAGNUM || w == WP_SNIPER ? 5.5f : 3.2f ) * ( 1 - a * 0.55f ) * ( 0.8f + random() * 0.4f );
		flash.rotation = rand() % 360;
		flash.customShader = media.flash;
		flash.renderfx = RF_DEPTHHACK | RF_FIRST_PERSON;
		flash.shaderRGBA[0] = 255;
		flash.shaderRGBA[1] = 215;
		flash.shaderRGBA[2] = 150;
		flash.shaderRGBA[3] = 255;
		trap_R_AddRefEntityToScene( &flash );
		trap_R_AddLightToScene( cg.muzzleWorld, 160, 1, 0.7f, 0.35f );
	}
}

void CG_DrawScene( void ) {
	int		i;

	if ( CG_KillcamActive() ) {
		// keep the live entities up to date while their past is on screen
		for ( i = 0 ; i < cg.snap->numEntities ; i++ ) {
			if ( cg_entities[cg.snap->entities[i].number].currentState.eType < ET_EVENTS ) {
				CalcEntityLerp( &cg_entities[cg.snap->entities[i].number] );
			}
		}
		CG_DrawKillcam();
		return;
	}
	CalcView();
	AddEntities();
	AddMarks();
	ViewWeapon();
	AddLocals();
	trap_S_Respatialize( cg.snap->ps.clientNum, cg.refdef.vieworg, cg.refdef.viewaxis, qfalse );
	trap_R_RenderScene( &cg.refdef );
}
