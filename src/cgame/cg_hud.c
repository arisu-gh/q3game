#include "cg_local.h"

// what the menus last saw bound to an action
static const char *CG_KeyLabel( const char *cvar, const char *fallback ) {
	char	buf[32];

	trap_Cvar_VariableStringBuffer( cvar, buf, sizeof( buf ) );
	return buf[0] ? va( "%s", buf ) : fallback;
}
#include "../shared/hl_draw.h"

static int initialized;

static qboolean Project( const vec3_t world, float *x, float *y ) {
	vec3_t	d;
	float	z, fx, fy;

	VectorSubtract( world, cg.refdef.vieworg, d );
	z = DotProduct( d, cg.refdef.viewaxis[0] );
	if ( z < 8 ) {
		return qfalse;
	}
	fx = tan( cg.refdef.fov_x * M_PI / 360 );
	fy = tan( cg.refdef.fov_y * M_PI / 360 );
	*x = scr_w / 2 * ( 1 - DotProduct( d, cg.refdef.viewaxis[1] ) / ( z * fx ) );
	*y = 240 * ( 1 - DotProduct( d, cg.refdef.viewaxis[2] ) / ( z * fy ) );
	return qtrue;
}

static void RankIcon( float x, float y, float size, int xp, int prestige ) {
	Draw_Tinted( x, y, size, size, trap_R_RegisterShaderNoMip( BG_RankIcon( BG_RankForXP( xp ), prestige ) ), colWhite );
}

// the Search and Destroy round, as the server last described it
static struct {
	int		state, timer, attack, carrier, site, round, hasBomb;
	vec3_t	bomb, sites[2];
} snd;

static void ParseSnd( void ) {
	char		*p, *tok;
	int			i, v[10];

	p = (char *)CG_ConfigString( CS_SND );
	for ( i = 0 ; i < 10 ; i++ ) {
		tok = COM_Parse( &p );
		v[i] = atoi( tok );
	}
	snd.state = v[0];
	snd.timer = v[1];
	snd.attack = v[2];
	snd.carrier = v[3];
	snd.site = v[4];
	snd.round = v[5];
	snd.hasBomb = v[6];
	VectorSet( snd.bomb, v[7], v[8], v[9] );
	p = (char *)CG_ConfigString( CS_SND_SITES );
	for ( i = 0 ; i < 6 ; i++ ) {
		tok = COM_Parse( &p );
		snd.sites[i / 3][i % 3] = atof( tok );
	}
}

static const char *Clock( void ) {
	int		msec;

	if ( cgs.gametype == GT_SND ) {
		return va( "Round %i", snd.round ? snd.round : 1 );
	}
	msec = cg.time - cgs.levelStartTime;
	if ( cgs.timelimit ) {
		msec = cgs.timelimit * 60000 - msec;
	}
	if ( msec < 0 ) {
		msec = 0;
	}
	return va( "%i:%02i", msec / 60000, ( msec / 1000 ) % 60 );
}

static const char *ModeName( void ) {
	return cgs.gametype == GT_SND ? "SEARCH AND DESTROY" : cgs.gametype == GT_TEAM ? "TEAM DEATHMATCH" : cgs.gametype == GT_GUNGAME ? "GUN GAME" : "FREE FOR ALL";
}

static int GGLevel( int score ) {
	return score >= NUM_GG_LEVELS ? NUM_GG_LEVELS : score < 0 ? 1 : score + 1;
}

// name tags over teammates, and over whoever is under the crosshair
static void NameTags( void ) {
	int			i, num;
	centity_t	*cent;
	vec3_t		p, end, zero, delta;
	float		x, y, w;
	trace_t		tr;
	qboolean	friendly;

	VectorClear( zero );
	for ( i = 0 ; i < cg.snap->numEntities ; i++ ) {
		cent = &cg_entities[cg.snap->entities[i].number];
		if ( cent->currentState.eType != ET_PLAYER || ( cent->currentState.eFlags & EF_DEAD ) ) {
			continue;
		}
		num = cent->currentState.clientNum;
		friendly = CG_IsFriend( num );
		VectorCopy( cent->lerpOrigin, p );
		p[2] += 38;
		if ( !Project( p, &x, &y ) ) {
			continue;
		}
		p[2] -= 18;
		trap_CM_BoxTrace( &tr, cg.refdef.vieworg, p, zero, zero, 0, CONTENTS_SOLID );
		if ( tr.fraction < 1.0f && !friendly ) {
			continue;
		}
		if ( friendly ) {
			w = Draw_Measure( cgs.clients[num].name, 10, font_body_w, 0 );
			RankIcon( x - w / 2 - 12, y - 9, 11, cgs.clients[num].xp, cgs.clients[num].prestige );
			Draw_Text( x, y - 9, 10, colGreen, cgs.clients[num].name, 1 );
			Draw_Rect( x - 1.5f, y + 4, 3, 3, colGreen );
		} else {
			VectorSubtract( p, cg.refdef.vieworg, delta );
			VectorNormalize( delta );
			VectorSubtract( p, cg.refdef.vieworg, end );
			if ( DotProduct( delta, cg.refdef.viewaxis[0] ) > 1.0f - 160.0f / ( VectorLengthSquared( end ) + 1 ) ) {
				cg.crosshairClient = num;
				cg.crosshairTime = cg.time;
				Draw_Text( scr_w / 2, 256, 11, colRed, cgs.clients[num].name, 1 );
			}
		}
	}
}

static void Scope( void ) {
	float	cx = scr_w / 2, s = 480;

	Draw_Tinted( cx - s / 2, 0, s, s, media.scope, colWhite );
	Draw_Rect( 0, 0, cx - s / 2 + 1, 480, colBlack );
	Draw_Rect( cx + s / 2 - 1, 0, cx - s / 2 + 1, 480, colBlack );
}

