// HARDLINE client game: setup, snapshots and prediction. vmMain must stay first.
#include "cg_local.h"

cg_t		cg;
cgs_t		cgs;
centity_t	cg_entities[MAX_GENTITIES];
media_t		media;
vmCvar_t	cg_fov, cg_sensAds, cg_loadout, cg_tracers, cg_draw2D, cg_killcam, cg_xp, cg_prestige;
vmCvar_t	cg_progress[WP_NUM_WEAPONS];

static void CG_Init( int serverMessageNum, int serverCommandSequence, int clientNum );
static qboolean CG_ConsoleCommand( void );
static void CG_Frame( int serverTime );

Q_EXPORT intptr_t vmMain( int command, int arg0, int arg1, int arg2 ) {
	switch ( command ) {
	case CG_INIT:
		CG_Init( arg0, arg1, arg2 );
		return 0;
	case CG_SHUTDOWN:
		return 0;
	case CG_CONSOLE_COMMAND:
		return CG_ConsoleCommand();
	case CG_DRAW_ACTIVE_FRAME:
		CG_Frame( arg0 );
		return 0;
	case CG_CROSSHAIR_PLAYER:
		return cg.time - cg.crosshairTime < 1000 ? cg.crosshairClient : -1;
	case CG_LAST_ATTACKER:
		return cg.snap ? cg.snap->ps.persistant[PERS_ATTACKER] : -1;
	case CG_KEY_EVENT:
	case CG_MOUSE_EVENT:
	case CG_EVENT_HANDLING:
		return 0;
	}
	return 0;
}

void QDECL CG_Printf( const char *fmt, ... ) {
	va_list		argptr;
	char		text[1024];

	va_start( argptr, fmt );
	Q_vsnprintf( text, sizeof( text ), fmt, argptr );
	va_end( argptr );
	trap_Print( text );
}

