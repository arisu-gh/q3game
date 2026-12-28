#include "cg_local.h"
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

// name tags over teammates, and over whoever is under the crosshair
static void NameTags( void ) {
	int			i, num;
	centity_t	*cent;
	vec3_t		p, end, zero, delta;
	float		x, y;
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
			Draw_Text( x, y - 8, 8, colBlue, cgs.clients[num].name, 1 );
			Draw_Rect( x - 2, y + 1, 4, 4, colBlue );
		} else {
			VectorSubtract( p, cg.refdef.vieworg, delta );
			VectorNormalize( delta );
			VectorSubtract( p, cg.refdef.vieworg, end );
			if ( DotProduct( delta, cg.refdef.viewaxis[0] ) > 1.0f - 160.0f / ( VectorLengthSquared( end ) + 1 ) ) {
				cg.crosshairClient = num;
				cg.crosshairTime = cg.time;
				Draw_Text( scr_w / 2, 258, 9, colRed, cgs.clients[num].name, 1 );
			}
		}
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
	if ( w == WP_SNIPER && cg.ads > 0.9f ) {
		float	s = 480;

		trap_R_SetColor( colWhite );
		Draw_Pic( cx - s / 2, 0, s, s, media.scope );
		trap_R_SetColor( NULL );
		colShadow[3] = 1;
		Draw_Rect( 0, 0, cx - s / 2 + 1, 480, colShadow );
		Draw_Rect( cx + s / 2 - 1, 0, cx - s / 2 + 1, 480, colShadow );
		colShadow[3] = 0.75f;
		return;
	}
	if ( cg.ads > 0.8f && w == WP_AR ) {
		trap_R_SetColor( colWhite );
		Draw_Pic( cx - 4, cy - 4, 8, 8, media.dot );
		trap_R_SetColor( NULL );
		return;
	}
	if ( cg.ads > 0.35f || w == WP_SNIPER || ( ps->pm_flags & PMF_SPRINTING ) ) {
		return;
	}
	spread = BG_Spread( ps );
	gap = tan( spread * M_PI / 180 ) / tan( cg.refdef.fov_y * M_PI / 360 ) * 240 + 2.5f;
	len = 6;
	Vector4Set( col, 1, 1, 1, 0.9f * ( 1 - cg.ads * 2 ) );
	if ( w == WP_KNIFE ) {
		Draw_Rect( cx - 1, cy - 1, 2, 2, col );
		return;
	}
	Draw_Rect( cx - gap - len, cy - 0.6f, len, 1.2f, col );
	Draw_Rect( cx + gap, cy - 0.6f, len, 1.2f, col );
	Draw_Rect( cx - 0.6f, cy - gap - len, 1.2f, len, col );
	Draw_Rect( cx - 0.6f, cy + gap, 1.2f, len, col );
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
		trap_R_SetColor( col );
		Draw_Pic( 0, 0, scr_w, 480, media.vignette );
		trap_R_SetColor( NULL );
	}
	// direction arc
	if ( cg.time - cg.damageTime < 1200 && ps->stats[STAT_HEALTH] > 0 ) {
		a = 1 - ( cg.time - cg.damageTime ) / 1200.0f;
		yaw = cg.damageYaw;
		cx = scr_w / 2;
		cy = 240;
		x = cx - sin( yaw ) * 62;
		y = cy - cos( yaw ) * 62;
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
		trap_R_SetColor( col );
		Draw_Pic( cx - s / 2, cy - s / 2, s, s, media.hitmark );
		trap_R_SetColor( NULL );
	}
	if ( cg.killTime && cg.time - cg.killTime < 1600 ) {
		Draw_Text( cx, 300, 13, colAccent, cg.killText, 1 );
		Draw_Text( cx, 315, 10, colWhite, "+1", 1 );
	}
}