// chevron with range marks under it
static void AcogReticle( float cx, float cy ) {
	static vec4_t	red = { 1, 0.16f, 0.1f, 1 };
	int				i;

	for ( i = 0 ; i < 6 ; i++ ) {
		Draw_Rect( cx - i * 1.1f - 0.7f, cy + i * 1.2f, 1.4f, 1.4f, red );
		Draw_Rect( cx + i * 1.1f - 0.7f, cy + i * 1.2f, 1.4f, 1.4f, red );
	}
	Draw_Rect( cx - 0.6f, cy + 10, 1.2f, 30, colBlack );
	for ( i = 0 ; i < 3 ; i++ ) {
		Draw_Rect( cx - 6 + i * 1.5f, cy + 17 + i * 9, 12 - i * 3, 1, colBlack );
	}
}

static void Crosshair( void ) {
	playerState_t	*ps;
	float			cx, cy, gap, len, spread;
	vec4_t			col;
	int				w;

	ps = &cg.predicted;
	cx = scr_w / 2;
	cy = 240;
	w = ps->weapon;
	if ( ps->stats[STAT_HEALTH] <= 0 || w <= 0 || ps->persistant[PERS_TEAM] == TEAM_SPECTATOR ) {
		return;
	}
	if ( ( bg_weapons[w].flags & WF_SCOPE ) && cg.ads > 0.9f ) {
		Scope();
		return;
	}
	if ( cg.ads > 0.8f && BG_Attachment( ps, w ) == ATT_REDDOT ) {
		Draw_Tinted( cx - 4, cy - 4, 8, 8, media.dot, colWhite );
		return;
	}
	if ( cg.ads > 0.8f && BG_Attachment( ps, w ) == ATT_ACOG ) {
		AcogReticle( cx, cy );
		return;
	}
	if ( cg.ads > 0.35f || ( bg_weapons[w].flags & WF_SCOPE ) || ( ps->pm_flags & PMF_SPRINTING ) ) {
		return;
	}
	spread = BG_Spread( ps );
	gap = tan( spread * M_PI / 180 ) / tan( cg.refdef.fov_y * M_PI / 360 ) * 240 + 2.5f;
	len = 7;
	Vector4Set( col, 1, 1, 1, 0.9f * ( 1 - cg.ads * 2 ) );
	if ( w == WP_KNIFE ) {
		Draw_Rect( cx - 1, cy - 1, 2, 2, col );
		return;
	}
	Draw_Rect( cx - gap - len, cy - 0.9f, len, 1.8f, col );
	Draw_Rect( cx + gap, cy - 0.9f, len, 1.8f, col );
	Draw_Rect( cx - 0.9f, cy - gap - len, 1.8f, len, col );
	Draw_Rect( cx - 0.9f, cy + gap, 1.8f, len, col );
}

static void DamageFeedback( void ) {
	playerState_t	*ps;
	static int		lastDamageEvent;
	float			f, a, yaw, cx, cy, x, y;
	vec4_t			col;

	ps = &cg.snap->ps;
	if ( ps->damageEvent != lastDamageEvent ) {
		lastDamageEvent = ps->damageEvent;
		if ( ps->damageCount ) {
			cg.damageTime = cg.time;
			cg.damageAmount = ps->damageCount;
			cg.damageYaw = ( ps->damageYaw * 360.0f / 256 - cg.predicted.viewangles[YAW] ) * M_PI / 180;
			trap_S_StartLocalSound( media.pain, CHAN_LOCAL_SOUND );
		}
	}
	// red edges get stronger as health drops
	f = ps->stats[STAT_HEALTH] > 0 ? ( 70 - ps->stats[STAT_HEALTH] ) / 70.0f : 0.8f;
	if ( f < 0 ) f = 0;
	if ( cg.time - cg.damageTime < 500 ) {
		f += ( 500 - ( cg.time - cg.damageTime ) ) / 500.0f * 0.45f;
	}
	if ( f > 0.01f ) {
		Vector4Set( col, 0.55f, 0, 0, f > 0.95f ? 0.95f : f );
		Draw_Tinted( 0, 0, scr_w, 480, media.vignette, col );
	}
	// direction arc
	if ( cg.time - cg.damageTime < 1200 && ps->stats[STAT_HEALTH] > 0 ) {
		a = 1 - ( cg.time - cg.damageTime ) / 1200.0f;
		yaw = cg.damageYaw;
		cx = scr_w / 2;
		cy = 240;
		Vector4Set( col, 1, 0.15f, 0.1f, a );
		for ( f = -0.3f ; f <= 0.31f ; f += 0.06f ) {
			x = cx - sin( yaw + f ) * 62;
			y = cy - cos( yaw + f ) * 62;
			Draw_Rect( x - 2.5f, y - 2.5f, 5, 5, col );
		}
	}
}

static void HitMarker( void ) {
	int		hits, age;
	float	cx, cy, s;
	vec4_t	col;

	hits = cg.snap->ps.persistant[PERS_HITS];
	if ( hits != cg.oldHits ) {
		if ( hits > cg.oldHits ) {
			cg.hitTime = cg.time;
			trap_S_StartLocalSound( media.hit, CHAN_LOCAL );
		}
		cg.oldHits = hits;
	}
	cx = scr_w / 2;
	cy = 240;
	age = cg.time - cg.hitTime;
	if ( cg.hitTime && age < 180 ) {
		Vector4Set( col, 1, 1, 1, 1 - age / 180.0f );
		s = 20;
		if ( cg.time - cg.killTime < 200 ) {
			Vector4Set( col, 1, 0.25f, 0.2f, 1 );
			s = 26;
		}
		Draw_Tinted( cx - s / 2, cy - s / 2, s, s, media.hitmark, col );
	}
}