void QDECL Com_Error( int level, const char *error, ... ) {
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

const char *CG_ConfigString( int index ) {
	if ( index < 0 || index >= MAX_CONFIGSTRINGS ) {
		return "";
	}
	return cgs.gameState.stringData + cgs.gameState.stringOffsets[index];
}

int CG_Team( int clientNum ) {
	if ( clientNum < 0 || clientNum >= MAX_CLIENTS ) {
		return TEAM_FREE;
	}
	return cgs.clients[clientNum].team;
}

qboolean CG_IsFriend( int clientNum ) {
	return TEAM_GAME( cgs.gametype ) && cg.snap && CG_Team( clientNum ) == cg.snap->ps.persistant[PERS_TEAM];
}

static void CG_NewClientInfo( int num ) {
	clientInfo_t	*ci;
	const char		*s;

	ci = &cgs.clients[num];
	s = CG_ConfigString( CS_PLAYERS + num );
	if ( !s[0] ) {
		memset( ci, 0, sizeof( *ci ) );
		return;
	}
	ci->valid = qtrue;
	Q_strncpyz( ci->name, Info_ValueForKey( s, "n" ), sizeof( ci->name ) );
	ci->team = atoi( Info_ValueForKey( s, "t" ) );
	ci->xp = atoi( Info_ValueForKey( s, "x" ) );
	ci->prestige = atoi( Info_ValueForKey( s, "p" ) );
}

static void CG_ParseServerinfo( void ) {
	const char	*info;

	info = CG_ConfigString( CS_SERVERINFO );
	cgs.gametype = atoi( Info_ValueForKey( info, "g_gametype" ) );
	cgs.fraglimit = atoi( Info_ValueForKey( info, "fraglimit" ) );
	cgs.timelimit = atoi( Info_ValueForKey( info, "timelimit" ) );
	cgs.ggKills = atoi( Info_ValueForKey( info, "hl_ggKills" ) );
	cgs.sndRounds = atoi( Info_ValueForKey( info, "hl_sndRounds" ) );
	cgs.maxclients = atoi( Info_ValueForKey( info, "sv_maxclients" ) );
	Q_strncpyz( cgs.mapname, Info_ValueForKey( info, "mapname" ), sizeof( cgs.mapname ) );
}

static void CG_ReadConfigStrings( void ) {
	cgs.levelStartTime = atoi( CG_ConfigString( CS_LEVEL_START_TIME ) );
	cgs.scores1 = atoi( CG_ConfigString( CS_SCORES1 ) );
	cgs.scores2 = atoi( CG_ConfigString( CS_SCORES2 ) );
}

static void CG_RegisterMedia( void ) {
		int		i;

	for ( i = WP_KNIFE ; i < WP_NUM_WEAPONS ; i++ ) {
		if ( !IS_HELD( i ) ) {
			continue;
		}
		media.vweap[i] = trap_R_RegisterModel( va( "models/v_%s.md3", bg_weapons[i].file ) );
		media.wweap[i] = trap_R_RegisterModel( va( "models/w_%s.md3", bg_weapons[i].file ) );
		media.fire_s[i] = trap_S_RegisterSound( va( "sound/fire_%s.wav", bg_weapons[i].file ), qfalse );
	}
	for ( i = FIRST_GUN ; i <= LAST_GUN ; i++ ) {
		static const char	*keys[NUM_ATTACHMENTS] = { "irons", "dot", "sil", "grip", "ext", "acog", "gl" };
		int					a;

		if ( !IS_GUN( i ) ) {
			continue;
		}
		for ( a = 0 ; a < NUM_ATTACHMENTS ; a++ ) {
			// not every gun has every part
			if ( ( !a && !( bg_weapons[i].flags & ( WF_SCOPE | WF_ROCKET ) ) ) || ( a && BG_AttachKills( i, a ) >= 0 ) ) {
				media.att[i][a] = trap_R_RegisterModel( va( "models/a_%s_%s.md3", bg_weapons[i].file, keys[a] ) );
			}
		}
		for ( a = 1 ; a < NUM_CAMOS ; a++ ) {
			media.skin[i][a][0] = trap_R_RegisterSkin( va( "models/skins/%s_%s_w.skin", bg_weapons[i].file, bg_camoFiles[a] ) );
			media.skin[i][a][1] = trap_R_RegisterSkin( va( "models/skins/%s_%s_v.skin", bg_weapons[i].file, bg_camoFiles[a] ) );
		}
		if ( BG_AttachKills( i, ATT_SILENCER ) >= 0 ) {
			media.silenced[i] = trap_S_RegisterSound( va( "sound/fire_%s_sil.wav", bg_weapons[i].file ), qfalse );
		}
	}
	for ( i = 0 ; i < 2 ; i++ ) {
		media.skin[WP_KNIFE][CAMO_GOLD][i] = trap_R_RegisterSkin( va( "models/skins/knife_gold_%s.skin", i ? "v" : "w" ) );
	}
	media.rocket = trap_R_RegisterModel( "models/rocket.md3" );
	media.rocketLoop = trap_S_RegisterSound( "sound/rocket.wav", qfalse );
	media.jet = trap_R_RegisterModel( "models/jet.md3" );
	media.heli = trap_R_RegisterModel( "models/heli.md3" );
	media.rotor = trap_R_RegisterModel( "models/rotor.md3" );
	media.thermal = trap_R_RegisterShader( "thermal" );
	media.thunk = trap_S_RegisterSound( "sound/thunk.wav", qfalse );
	media.heliLoop = trap_S_RegisterSound( "sound/heli.wav", qfalse );
	media.jetPass = trap_S_RegisterSound( "sound/jet.wav", qfalse );
	media.siren = trap_S_RegisterSound( "sound/moab.wav", qfalse );
	media.nuke = trap_S_RegisterSound( "sound/moabhit.wav", qfalse );
	for ( i = 0 ; i < NUM_SHIP_GUNS ; i++ ) {
		media.ship[i] = trap_S_RegisterSound( va( "sound/ship%i.wav", i ), qfalse );
	}

	media.head = trap_R_RegisterModel( "models/p_head.md3" );
	media.torsoCloth = trap_R_RegisterModel( "models/p_torso.md3" );
	media.torsoGear = trap_R_RegisterModel( "models/p_vest.md3" );
	media.pelvis = trap_R_RegisterModel( "models/p_pelvis.md3" );
	media.uleg = trap_R_RegisterModel( "models/p_uleg.md3" );
	media.lleg = trap_R_RegisterModel( "models/p_lleg.md3" );
	media.boot = trap_R_RegisterModel( "models/p_boot.md3" );
	media.uarm = trap_R_RegisterModel( "models/p_uarm.md3" );
	media.farm = trap_R_RegisterModel( "models/p_farm.md3" );
	media.band = trap_R_RegisterModel( "models/p_band.md3" );
	media.nade = trap_R_RegisterModel( "models/w_grenade.md3" );
	media.bomb = trap_R_RegisterModel( "models/bomb.md3" );

	media.skinRed = trap_R_RegisterShader( "uniform_red" );
	media.skinBlue = trap_R_RegisterShader( "uniform_blue" );
	media.skinFfa[0] = trap_R_RegisterShader( "uniform_tan" );
	media.skinFfa[1] = trap_R_RegisterShader( "uniform_green" );
	media.bandRed = trap_R_RegisterShader( "band_red" );
	media.bandBlue = trap_R_RegisterShader( "band_blue" );

	media.tracer = trap_R_RegisterShader( "fx_tracer" );
	media.spark = trap_R_RegisterShader( "fx_spark" );
	media.smoke = trap_R_RegisterShader( "fx_smoke" );
	media.snow = trap_R_RegisterShader( "fx_snow" );
	media.flash = trap_R_RegisterShader( "fx_flash" );
	media.blood = trap_R_RegisterShader( "fx_blood" );
	media.fire = trap_R_RegisterShader( "fx_fire" );
	media.hole = trap_R_RegisterShader( "fx_hole" );
	media.scorch = trap_R_RegisterShader( "fx_scorch" );
	media.shadow = trap_R_RegisterShader( "fx_shadow" );
	media.dot = trap_R_RegisterShaderNoMip( "hud_dot" );
	media.vignette = trap_R_RegisterShaderNoMip( "hud_vignette" );
	media.scope = trap_R_RegisterShaderNoMip( "hud_scope" );
	media.arrow = trap_R_RegisterShaderNoMip( "hud_arrow" );
	media.hitmark = trap_R_RegisterShaderNoMip( "hud_hit" );

	media.reload = trap_S_RegisterSound( "sound/reload.wav", qfalse );
	media.empty = trap_S_RegisterSound( "sound/empty.wav", qfalse );
	media.raise = trap_S_RegisterSound( "sound/raise.wav", qfalse );
	for ( i = 0 ; i < 4 ; i++ ) {
		media.step[i] = trap_S_RegisterSound( va( "sound/step%i.wav", i + 1 ), qfalse );
	}
	media.jump = trap_S_RegisterSound( "sound/jump.wav", qfalse );
	media.land = trap_S_RegisterSound( "sound/land.wav", qfalse );
	media.pain = trap_S_RegisterSound( "sound/pain.wav", qfalse );
	media.death = trap_S_RegisterSound( "sound/death.wav", qfalse );
	media.hit = trap_S_RegisterSound( "sound/hit.wav", qfalse );
	media.kill = trap_S_RegisterSound( "sound/kill.wav", qfalse );
	media.explode = trap_S_RegisterSound( "sound/explode.wav", qfalse );
	media.bounce = trap_S_RegisterSound( "sound/bounce.wav", qfalse );
	media.throw_s = trap_S_RegisterSound( "sound/throw.wav", qfalse );
	media.melee = trap_S_RegisterSound( "sound/melee.wav", qfalse );
	media.impact = trap_S_RegisterSound( "sound/impact.wav", qfalse );
	media.spawn = trap_S_RegisterSound( "sound/spawn.wav", qfalse );
	media.beep = trap_S_RegisterSound( "sound/beep.wav", qfalse );
}

static void CG_Init( int serverMessageNum, int serverCommandSequence, int clientNum ) {
	int			i;
	static const char	*commands[] = { "+scores", "-scores", "weapon", "weapnext", "weapprev", NULL };

	memset( &cg, 0, sizeof( cg ) );
	memset( &cgs, 0, sizeof( cgs ) );
	memset( cg_entities, 0, sizeof( cg_entities ) );
	cg.clientNum = clientNum;
	CG_KillcamReset();
	cg.processedSnapshotNum = serverMessageNum;
	cg.serverCommandSequence = serverCommandSequence;

	trap_Cvar_Register( &cg_fov, "cg_fov", "85", CVAR_ARCHIVE );
	trap_Cvar_Register( &cg_sensAds, "cg_adsSensitivity", "1.0", CVAR_ARCHIVE );
	trap_Cvar_Register( &cg_loadout, "hl_loadout", "0 0 2", CVAR_USERINFO | CVAR_ARCHIVE );
	trap_Cvar_Register( &cg_tracers, "cg_tracers", "1", CVAR_ARCHIVE );
	trap_Cvar_Register( &cg_killcam, "cg_killcam", "1", CVAR_ARCHIVE );
	// your career lives in your config
	trap_Cvar_Register( &cg_xp, "hl_xp", "0", CVAR_USERINFO | CVAR_ARCHIVE );
	trap_Cvar_Register( &cg_prestige, "hl_prestige", "0", CVAR_USERINFO | CVAR_ARCHIVE );
	{
		vmCvar_t	v;

		trap_Cvar_Register( &v, "hl_stats", "0", CVAR_ARCHIVE );
	}
	trap_Cvar_Register( &cg_draw2D, "cg_draw2D", "1", 0 );
	for ( i = FIRST_GUN ; i <= LAST_GUN ; i++ ) {		// kills and headshots per gun
		if ( IS_GUN( i ) ) trap_Cvar_Register( &cg_progress[i], va( "hl_w%i", i ), "0 0", CVAR_ARCHIVE );
	}

	trap_GetGlconfig( &cgs.glconfig );
	trap_GetGameState( &cgs.gameState );
	CG_ParseServerinfo();
	CG_ReadConfigStrings();

	trap_CM_LoadMap( va( "maps/%s.bsp", cgs.mapname ) );
	trap_R_LoadWorldMap( va( "maps/%s.bsp", cgs.mapname ) );
	CG_RegisterMedia();
	for ( i = 0 ; i < MAX_CLIENTS ; i++ ) {
		CG_NewClientInfo( i );
	}
	for ( i = 0 ; commands[i] ; i++ ) {
		trap_AddCommand( commands[i] );
	}
	trap_AddCommand( "streak" );
	trap_AddCommand( "score" );
	trap_AddCommand( "team" );
	trap_AddCommand( "kill" );
	trap_AddCommand( "say" );
	trap_AddCommand( "say_team" );
}

static void CG_SelectWeapon( int w ) {
	if ( cg.snap && BG_HasWeapon( &cg.predicted, w ) ) {
		cg.weaponSelect = w;
	}
}

static void CG_CycleWeapon( void ) {
	int		pri, sec;

	if ( !cg.snap ) {
		return;
	}
	pri = cg.predicted.stats[STAT_PRIMARY];
	sec = cg.predicted.stats[STAT_SECONDARY];
	CG_SelectWeapon( cg.weaponSelect == pri ? sec : pri );
}

static qboolean CG_ConsoleCommand( void ) {
	char	cmd[64], arg[16];
	int		n;

	trap_Argv( 0, cmd, sizeof( cmd ) );
	if ( !Q_stricmp( cmd, "+scores" ) ) {
		cg.showScores = qtrue;
		if ( cg.time - cg.scoresRequested > 1000 ) {
			cg.scoresRequested = cg.time;
			trap_SendClientCommand( "score" );
		}
		return qtrue;
	}
	if ( !Q_stricmp( cmd, "-scores" ) ) {
		cg.showScores = qfalse;
		return qtrue;
	}
	if ( !Q_stricmp( cmd, "weapon" ) ) {
		trap_Argv( 1, arg, sizeof( arg ) );
		n = atoi( arg );
		if ( CG_Gunship() ) {		// 1 2 3 pick the cannon
			if ( n >= 1 && n <= NUM_SHIP_GUNS ) {
				cg.acGun = n - 1;
			}
			return qtrue;
		}
		if ( n == 1 ) {
			CG_SelectWeapon( cg.predicted.stats[STAT_PRIMARY] );
		} else if ( n == 2 ) {
			CG_SelectWeapon( cg.predicted.stats[STAT_SECONDARY] );
		} else if ( n == 3 ) {
			CG_SelectWeapon( WP_KNIFE );
		}
		return qtrue;
	}
	if ( !Q_stricmp( cmd, "weapnext" ) || !Q_stricmp( cmd, "weapprev" ) ) {
		if ( CG_Gunship() ) {
			cg.acGun = ( cg.acGun + ( !Q_stricmp( cmd, "weapnext" ) ? 1 : NUM_SHIP_GUNS - 1 ) ) % NUM_SHIP_GUNS;
			return qtrue;
		}
		CG_CycleWeapon();
		return qtrue;
	}
	return qfalse;
}

void CG_AddFeed( feed_t *list, const char *text ) {
	int		i;

	for ( i = 0 ; i < MAX_FEED - 1 ; i++ ) {
		list[i] = list[i + 1];
	}
	list[MAX_FEED - 1].time = cg.time;
	Q_strncpyz( list[MAX_FEED - 1].text, text, sizeof( list[0].text ) );
}


static void AwardXP( int amount, const char *reason ) {
	int		xp, rank, max;

	trap_Cvar_Update( &cg_xp );
	max = BG_XPForRank( NUM_RANKS - 1 );
	xp = cg_xp.integer;
	rank = BG_RankForXP( xp );
	xp += amount;
	if ( xp > max ) {
		xp = max;
	}
	trap_Cvar_Set( "hl_xp", va( "%i", xp ) );
	trap_Cvar_Update( &cg_xp );
	if ( BG_RankForXP( xp ) > rank ) {
		int		i;

		cg.rankTime = cg.time;
		// a new gun at this level gets its own banner
		for ( i = WP_AR ; i < WP_NUM_WEAPONS ; i++ ) {
			if ( IS_GUN( i ) && bg_weapons[i].level > rank + 1 && bg_weapons[i].level <= BG_RankForXP( xp ) + 1 ) {
				cg.unlockTime = cg.time;
				Q_strncpyz( cg.unlockTitle, "NEW WEAPON UNLOCKED", sizeof( cg.unlockTitle ) );
				Com_sprintf( cg.unlockText, sizeof( cg.unlockText ), "%s  -  equip it in Create a Class", bg_weapons[i].name );
			}
		}
		trap_S_StartLocalSound( media.kill, CHAN_LOCAL_SOUND );
	}
	// quick successive awards add up
	if ( cg.time - cg.xpTime > 1200 ) {
		cg.xpAmount = 0;
	}
	cg.xpAmount += amount;
	cg.xpTime = cg.time;
	Q_strncpyz( cg.xpReason, reason, sizeof( cg.xpReason ) );
}

static const char *CG_Arg( int n ) {
	static char	buf[1024];

	trap_Argv( n, buf, sizeof( buf ) );
	return buf;
}

// ---- career stats, kept as one archived cvar ----

static int	stats[NUM_STATS], statsMsec, statsSaved;
static qboolean	statsLoaded;

static void LoadStats( void ) {
	char	buf[256], *p;
	int		i;

	trap_Cvar_VariableStringBuffer( "hl_stats", buf, sizeof( buf ) );
	p = buf;
	for ( i = 0 ; i < NUM_STATS ; i++ ) {
		stats[i] = atoi( COM_Parse( &p ) );
	}
	statsLoaded = qtrue;
}

static void SaveStats( void ) {
	char	buf[256];
	int		i;

	buf[0] = 0;
	for ( i = 0 ; i < NUM_STATS ; i++ ) {
		Q_strcat( buf, sizeof( buf ), va( "%i ", stats[i] ) );
	}
	trap_Cvar_Set( "hl_stats", buf );
	statsSaved = cg.time;
}

static void AddStats( void ) {
	int		i, n;

	LoadStats();
	for ( i = 0 ; i < NUM_STATS ; i++ ) {
		n = atoi( CG_Arg( i + 1 ) );
		if ( n < 0 || n > 100 ) {
			continue;
		}
		if ( i == ST_BESTSTREAK ) {
			stats[i] = n > stats[i] ? n : stats[i];
		} else {
			stats[i] += n;
		}
	}
	SaveStats();
}

// time only counts while you are on a team and the match is running
void CG_CountTime( void ) {
	if ( !cg.snap || cg.snap->ps.persistant[PERS_TEAM] == TEAM_SPECTATOR
		|| CG_ConfigString( CS_INTERMISSION )[0] || cg.frametime <= 0 || cg.frametime > 1000 ) {
		return;
	}
	statsMsec += cg.frametime;
	if ( statsMsec >= 5000 || ( !statsLoaded && statsMsec >= 1000 ) ) {
		LoadStats();
		stats[ST_TIME] += statsMsec / 1000;
		statsMsec %= 1000;
		SaveStats();
	}
}

// a kill towards a gun's challenges
static void WeaponKill( int w, int headshot ) {
	int		kills, heads, a, c;

	if ( !IS_GUN( w ) ) {
		return;
	}
	// a rocket cannot score a headshot, so every kill counts towards its camos
	if ( bg_weapons[w].flags & WF_ROCKET ) {
		headshot = 1;
	}
	trap_Cvar_Update( &cg_progress[w] );
	BG_ParseProgress( cg_progress[w].string, &kills, &heads );
	kills++;
	heads += headshot ? 1 : 0;
	trap_Cvar_Set( va( "hl_w%i", w ), va( "%i %i", kills, heads ) );
	trap_Cvar_Update( &cg_progress[w] );

	for ( a = 1 ; a < NUM_ATTACHMENTS ; a++ ) {
		if ( BG_AttachKills( w, a ) == kills ) {
			cg.unlockTime = cg.time;
			Com_sprintf( cg.unlockTitle, sizeof( cg.unlockTitle ), "%s UNLOCKED", bg_attNames[a] );
			Com_sprintf( cg.unlockText, sizeof( cg.unlockText ), "%s  -  %i kills", bg_weapons[w].name, kills );
			AwardXP( CHALLENGE_XP, "Challenge Complete" );
		}
	}
	for ( c = 1 ; c < NUM_CAMOS ; c++ ) {
		if ( headshot && bg_camoHeads[c] == heads ) {
			cg.unlockTime = cg.time;
			Com_sprintf( cg.unlockTitle, sizeof( cg.unlockTitle ), "%s CAMO UNLOCKED", bg_camoNames[c] );
			Com_sprintf( cg.unlockText, sizeof( cg.unlockText ), "%s  -  %i headshots", bg_weapons[w].name, heads );
			AwardXP( CHALLENGE_XP, "Challenge Complete" );
		}
	}
}

static void CG_ServerCommand( void ) {
	const char	*cmd;
	int			i, n, c;

	cmd = CG_Arg( 0 );
	if ( !strcmp( cmd, "cs" ) ) {
		n = atoi( CG_Arg( 1 ) );
		trap_GetGameState( &cgs.gameState );
		if ( n == CS_SERVERINFO ) {
			CG_ParseServerinfo();
		} else if ( n >= CS_PLAYERS && n < CS_PLAYERS + MAX_CLIENTS ) {
			CG_NewClientInfo( n - CS_PLAYERS );
		} else {
			CG_ReadConfigStrings();
		}
	} else if ( !strcmp( cmd, "xp" ) ) {
		c = atoi( CG_Arg( 1 ) );
		if ( c > 0 && c <= 1000 ) {		// a server cannot hand out a career in one go
			AwardXP( c, CG_Arg( 2 ) );
		}
	} else if ( !strcmp( cmd, "st" ) ) {
		AddStats();
	} else if ( !strcmp( cmd, "wk" ) ) {
		n = atoi( CG_Arg( 1 ) );
		WeaponKill( n, atoi( CG_Arg( 2 ) ) );
	} else if ( !strcmp( cmd, "ks" ) ) {
		for ( i = 0 ; i < NUM_STREAKS ; i++ ) {
			cg.held[i] = atoi( CG_Arg( 1 + i ) );
		}
		n = atoi( CG_Arg( 5 ) );
		if ( n >= 0 && n < NUM_STREAKS ) {
			cg.earned = n;
			cg.earnedTime = cg.time;
			trap_S_StartLocalSound( media.kill, CHAN_ANNOUNCER );
		}
		cg.streak = atoi( CG_Arg( 6 ) );
	} else if ( !strcmp( cmd, "prog" ) ) {
		cg.progMsec = atoi( CG_Arg( 1 ) );
		cg.progStart = cg.time;
	} else if ( !strcmp( cmd, "fk" ) ) {
		CG_KillcamFinal( atoi( CG_Arg( 1 ) ), atoi( CG_Arg( 2 ) ), atoi( CG_Arg( 3 ) ), atoi( CG_Arg( 4 ) ) );
	} else if ( !strcmp( cmd, "air" ) ) {
		Q_strncpyz( cg.centerText, CG_Arg( 1 ), sizeof( cg.centerText ) );
		cg.centerTime = cg.time;
	} else if ( !strcmp( cmd, "moab" ) ) {
		cg.moabAt = atoi( CG_Arg( 1 ) );
		trap_S_StartLocalSound( media.siren, CHAN_ANNOUNCER );
	} else if ( !strcmp( cmd, "acfire" ) ) {
		n = atoi( CG_Arg( 1 ) );
		if ( n >= 0 && n < NUM_SHIP_GUNS ) {
			trap_S_StartLocalSound( media.ship[n], CHAN_WEAPON );
			cg.acCooldown[n] = atoi( CG_Arg( 2 ) );
			cg.acReady[n] = cg.time + cg.acCooldown[n];
			cg.shake += n == GUN_105 ? 1.6f : n == GUN_40 ? 0.6f : 0.12f;
		}
	} else if ( !strcmp( cmd, "print" ) ) {
		CG_Printf( "%s", CG_Arg( 1 ) );
	} else if ( !strcmp( cmd, "cp" ) ) {
		Q_strncpyz( cg.centerText, CG_Arg( 1 ), sizeof( cg.centerText ) );
		cg.centerTime = cg.time;
	} else if ( !strcmp( cmd, "chat" ) ) {
		cmd = CG_Arg( 1 );
		CG_AddFeed( cg.chat, cmd );
		CG_Printf( "%s\n", cmd );
	} else if ( !strcmp( cmd, "scores" ) ) {
		n = atoi( CG_Arg( 1 ) );
		if ( n > MAX_CLIENTS ) {
			n = MAX_CLIENTS;
		}
		cg.teamScores[0] = atoi( CG_Arg( 2 ) );
		cg.teamScores[1] = atoi( CG_Arg( 3 ) );
		cg.numScores = n;
		for ( i = 0 ; i < n ; i++ ) {
			c = atoi( CG_Arg( 4 + i * 3 ) ) & ( MAX_CLIENTS - 1 );
			cg.sortedScores[i] = c;
			cgs.clients[c].score = atoi( CG_Arg( 5 + i * 3 ) );
			cgs.clients[c].deaths = atoi( CG_Arg( 6 + i * 3 ) );
		}
	}
}

static void CG_TransitionEntity( centity_t *cent ) {
	entityState_t	*es;
	int				event;

	es = &cent->currentState;
	if ( es->eType > ET_EVENTS ) {
		// a temporary event entity: fire it once
		if ( cent->previousEvent ) {
			return;
		}
		cent->previousEvent = 1;
		CG_EntityEvent( cent, es->eType - ET_EVENTS, es->eventParm, es->pos.trBase );
		return;
	}
	if ( es->event == cent->previousEvent ) {
		return;
	}
	cent->previousEvent = es->event;
	event = es->event & ~EV_EVENT_BITS;
	if ( event ) {
		CG_EntityEvent( cent, event, es->eventParm, es->pos.trBase );
	}
}

static void CG_SetNextSnap( snapshot_t *snap ) {
	int				i;
	entityState_t	*es;
	centity_t		*cent;

	cg.nextSnap = snap;
	for ( i = 0 ; i < snap->numEntities ; i++ ) {
		es = &snap->entities[i];
		cent = &cg_entities[es->number];
		cent->nextState = *es;
		cent->interpolate = cent->currentValid && cent->currentState.eType == es->eType
			&& !( ( cent->currentState.eFlags ^ es->eFlags ) & EF_TELEPORT_BIT );
	}
}

static void CG_EnterSnapshot( snapshot_t *snap ) {
	int				i;
	entityState_t	*es;
	centity_t		*cent;

	// anything missing from this snapshot stops existing
	if ( cg.snap ) {
		for ( i = 0 ; i < cg.snap->numEntities ; i++ ) {
			cg_entities[cg.snap->entities[i].number].currentValid = qfalse;
		}
	}
	cg.snap = snap;
	while ( cg.serverCommandSequence < snap->serverCommandSequence ) {
		if ( trap_GetServerCommand( ++cg.serverCommandSequence ) ) {
			CG_ServerCommand();
		}
	}
	for ( i = 0 ; i < snap->numEntities ; i++ ) {
		es = &snap->entities[i];
		cent = &cg_entities[es->number];
		cent->currentState = *es;
		cent->currentValid = qtrue;
		cent->interpolate = qfalse;
		// forget old events if the slot sat unused for a while
		if ( cent->snapShotTime < snap->serverTime - EVENT_VALID_MSEC ) {
			cent->previousEvent = 0;
		}
		cent->snapShotTime = snap->serverTime;
		CG_TransitionEntity( cent );
	}
}

static snapshot_t *CG_ReadSnapshot( void ) {
	snapshot_t	*dest;

	while ( cg.processedSnapshotNum < cg.latestSnapshotNum ) {
		dest = ( cg.snap == &cg.activeSnapshots[0] ) ? &cg.activeSnapshots[1] : &cg.activeSnapshots[0];
		cg.processedSnapshotNum++;
		if ( trap_GetSnapshot( cg.processedSnapshotNum, dest ) ) {
			return dest;
		}
	}
	return NULL;
}

static void CG_ProcessSnapshots( void ) {
	int			n, serverTime;
	snapshot_t	*snap;

	trap_GetCurrentSnapshotNumber( &n, &serverTime );
	cg.latestSnapshotNum = n;
	while ( !cg.snap ) {
		snap = CG_ReadSnapshot();
		if ( !snap ) {
			return;
		}
		if ( !( snap->snapFlags & SNAPFLAG_NOT_ACTIVE ) ) {
			CG_EnterSnapshot( snap );
		}
	}
	while ( 1 ) {
		if ( !cg.nextSnap ) {
			snap = CG_ReadSnapshot();
			if ( !snap ) {
				break;
			}
			CG_SetNextSnap( snap );
		}
		if ( cg.time >= cg.snap->serverTime && cg.time < cg.nextSnap->serverTime ) {
			break;
		}
		snap = cg.nextSnap;
		cg.nextSnap = NULL;
		CG_EnterSnapshot( snap );
	}
	if ( cg.time < cg.snap->serverTime ) {
		cg.time = cg.snap->serverTime;
	}
}

// ---------------- prediction ----------------

static void CG_Trace( trace_t *result, const vec3_t start, const vec3_t mins, const vec3_t maxs,
					const vec3_t end, int skipNumber, int mask ) {
	int				i, x, zd, zu;
	trace_t			trace;
	entityState_t	*ent;
	centity_t		*cent;
	vec3_t			bmins, bmaxs;
	static vec3_t	zero = { 0, 0, 0 };

	trap_CM_BoxTrace( result, start, end, mins, maxs, 0, mask );
	result->entityNum = result->fraction != 1.0f ? ENTITYNUM_WORLD : ENTITYNUM_NONE;

	// clip against other players
	for ( i = 0 ; i < cg.snap->numEntities ; i++ ) {
		cent = &cg_entities[cg.snap->entities[i].number];
		ent = &cent->currentState;
		if ( ent->eType != ET_PLAYER || !ent->solid || ent->number == skipNumber || !( mask & CONTENTS_BODY ) ) {
			continue;
		}
		x = ent->solid & 255;
		zd = ( ent->solid >> 8 ) & 255;
		zu = ( ( ent->solid >> 16 ) & 255 ) - 32;
		bmins[0] = bmins[1] = -x;
		bmaxs[0] = bmaxs[1] = x;
		bmins[2] = -zd;
		bmaxs[2] = zu;
		trap_CM_TransformedBoxTrace( &trace, start, end, mins, maxs, trap_CM_TempBoxModel( bmins, bmaxs ),
			mask, cent->lerpOrigin, zero );
		if ( trace.allsolid || trace.fraction < result->fraction ) {
			trace.entityNum = ent->number;
			*result = trace;
		} else if ( trace.startsolid ) {
			result->startsolid = qtrue;
		}
		if ( result->allsolid ) {
			return;
		}
	}
}

static int CG_PointContents( const vec3_t point, int passEntityNum ) {
	return trap_CM_PointContents( point, 0 );
}

static void CG_PlayerstateEvents( void ) {
	int		i, seq;

	seq = cg.predicted.eventSequence;
	if ( seq < cg.eventSequence - MAX_PS_EVENTS ) {
		cg.eventSequence = seq;		// respawn or follow change
	}
	i = cg.eventSequence;
	if ( i < seq - MAX_PS_EVENTS ) {
		i = seq - MAX_PS_EVENTS;
	}
	for ( ; i < seq ; i++ ) {
		CG_PlayerEvent( cg.predicted.events[i & ( MAX_PS_EVENTS - 1 )], cg.predicted.eventParms[i & ( MAX_PS_EVENTS - 1 )] );
	}
	if ( seq > cg.eventSequence ) {
		cg.eventSequence = seq;
	}
}

static void CG_Predict( void ) {
	pmove_t			pm;
	playerState_t	old;
	int				current, num;
	usercmd_t		cmd, latest;
	int				i;

	if ( !cg.validPPS ) {
		cg.validPPS = qtrue;
		cg.predicted = cg.snap->ps;
		cg.eventSequence = cg.snap->ps.eventSequence;
	}
	// spectating someone or the match is over: just interpolate
	if ( ( cg.snap->ps.pm_flags & PMF_FOLLOW ) || cg.snap->ps.pm_type == PM_INTERMISSION ) {
		cg.predicted = cg.snap->ps;
		cg.eventSequence = cg.snap->ps.eventSequence;
		return;
	}

	old = cg.predicted;
	current = trap_GetCurrentCmdNumber();
	trap_GetUserCmd( current, &latest );
	cg.predicted = cg.snap->ps;

	memset( &pm, 0, sizeof( pm ) );
	pm.ps = &cg.predicted;
	pm.trace = CG_Trace;
	pm.pointcontents = CG_PointContents;

	for ( num = current - CMD_BACKUP + 1 ; num <= current ; num++ ) {
		if ( !trap_GetUserCmd( num, &cmd ) ) {
			continue;
		}
		if ( cmd.serverTime <= cg.predicted.commandTime || cmd.serverTime > latest.serverTime ) {
			continue;
		}
		pm.tracemask = cg.predicted.pm_type == PM_DEAD ? ( MASK_PLAYERSOLID & ~CONTENTS_BODY ) : MASK_PLAYERSOLID;
		if ( cg.predicted.pm_type == PM_SPECTATOR ) {
			pm.tracemask &= ~CONTENTS_BODY;
		}
		pm.cmd = cmd;
		Pmove( &pm );
	}

	// smooth out stair steps
	for ( i = cg.eventSequence ; i < cg.predicted.eventSequence ; i++ ) {
		int		ev = cg.predicted.events[i & ( MAX_PS_EVENTS - 1 )];

		if ( ev >= EV_STEP_4 && ev <= EV_STEP_16 ) {
			float	left = 0;

			if ( cg.time - cg.stepTime < 150 ) {
				left = cg.stepChange * ( 150 - ( cg.time - cg.stepTime ) ) / 150;
			}
			cg.stepChange = left + 4 * ( ev - EV_STEP_4 + 1 );
			if ( cg.stepChange > 32 ) {
				cg.stepChange = 32;
			}
			cg.stepTime = cg.time;
		}
	}
	CG_PlayerstateEvents();
}

static void CG_Frame( int serverTime ) {
	cg.oldTime = cg.time;
	cg.time = serverTime;

	trap_Cvar_Update( &cg_fov );
	trap_Cvar_Update( &cg_sensAds );
	trap_Cvar_Update( &cg_loadout );
	trap_Cvar_Update( &cg_tracers );
	trap_Cvar_Update( &cg_killcam );

	trap_S_ClearLoopingSounds( qfalse );
	trap_R_ClearScene();
	CG_ProcessSnapshots();
	if ( !cg.snap ) {
		return;
	}
	cg.frametime = cg.time - cg.oldTime;
	if ( cg.frametime < 0 ) {
		cg.frametime = 0;
	}

	CG_Predict();

	// follow the server's idea of our weapon after a respawn
	if ( cg.snap->ps.persistant[PERS_SPAWN_COUNT] != cg.lastSpawnCount ) {
		cg.lastSpawnCount = cg.snap->ps.persistant[PERS_SPAWN_COUNT];
		cg.weaponSelect = cg.snap->ps.stats[STAT_PRIMARY];
		cg.damageTime = 0;
		cg.deathTime = 0;
		cg.acGun = 0;
		trap_S_StartLocalSound( media.spawn, CHAN_LOCAL );
	}

	// Gun Game swaps weapons under us: never keep asking for one we lost
	if ( cg.snap->ps.stats[STAT_HEALTH] > 0 && !BG_HasWeapon( &cg.snap->ps, cg.weaponSelect ) ) {
		cg.weaponSelect = cg.snap->ps.stats[STAT_PRIMARY];
	}

	CG_DrawScene();
	CG_KillcamRecord();
	CG_CountTime();
	CG_DrawHud();
}