static void StatusBar( void ) {
	playerState_t	*ps;
	int				w, clip, reserve, health, i;
	float			right, f;
	const float		*col;

	ps = &cg.predicted;
	if ( ps->persistant[PERS_TEAM] == TEAM_SPECTATOR ) {
		Draw_Text( scr_w / 2, 440, 11, colWhite, "SPECTATING  -  press Esc to join a team", 1 );
		return;
	}
	health = cg.snap->ps.stats[STAT_HEALTH];
	if ( health < 0 ) health = 0;
	col = health <= 35 ? colRed : colWhite;

	Draw_Rect( 14, 438, 142, 30, colPanel );
	Draw_Text( 22, 443, 20, col, va( "%i", health ), 0 );
	Draw_Rect( 66, 450, 82, 6, colShadow );
	Draw_Rect( 66, 450, 82 * health / 100.0f, 6, col );

	w = ps->weapon;
	if ( w <= 0 || health <= 0 ) {
		return;
	}
	right = scr_w - 14;
	Draw_Rect( right - 190, 416, 190, 52, colPanel );
	Draw_Text( right - 8, 421, 10, colDim, bg_weapons[w].name, 2 );
	if ( bg_weapons[w].mag ) {
		clip = ps->ammo[w];
		reserve = w == ps->stats[STAT_PRIMARY] ? ps->stats[STAT_RESERVE_PRI] : ps->stats[STAT_RESERVE_SEC];
		col = clip <= bg_weapons[w].mag / 4 ? colRed : colWhite;
		Draw_Text( right - 56, 436, 26, col, va( "%i", clip ), 2 );
		Draw_Text( right - 48, 446, 13, colDim, va( "/%i", reserve ), 0 );
		if ( ps->weaponstate == WEAPON_RELOADING && cg.reloadLen > 0 ) {
			f = (float)( cg.time - cg.reloadStart ) / cg.reloadLen;
			if ( f > 1 ) f = 1;
			Draw_Text( scr_w / 2, 268, 9, colWhite, "RELOADING", 1 );
			Draw_Rect( scr_w / 2 - 30, 280, 60, 2.5f, colShadow );
			Draw_Rect( scr_w / 2 - 30, 280, 60 * f, 2.5f, colAccent );
		} else if ( !clip && !reserve ) {
			Draw_Text( scr_w / 2, 268, 10, colRed, "NO AMMO", 1 );
		} else if ( clip <= bg_weapons[w].mag / 4 ) {
			Draw_Text( scr_w / 2, 268, 9, colAccent, "[R] RELOAD", 1 );
		}
	}
	if ( cgs.gametype != GT_GUNGAME ) {
		Draw_Text( right - 182, 424, 8, colDim, "FRAG [G]", 0 );
	}
	for ( i = 0 ; i < ps->stats[STAT_GRENADES] ; i++ ) {
		Draw_Rect( right - 182 + i * 9, 440, 6, 12, colAccent );
	}
}

static void ScoreHeader( void ) {
	int		msec, mine;
	float	cx;
	char	clock[16];

	cx = scr_w / 2;
	msec = cg.time - cgs.levelStartTime;
	if ( cgs.timelimit ) {
		msec = cgs.timelimit * 60000 - msec;
	}
	if ( msec < 0 ) msec = 0;
	Com_sprintf( clock, sizeof( clock ), "%i:%02i", msec / 60000, ( msec / 1000 ) % 60 );
	if ( cgs.gametype == GT_GUNGAME ) {
		int		lv = cg.snap->ps.persistant[PERS_SCORE] + 1;
		int		top = cgs.scores1 + 1;

		if ( lv > NUM_GG_LEVELS ) lv = NUM_GG_LEVELS;
		if ( top > NUM_GG_LEVELS ) top = NUM_GG_LEVELS;
		Draw_Rect( cx - 100, 8, 200, 56, colPanel );
		Draw_Text( cx, 11, 11, colWhite, clock, 1 );
		Draw_Text( cx, 26, 11, colAccent, va( "LEVEL %i OF %i", lv, NUM_GG_LEVELS ), 1 );
		Draw_Text( cx, 40, 8, colWhite, va( "%s  %i/%i KILLS", bg_weapons[bg_ggLadder[lv - 1]].name,
			cg.snap->ps.persistant[PERS_GG_KILLS], lv == NUM_GG_LEVELS ? 1 : cgs.ggKills ), 1 );
		Draw_Text( cx, 52, 7, colDim, va( "LEADER ON LEVEL %i", top ), 1 );
		return;
	}
	Draw_Rect( cx - 70, 8, 140, 30, colPanel );
	Draw_Text( cx, 11, 11, colWhite, clock, 1 );
	Draw_Text( cx, 26, 7, colDim, va( "%s TO %i", cgs.gametype == GT_TEAM ? "TDM" : "FFA", cgs.fraglimit ), 1 );
	if ( cgs.gametype == GT_TEAM ) {
		mine = cg.snap->ps.persistant[PERS_TEAM];
		Draw_Text( cx - 48, 14, 17, colRed, va( "%i", cgs.scores1 ), 1 );
		Draw_Text( cx + 48, 14, 17, colBlue, va( "%i", cgs.scores2 ), 1 );
		if ( mine == TEAM_RED || mine == TEAM_BLUE ) {
			Draw_Rect( cx + ( mine == TEAM_RED ? -62 : 34 ), 36, 28, 2, mine == TEAM_RED ? colRed : colBlue );
		}
	} else {
		Draw_Text( cx - 48, 14, 17, colAccent, va( "%i", cg.snap->ps.persistant[PERS_SCORE] ), 1 );
		Draw_Text( cx + 48, 14, 17, colDim, va( "%i", cgs.scores1 ), 1 );
	}
}