// score popups, kill confirmations, level ups and promotions
static void Announcements( void ) {
	float		cx = scr_w / 2, w;
	int			rank, level;
	const char	*s;

	if ( cg.killTime && cg.time - cg.killTime < 1600 ) {
		s = va( "You killed %s", cg.killText );
		Draw_Text( cx, 300, 13, colWhite, s, 1 );
	}
	if ( cg.xpTime && cg.time - cg.xpTime < 1600 && cg.time >= cg.xpTime ) {
		Draw_Head( cx + 18, 208, 18, colYellow, va( "+%i", cg.xpAmount ), 0 );
		Draw_Text( cx + 19, 228, 9, colText, cg.xpReason, 0 );
	}
	if ( cgs.gametype == GT_GUNGAME ) {
		level = GGLevel( cg.snap->ps.persistant[PERS_SCORE] );
		if ( level != cg.lastLevel ) {
			cg.lastLevel = level;
			cg.levelTime = cg.time;
		}
		if ( cg.time - cg.levelTime < 2500 && cg.time >= cg.levelTime ) {
			Draw_Head( cx, 96, 27, colYellow, va( "LEVEL %i OF %i", level, NUM_GG_LEVELS ), 1 );
			Draw_Text( cx, 128, 14, colWhite, bg_weapons[bg_ggLadder[level - 1]].name, 1 );
		}
	}
	if ( cg.rankTime && cg.time - cg.rankTime < 3500 && cg.time >= cg.rankTime ) {
		rank = BG_RankForXP( cg_xp.integer );
		s = BG_RankName( rank );
		w = Draw_Measure( s, 15, font_body_w, 0 );
		RankIcon( cx - w / 2 - 38, 150, 30, cg_xp.integer, cg_prestige.integer );
		Draw_Head( cx - w / 2, 149, 14, colYellow, "PROMOTED", 0 );
		Draw_Text( cx - w / 2, 167, 15, colWhite, s, 0 );
	}
}

static void Compass( void ) {
	static const char	*points[8] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
	float				cx = scr_w / 2, heading, diff;
	vec4_t				col;
	int					i;

	// map north is +y; bearings run clockwise
	heading = 90 - cg.viewangles[YAW];
	Vector4Set( col, 1, 1, 1, 0.55f );
	Draw_Rect( cx - 100, 28, 200, 1.2f, col );
	for ( i = 0 ; i < 24 ; i++ ) {
		diff = AngleNormalize180( i * 15 - heading );
		if ( fabs( diff ) > 90 ) {
			continue;
		}
		col[3] = 1 - fabs( diff ) / 100.0f;
		if ( i % 3 ) {
			Draw_Rect( cx + diff * 1.1f - 0.5f, 22, 1, 5, col );
		} else {
			vec4_t	t;

			Vector4Copy( fabs( diff ) < 12 ? colYellow : colWhite, t );
			t[3] = col[3];
			Draw_Text( cx + diff * 1.1f, 13, 11, t, points[i / 3], 1 );
		}
	}
}

// bottom left: where the match stands
static void ScoreBars( void ) {
	int			mine, theirs, limit, me, i;
	float		y;
	const char	*note = NULL;

	me = cg.snap->ps.persistant[PERS_SCORE];
	limit = cgs.fraglimit > 0 ? cgs.fraglimit : 30;
	if ( cgs.gametype == GT_SND ) {
		limit = cgs.sndRounds > 0 ? cgs.sndRounds : 6;
	}
	if ( TEAM_GAME( cgs.gametype ) ) {
		i = cg.snap->ps.persistant[PERS_TEAM] == TEAM_BLUE;
		mine = i ? cgs.scores2 : cgs.scores1;
		theirs = i ? cgs.scores1 : cgs.scores2;
		note = va( cgs.gametype == GT_SND ? "First to %i rounds" : "First to %i", limit );
	} else if ( cgs.gametype == GT_GUNGAME ) {
		mine = GGLevel( me );
		theirs = GGLevel( cgs.scores1 );
		limit = NUM_GG_LEVELS;
		i = mine - 1;
		note = va( "%s  %i/%i kills  -  next: %s", bg_weapons[bg_ggLadder[i]].name,
			cg.snap->ps.persistant[PERS_GG_KILLS], mine == NUM_GG_LEVELS ? 1 : cgs.ggKills,
			mine < NUM_GG_LEVELS ? bg_weapons[bg_ggLadder[i + 1]].name : "victory" );
	} else {
		mine = me;
		theirs = me >= cgs.scores1 ? cgs.scores2 : cgs.scores1;
		note = va( "First to %i", limit );
	}

	y = 408;
	Draw_Grad( 0, y - 6, 260, 76, colPanel, qfalse );
	Draw_Text( 20, y, 11, colDim, va( "%s   %s", ModeName(), Clock() ), 0 );
	for ( i = 0 ; i < 2 ; i++ ) {
		int		v = i ? theirs : mine;
		float	f = (float)v / limit;

		f = f < 0 ? 0 : f > 1 ? 1 : f;
		Draw_Text( 20, y + 15 + i * 16, 15, colWhite, va( "%i", v ), 0 );
		Draw_Rect( 48, y + 19 + i * 16, 180, 9, colPanel );
		Draw_Rect( 48, y + 19 + i * 16, 180 * f, 9, i ? colRed : colGreen );
	}
	Draw_Text( 20, y + 49, 10, colText, note, 0 );
}

static void StatusBar( void ) {
	playerState_t	*ps;
	int				w, clip, reserve, health, i, mag;
	float			right, f, step;
	const float		*col;
	vec4_t			spent;

	ps = &cg.predicted;
	health = cg.snap->ps.stats[STAT_HEALTH];
	w = ps->weapon;
	if ( w <= 0 || health <= 0 ) {
		return;
	}
	right = scr_w - 20;
	Draw_Grad( scr_w - 270, 398, 270, 82, colPanel, qtrue );

	// stamina, only while some is missing
	if ( ps->ammo[HL_STAMINA] < STAMINA_MAX ) {
		f = (float)ps->ammo[HL_STAMINA] / STAMINA_MAX;
		Draw_Rect( scr_w / 2 - 60, 424, 120, 4, colLine );
		Draw_Rect( scr_w / 2 - 60, 424, 120 * f, 4, ( ps->stats[STAT_FLAGS] & FLAG_WINDED ) ? colRed : colWhite );
	}

	Draw_Text( right, 403, 12, colText, bg_weapons[w].name, 2 );
	mag = BG_MagSize( w, BG_Attachment( ps, w ) );
	if ( mag ) {
		clip = *BG_Clip( (playerState_t *)ps, w );
		reserve = w == ps->stats[STAT_PRIMARY] ? ps->stats[STAT_RESERVE_PRI] : ps->stats[STAT_RESERVE_SEC];
		col = clip <= mag / 4 ? colRed : colWhite;
		Draw_Head( right - 42, 417, 38, col, va( "%i", clip ), 2 );
		Draw_Text( right, 440, 17, colDim, va( "/ %i", reserve ), 2 );
		// one tick per round in the magazine
		step = mag > 40 ? 1.9f : 4.6f;
		Vector4Set( spent, 0.95f, 0.93f, 0.85f, 0.22f );
		for ( i = 0 ; i < mag ; i++ ) {
			Draw_Rect( right - ( mag - i ) * step, 464, step * 0.6f, 10, i < clip ? colTitle : spent );
		}
		if ( ps->weaponstate == WEAPON_RELOADING && cg.reloadLen > 0 ) {
			f = (float)( cg.time - cg.reloadStart ) / cg.reloadLen;
			if ( f > 1 ) f = 1;
			Draw_Text( scr_w / 2, 266, 11, colWhite, "RELOADING", 1 );
			Draw_Rect( scr_w / 2 - 30, 281, 60, 2.5f, colPanel );
			Draw_Rect( scr_w / 2 - 30, 281, 60 * f, 2.5f, colYellow );
		} else if ( !clip && !reserve ) {
			Draw_Text( scr_w / 2, 266, 12, colRed, "NO AMMO", 1 );
		} else if ( clip <= mag / 4 ) {
			Draw_Text( scr_w / 2, 266, 11, colYellow, va( "[%s] Reload", CG_KeyLabel( "hl_key_reload", "R" ) ), 1 );
		}
	}
	if ( BG_Attachment( ps, w ) == ATT_LAUNCHER ) {
		Draw_Text( right - 90, 424, 11, ps->ammo[HL_GL_AMMO] ? colYellow : colDim,
			va( "[%s] M203  x%i", CG_KeyLabel( "hl_key_gl", "B" ), ps->ammo[HL_GL_AMMO] ), 2 );
	}
	if ( cgs.gametype != GT_GUNGAME ) {
		for ( i = 0 ; i < ps->stats[STAT_GRENADES] ; i++ ) {
			Draw_Rect( right - 140 - i * 9, 449, 6, 9, colOlive );
			Draw_Rect( right - 138.5f - i * 9, 446, 3, 3, colOlive );
		}
	}
}

// thin progress line toward the next rank
static void XPBar( void ) {
	int		rank, lo, hi;

	rank = BG_RankForXP( cg_xp.integer );
	if ( rank >= NUM_RANKS - 1 ) {
		return;
	}
	lo = BG_XPForRank( rank );
	hi = BG_XPForRank( rank + 1 );
	Draw_Rect( 0, 477.5f, scr_w, 2.5f, colPanel );
	Draw_Rect( 0, 477.5f, scr_w * ( cg_xp.integer - lo ) / ( hi - lo ), 2.5f, colYellow );
}

static void Feeds( void ) {
	int		i;
	float	y;

	y = 14;
	for ( i = 0 ; i < MAX_FEED ; i++ ) {
		if ( cg.feed[i].time && cg.time - cg.feed[i].time < 5000 && cg.time >= cg.feed[i].time ) {
			Draw_Text( scr_w - 18, y, 12, colWhite, cg.feed[i].text, 2 );
			y += 14;
		}
	}
	y = 330;
	for ( i = 0 ; i < MAX_FEED ; i++ ) {
		if ( cg.chat[i].time && cg.time - cg.chat[i].time < 7000 && cg.time >= cg.chat[i].time ) {
			Draw_Text( 20, y, 11, colWhite, cg.chat[i].text, 0 );
			y += 13;
		}
	}
}

#define BOARD_W		520