static void Feeds( void ) {
	int		i;
	float	y;

	y = 12;
	for ( i = 0 ; i < MAX_FEED ; i++ ) {
		if ( cg.feed[i].time && cg.time - cg.feed[i].time < 5000 && cg.time >= cg.feed[i].time ) {
			Draw_Text( scr_w - 12, y, 9, colWhite, cg.feed[i].text, 2 );
			y += 13;
		}
	}
	y = 360;
	for ( i = 0 ; i < MAX_FEED ; i++ ) {
		if ( cg.chat[i].time && cg.time - cg.chat[i].time < 7000 && cg.time >= cg.chat[i].time ) {
			Draw_Text( 14, y, 9, colWhite, cg.chat[i].text, 0 );
			y += 12;
		}
	}
}

static float TeamList( float y, int team, const float *color, const char *title ) {
	int				i, c;
	clientInfo_t	*ci;
	float			x;
	vec4_t			hl;

	x = scr_w / 2 - 170;
	Draw_Rect( x, y, 340, 16, color );
	Draw_Text( x + 6, y + 3, 10, colWhite, title, 0 );
	Draw_Text( x + 264, y + 3, 9, colWhite, cgs.gametype == GT_GUNGAME ? "LEVEL" : "K", 2 );
	Draw_Text( x + 328, y + 3, 9, colWhite, "D", 2 );
	y += 18;
	for ( i = 0 ; i < cg.numScores ; i++ ) {
		c = cg.sortedScores[i];
		ci = &cgs.clients[c];
		if ( !ci->valid || ( team >= 0 && ci->team != team ) || ( team < 0 && ci->team == TEAM_SPECTATOR ) ) {
			continue;
		}
		Draw_Rect( x, y, 340, 13, colPanel );
		if ( c == cg.snap->ps.clientNum ) {
			Vector4Set( hl, 1, 0.72f, 0.22f, 0.25f );
			Draw_Rect( x, y, 340, 13, hl );
		}
		Draw_Text( x + 6, y + 2, 9, colWhite, ci->name, 0 );
		Draw_Text( x + 264, y + 2, 9, colWhite, va( "%i", cgs.gametype != GT_GUNGAME ? ci->score
			: ci->score >= NUM_GG_LEVELS ? NUM_GG_LEVELS : ci->score + 1 ), 2 );
		Draw_Text( x + 328, y + 2, 9, colDim, va( "%i", ci->deaths ), 2 );
		y += 14;
	}
	return y + 8;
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
	float		y;
	vec4_t		red, blue, grey;

	Vector4Set( red, 0.55f, 0.12f, 0.1f, 0.9f );
	Vector4Set( blue, 0.1f, 0.28f, 0.55f, 0.9f );
	Vector4Set( grey, 0.2f, 0.22f, 0.22f, 0.9f );
	SortScores();
	over = CG_ConfigString( CS_INTERMISSION );
	y = 70;
	if ( over[0] ) {
		Draw_Text( scr_w / 2, 48, 18, colAccent, over, 1 );
		y = 78;
	}
	if ( cgs.gametype == GT_TEAM ) {
		y = TeamList( y, TEAM_RED, red, va( "RED  %i", cgs.scores1 ) );
		TeamList( y, TEAM_BLUE, blue, va( "BLUE  %i", cgs.scores2 ) );
	} else {
		TeamList( y, -1, grey, cgs.gametype == GT_GUNGAME ? "GUN GAME" : "FREE FOR ALL" );
	}
	if ( over[0] ) {
		Draw_Text( scr_w / 2, 445, 9, colDim, "Next match starting...", 1 );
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
	if ( !cg_draw2D.integer ) {
		return;
	}
	over = CG_ConfigString( CS_INTERMISSION )[0] != 0;
	dead = cg.snap->ps.stats[STAT_HEALTH] <= 0;
	if ( over ) {
		if ( cg.time - cg.scoresRequested > 1500 ) {
			cg.scoresRequested = cg.time;
			trap_SendClientCommand( "score" );
		}
		Scoreboard();
		return;
	}
	DamageFeedback();
	NameTags();
	if ( !cg.showScores ) {
		Crosshair();
	}
	HitMarker();
	StatusBar();
	ScoreHeader();
	Feeds();
	if ( cg.centerTime && cg.time - cg.centerTime < 3000 && cg.time >= cg.centerTime ) {
		Draw_Text( scr_w / 2, 110, 13, colWhite, cg.centerText, 1 );
	}
	if ( dead && cg.snap->ps.persistant[PERS_TEAM] != TEAM_SPECTATOR ) {
		Draw_Text( scr_w / 2, 340, 10, colDim, cgs.gametype == GT_GUNGAME ? "Click to respawn" : "Click to respawn   -   [L] change loadout", 1 );
	}
	if ( cg.showScores ) {
		if ( cg.time - cg.scoresRequested > 1000 ) {
			cg.scoresRequested = cg.time;
			trap_SendClientCommand( "score" );
		}
		Scoreboard();
	}
}