static float TeamList( float y, int team, const float *color, const char *title, int total ) {
	int				i, c;
	clientInfo_t	*ci;
	float			x;
	const float		*text;
	qboolean		gg = cgs.gametype == GT_GUNGAME;

	x = ( scr_w - BOARD_W ) / 2;
	Draw_Rect( x, y, BOARD_W, 21, colPanel );
	Draw_Grad( x, y, BOARD_W, 21, color, qfalse );
	Draw_Text( x + 14, y + 3, 14, colWhite, title, 0 );
	if ( total >= 0 ) {
		Draw_Head( x + BOARD_W - 14, y + 1, 16, colWhite, va( "%i", total ), 2 );
	}
	y += 21;
	Draw_Rect( x, y, BOARD_W, 14, colPanel );
	Draw_Text( x + 36, y + 2, 9, colDim, "Name", 0 );
	if ( gg ) {
		Draw_Text( x + 424, y + 2, 9, colDim, "Level", 2 );
	} else {
		Draw_Text( x + 344, y + 2, 9, colDim, "Score", 2 );
		Draw_Text( x + 424, y + 2, 9, colDim, "Kills", 2 );
	}
	Draw_Text( x + BOARD_W - 14, y + 2, 9, colDim, "Deaths", 2 );
	y += 14;
	for ( i = 0 ; i < cg.numScores ; i++ ) {
		c = cg.sortedScores[i];
		ci = &cgs.clients[c];
		if ( !ci->valid || ( team >= 0 && ci->team != team ) || ( team < 0 && ci->team == TEAM_SPECTATOR ) ) {
			continue;
		}
		Draw_Rect( x, y, BOARD_W, 17, colPanel );
		text = colText;
		if ( c == cg.snap->ps.clientNum ) {
			Draw_Rect( x, y, BOARD_W, 17, colBar );
			text = colWhite;
		}
		RankIcon( x + 14, y + 1, 15, ci->xp, ci->prestige );
		Draw_Text( x + 36, y + 2, 12, text, ci->name, 0 );
		if ( gg ) {
			Draw_Text( x + 424, y + 2, 12, text, va( "%i", GGLevel( ci->score ) ), 2 );
		} else {
			Draw_Text( x + 344, y + 2, 12, text, va( "%i", ci->score * XP_KILL ), 2 );
			Draw_Text( x + 424, y + 2, 12, text, va( "%i", ci->score ), 2 );
		}
		Draw_Text( x + BOARD_W - 14, y + 2, 12, text, va( "%i", ci->deaths ), 2 );
		y += 17;
	}
	return y + 7;
}

// sort by score, highest first
static void SortScores( void ) {
	int		i, j, t;

	for ( i = 1 ; i < cg.numScores ; i++ ) {
		t = cg.sortedScores[i];
		for ( j = i ; j > 0 && cgs.clients[cg.sortedScores[j - 1]].score < cgs.clients[t].score ; j-- ) {
			cg.sortedScores[j] = cg.sortedScores[j - 1];
		}
		cg.sortedScores[j] = t;
	}
}

static void Scoreboard( void ) {
	const char	*over;
	float		x, y;
	vec4_t		red, blue, olive;

	Vector4Set( red, 0.55f, 0.2f, 0.14f, 1 );
	Vector4Set( blue, 0.16f, 0.32f, 0.52f, 1 );
	Vector4Set( olive, 0.4f, 0.42f, 0.2f, 1 );
	SortScores();
	x = ( scr_w - BOARD_W ) / 2;
	over = CG_ConfigString( CS_INTERMISSION );
	y = 30;
	Draw_Rect( x, y, BOARD_W, 34, colBlack );
	Draw_Head( x + 14, y + 5, 19, colYellow, over[0] ? over : ModeName(), 0 );
	Draw_Text( x + BOARD_W - 14, y + 11, 12, colDim,
		va( "%s   -   %s   -   first to %i", cgs.mapname, Clock(),
			cgs.gametype == GT_GUNGAME ? NUM_GG_LEVELS : cgs.gametype == GT_SND ? cgs.sndRounds : cgs.fraglimit ), 2 );
	y += 34;
	if ( TEAM_GAME( cgs.gametype ) ) {
		y = TeamList( y, TEAM_RED, red, "RED", cgs.scores1 );
		y = TeamList( y, TEAM_BLUE, blue, "BLUE", cgs.scores2 );
	} else {
		y = TeamList( y, -1, olive, ModeName(), -1 );
	}
	Draw_Text( scr_w / 2, y, 11, colDim, over[0] ? "Next match starting..."
		: va( "%s   -   %i XP", BG_RankName( BG_RankForXP( cg_xp.integer ) ), cg_xp.integer ), 1 );
}

// streaks waiting to be used, and how close the next one is
static void Streaks( void ) {
	int		i;
	float	y = 350;

	if ( cgs.gametype == GT_GUNGAME ) {
		return;
	}
	for ( i = NUM_STREAKS - 1 ; i >= 0 ; i-- ) {
		if ( !cg.held[i] ) {
			continue;
		}
		Draw_Grad( scr_w - 210, y - 2, 210, 17, colPanel, qtrue );
		Draw_Text( scr_w - 20, y, 11, colWhite, va( "%s%s   [%s]", bg_streakNames[i],
			cg.held[i] > 1 ? va( " x%i", cg.held[i] ) : "", CG_KeyLabel( va( "hl_key_streak%i", i + 1 ), va( "%i", 4 + i ) ) ), 2 );
		y -= 19;
	}
	for ( i = 0 ; i < NUM_STREAKS && cg.streak % STREAK_CYCLE >= bg_streakKills[i] ; i++ ) {
	}
	if ( i < NUM_STREAKS ) {
		Draw_Text( scr_w - 20, 380, 10, colDim, va( "Killstreak %i   -   %s at %i", cg.streak, bg_streakNames[i],
			cg.streak - cg.streak % STREAK_CYCLE + bg_streakKills[i] ), 2 );
	}
}

static void Popups( void ) {
	float	cx = scr_w / 2;

	if ( cg.earnedTime && cg.time - cg.earnedTime < 3000 && cg.time >= cg.earnedTime ) {
		Draw_Head( cx, 76, 20, colYellow, va( "%s READY", bg_streakNames[cg.earned] ), 1 );
		Draw_Text( cx, 101, 12, colWhite, va( "Press %i to call it in", 4 + cg.earned ), 1 );
	}
	if ( cg.unlockTime && cg.time - cg.unlockTime < 3500 && cg.time >= cg.unlockTime ) {
		Draw_Head( cx, 344 - 92, 16, colYellow, cg.unlockTitle, 1 );
		Draw_Text( cx, 272, 11, colWhite, cg.unlockText, 1 );
	}
}

// the sky goes white when the MOAB lands
static void Moab( void ) {
	int		left;
	vec4_t	col;

	if ( !cg.moabAt ) {
		return;
	}
	left = cg.moabAt - cg.time;
	if ( left > 0 && left < 10000 ) {
		Draw_Head( scr_w / 2, 118, 30, colRed, va( "MOAB  %i", left / 1000 + 1 ), 1 );
	} else if ( left <= 0 && left > -3000 ) {
		if ( cg.moabPlayed != cg.moabAt ) {
			cg.moabPlayed = cg.moabAt;
			trap_S_StartLocalSound( media.nuke, CHAN_ANNOUNCER );
			cg.shake += 8;
		}
		Vector4Set( col, 1, 0.93f, 0.75f, 1 + left / 3000.0f );
		Draw_Rect( 0, 0, scr_w, 480, col );
	}
}

// the AC-130's camera: reticle per cannon, markers and the clock
static void GunshipHud( void ) {
	static const char	*names[NUM_SHIP_GUNS] = { "105 mm", "40 mm", "25 mm" };
	static vec4_t		tint = { 0.05f, 0.09f, 0.08f, 0.35f }, ink = { 0.93f, 0.96f, 0.93f, 0.9f };
	float				cx = scr_w / 2, cy = 240, x, y, f;
	centity_t			*cent;
	vec3_t				p;
	int					i, g = cg.acGun;

	Draw_Rect( 0, 0, scr_w, 480, tint );
	Draw_Tinted( 0, 0, scr_w, 480, media.vignette, colBlack );
	if ( g == GUN_105 ) {
		Draw_Rect( cx - 90, cy - 1, 70, 2, ink );
		Draw_Rect( cx + 20, cy - 1, 70, 2, ink );
		Draw_Rect( cx - 1, cy - 90, 2, 70, ink );
		Draw_Rect( cx - 1, cy + 20, 2, 70, ink );
		Draw_Rect( cx - 1.5f, cy - 1.5f, 3, 3, ink );
	} else if ( g == GUN_40 ) {
		Draw_Rect( cx - 46, cy - 1, 36, 2, ink );
		Draw_Rect( cx + 10, cy - 1, 36, 2, ink );
		Draw_Rect( cx - 1, cy - 46, 2, 36, ink );
		Draw_Rect( cx - 1, cy + 10, 2, 36, ink );
		for ( i = 1 ; i <= 3 ; i++ ) {
			Draw_Rect( cx - 6, cy + 14 + i * 9, 12, 1, ink );
		}
	} else {
		for ( i = -1 ; i <= 1 ; i += 2 ) {
			Draw_Rect( cx + i * 26 - 1, cy - 18, 2, 36, ink );
			Draw_Rect( cx + i * 26 - ( i < 0 ? 0 : 9 ), cy - 18, 10, 2, ink );
			Draw_Rect( cx + i * 26 - ( i < 0 ? 0 : 9 ), cy + 16, 10, 2, ink );
		}
		Draw_Rect( cx - 1, cy - 1, 2, 2, ink );
	}
	// who is who on the ground
	for ( i = 0 ; i < cg.snap->numEntities ; i++ ) {
		cent = &cg_entities[cg.snap->entities[i].number];
		if ( cent->currentState.eType != ET_PLAYER || ( cent->currentState.eFlags & EF_DEAD )
			|| cent->currentState.clientNum == cg.snap->ps.clientNum ) {
			continue;
		}
		VectorCopy( cent->lerpOrigin, p );
		if ( !Project( p, &x, &y ) ) {
			continue;
		}
		if ( CG_IsFriend( cent->currentState.clientNum ) ) {
			Draw_Rect( x - 5, y - 5, 10, 2, colGreen );
			Draw_Rect( x - 5, y + 3, 10, 2, colGreen );
			Draw_Rect( x - 5, y - 3, 2, 6, colGreen );
			Draw_Rect( x + 3, y - 3, 2, 6, colGreen );
		} else {
			Draw_Rect( x - 2, y - 14, 4, 4, colRed );
		}
	}
	// your own body is down there too
	VectorCopy( cg.predicted.origin, p );
	if ( Project( p, &x, &y ) ) {
		Draw_Text( x, y - 16, 10, colYellow, "YOU", 1 );
		Draw_Rect( x - 2, y - 2, 4, 4, colYellow );
	}

	Draw_Head( 24, 24, 20, colWhite, "AC-130", 0 );
	Draw_Text( 24, 50, 14, colWhite, va( "%i s", cg.snap->ps.ammo[HL_GUNSHIP_TIME] ), 0 );
	for ( i = 0 ; i < NUM_SHIP_GUNS ; i++ ) {
		Draw_Text( 24, 396 + i * 18, 13, i == g ? colYellow : colDim, va( "[%i]  %s", i + 1, names[i] ), 0 );
		// how far along each cannon's reload is
		f = cg.acCooldown[i] > 300 ? (float)( cg.acReady[i] - cg.time ) / cg.acCooldown[i] : 0;
		if ( f > 0 && f <= 1 ) {
			Draw_Rect( 104, 402 + i * 18, 40, 3, colPanel );
			Draw_Rect( 104, 402 + i * 18, 40 * ( 1 - f ), 3, colYellow );
		}
	}
	f = cg.acCooldown[g] > 300 ? (float)( cg.acReady[g] - cg.time ) / cg.acCooldown[g] : 0;
	if ( f > 0 && f <= 1 ) {
		Draw_Text( cx, 340, 11, colWhite, "RELOADING", 1 );
		Draw_Rect( cx - 40, 356, 80, 3, colPanel );
		Draw_Rect( cx - 40, 356, 80 * ( 1 - f ), 3, colYellow );
	}
}

static void KillcamOverlay( void ) {
	clientInfo_t	*ci = &cgs.clients[cg.kcKiller];
	float			cx = scr_w / 2, w, left;

	if ( IS_HELD( cg.kcWeapon ) && ( bg_weapons[cg.kcWeapon].flags & WF_SCOPE ) && cg.kcAds > 0.9f ) {
		Scope();
	} else if ( cg.kcAds > 0.8f && cg.kcAtt == ATT_REDDOT ) {
		Draw_Tinted( cx - 4, 236, 8, 8, media.dot, colWhite );
	} else if ( cg.kcAds > 0.8f && cg.kcAtt == ATT_ACOG ) {
		AcogReticle( cx, 240 );
	}
	Draw_Rect( 0, 0, scr_w, 52, colBlack );
	Draw_Rect( 0, 408, scr_w, 72, colBlack );
	Draw_Rect( 0, 52, scr_w, 1, colLine );
	Draw_Rect( 0, 407, scr_w, 1, colLine );
	Draw_Head( cx, 10, 27, colYellow, cg.kcFinal ? "FINAL KILL CAM" : "KILL CAM", 1 );

	w = Draw_Measure( ci->name, 18, font_body_w, 0 );
	left = cx - ( w + 40 ) / 2;
	RankIcon( left, 418, 32, ci->xp, ci->prestige );
	Draw_Text( left + 40, 416, 18, colWhite, ci->name, 0 );
	Draw_Text( left + 40, 437, 11, colDim, va( "%s   -   %s", BG_RankName( BG_RankForXP( ci->xp ) ), CG_ModName( cg.kcMod ) ), 0 );
	if ( !cg.kcFinal ) {
		Draw_Text( cx, 460, 11, colText, cgs.gametype == GT_SND ? "Click to skip" : "Click to skip and respawn", 1 );
	}
}

// an A or B flag floating over its spot in the world
static void Marker( const vec3_t at, const char *label, const float *col ) {
	vec3_t	p, d;
	float	x, y;

	VectorCopy( at, p );
	p[2] += 56;
	if ( !Project( p, &x, &y ) || x < 0 || x > scr_w || y < 40 || y > 440 ) {
		return;
	}
	Draw_Rect( x - 9, y - 9, 18, 18, colPanel );
	Draw_Text( x, y - 8, 13, col, label, 1 );
	VectorSubtract( at, cg.predicted.origin, d );
	Draw_Text( x, y + 11, 9, colDim, va( "%i m", (int)( VectorLength( d ) / 39 ) ), 1 );
}

static void SndHud( void ) {
	float		cx = scr_w / 2, f, dx, dy;
	int			left, i, team, attacking, dead;
	const char	*prompt = NULL;

	team = cg.snap->ps.persistant[PERS_TEAM];
	attacking = team == snd.attack;
	dead = cg.snap->ps.stats[STAT_HEALTH] <= 0;
	left = snd.timer - cg.time;
	if ( left < 0 ) {
		left = 0;
	}
	if ( snd.state == SND_PLANTED ) {
		Draw_Head( cx, 40, 20, colRed, va( "BOMB  0:%02i", ( left + 999 ) / 1000 ), 1 );
		// beeps come faster as it runs down
		if ( cg.time >= cg.nextBeep ) {
			cg.nextBeep = cg.time + ( left > 20000 ? 1000 : left > 8000 ? 500 : 200 );
			trap_S_StartSound( snd.bomb, ENTITYNUM_WORLD, CHAN_AUTO, media.beep );
		}
	} else if ( snd.state == SND_PLAY ) {
		Draw_Head( cx, 40, 20, colWhite, va( "%i:%02i", left / 60000, ( left / 1000 ) % 60 ), 1 );
	} else {
		Draw_Head( cx, 40, 16, colDim, snd.state == SND_WAIT ? "GET READY" : "ROUND OVER", 1 );
	}
	if ( team != TEAM_SPECTATOR && snd.state != SND_WAIT && !dead ) {
		Draw_Text( cx, 62, 11, attacking ? colYellow : colGreen, attacking ? "ATTACK  -  destroy A or B" : "DEFEND  -  protect A and B", 1 );
	}

	if ( snd.state == SND_PLANTED ) {
		Marker( snd.bomb, snd.site ? "B" : "A", colRed );
	} else {
		for ( i = 0 ; i < 2 ; i++ ) {
			Marker( snd.sites[i], i ? "B" : "A", attacking ? colYellow : colGreen );
		}
		if ( snd.hasBomb && attacking ) {
			Marker( snd.bomb, "BOMB", colYellow );
		}
	}
	if ( dead ) {
		cg.progMsec = 0;
		return;
	}
	if ( snd.state == SND_PLAY && snd.carrier == cg.snap->ps.clientNum ) {
		Draw_Text( scr_w - 20, 366, 12, colYellow, "You have the bomb", 2 );
		for ( i = 0 ; i < 2 ; i++ ) {
			dx = cg.predicted.origin[0] - snd.sites[i][0];
			dy = cg.predicted.origin[1] - snd.sites[i][1];
			if ( fabs( dx ) < 104 && fabs( dy ) < 104 ) {
				prompt = va( "Hold %s to plant", CG_KeyLabel( "hl_key_use", "E / X" ) );
			}
		}
	} else if ( snd.state == SND_PLAY && attacking ) {
		// standing on a site without the bomb: say why nothing happens
		for ( i = 0 ; i < 2 ; i++ ) {
			dx = cg.predicted.origin[0] - snd.sites[i][0];
			dy = cg.predicted.origin[1] - snd.sites[i][1];
			if ( fabs( dx ) < 104 && fabs( dy ) < 104 ) {
				prompt = snd.hasBomb ? "Pick up the bomb to plant" : "A teammate has the bomb";
			}
		}
	} else if ( snd.state == SND_PLANTED && !attacking && Distance( cg.predicted.origin, snd.bomb ) < 72 ) {
		prompt = va( "Hold %s to defuse", CG_KeyLabel( "hl_key_use", "E / X" ) );
	}
	if ( cg.progMsec > 0 ) {
		f = (float)( cg.time - cg.progStart ) / cg.progMsec;
		f = f < 0 ? 0 : f > 1 ? 1 : f;
		Draw_Text( cx, 330, 12, colWhite, snd.state == SND_PLANTED ? "Defusing" : "Planting", 1 );
		Draw_Rect( cx - 70, 348, 140, 6, colPanel );
		Draw_Rect( cx - 70, 348, 140 * f, 6, colYellow );
	} else if ( prompt ) {
		Draw_Text( cx, 336, 13, colWhite, prompt, 1 );
	}
}

void CG_DrawHud( void ) {
	int			dead;
	qboolean	over;

	if ( !initialized ) {
		Draw_Init( cgs.glconfig.vidWidth, cgs.glconfig.vidHeight );
		initialized = 1;
	}
	trap_Cvar_Update( &cg_draw2D );
	trap_Cvar_Update( &cg_xp );
	trap_Cvar_Update( &cg_prestige );
	if ( !cg_draw2D.integer ) {
		return;
	}
	if ( cgs.gametype == GT_SND ) {
		ParseSnd();
	}
	over = CG_ConfigString( CS_INTERMISSION )[0] != 0;
	dead = cg.snap->ps.stats[STAT_HEALTH] <= 0;
	if ( over && cg.kcFinal && cg.kcState != KC_OFF ) {
		if ( cg.kcState == KC_PLAYING ) {
			KillcamOverlay();
		} else {
			Announcements();
		}
		return;
	}
	if ( over ) {
		if ( cg.time - cg.scoresRequested > 1500 ) {
			cg.scoresRequested = cg.time;
			trap_SendClientCommand( "score" );
		}
		Scoreboard();
		Announcements();
		return;
	}
	if ( cg.kcState == KC_PLAYING ) {
		KillcamOverlay();
		return;
	}
	Moab();
	if ( CG_Gunship() ) {
		GunshipHud();
		// flash when the body is hit; once it is down the banner says enough
		if ( !dead ) {
			DamageFeedback();
		}
		HitMarker();
		Feeds();
		Popups();
		if ( dead ) {
			Draw_Text( scr_w / 2, 420, 13, colRed, "YOUR BODY IS DOWN  -  still on the guns", 1 );
		} else if ( cg.damageTime && cg.time - cg.damageTime < 1500 ) {
			Draw_Text( scr_w / 2, 420, 13, colRed, "YOU ARE TAKING FIRE", 1 );
		}
		if ( cg.centerTime && cg.time - cg.centerTime < 3000 && cg.time >= cg.centerTime ) {
			Draw_Text( scr_w / 2, 62, 15, colWhite, cg.centerText, 1 );
		}
		return;
	}
	DamageFeedback();
	NameTags();
	if ( !cg.showScores ) {
		Crosshair();
	}
	HitMarker();
	if ( cg.snap->ps.persistant[PERS_TEAM] == TEAM_SPECTATOR ) {
		Draw_Text( scr_w / 2, 436, 14, colWhite, "Spectating  -  press Esc to join", 1 );
	} else {
		StatusBar();
		if ( !cg.showScores ) {
			ScoreBars();
		}
		XPBar();
	}
	if ( !cg.showScores ) {
		Compass();
		Feeds();
		Announcements();
		Streaks();
		Popups();
	}
	if ( cg.centerTime && cg.time - cg.centerTime < 3000 && cg.time >= cg.centerTime ) {
		Draw_Text( scr_w / 2, 62, 15, colWhite, cg.centerText, 1 );
	}
	if ( cgs.gametype == GT_SND && !cg.showScores ) {
		SndHud();
	}
	if ( dead && cgs.gametype == GT_SND ) {
		if ( cg.snap->ps.persistant[PERS_TEAM] != TEAM_SPECTATOR ) {
			Draw_Text( scr_w / 2, 344, 12, colDim, cg.chase >= 0
				? va( "Watching %s   -   click for the next", cgs.clients[cg.chase].name ) : "Waiting for the next round", 1 );
		}
	} else if ( dead && cg.snap->ps.persistant[PERS_TEAM] != TEAM_SPECTATOR ) {
		Draw_Text( scr_w / 2, 344, 12, colDim, cgs.gametype == GT_GUNGAME ? "Click to respawn"
			: "Click to respawn   -   [L] change class", 1 );
	}
	if ( cg.showScores ) {
		if ( cg.time - cg.scoresRequested > 1000 ) {
			cg.scoresRequested = cg.time;
			trap_SendClientCommand( "score" );
		}
		Scoreboard();
	}
}
