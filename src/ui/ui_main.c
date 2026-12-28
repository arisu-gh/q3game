// HARDLINE menus. Immediate mode: each frame draws the buttons and acts on clicks.
#include "../q3/q_shared.h"
#include "../q3/tr_types.h"
#include "../shared/bg_public.h"
#include "../q3/ui_public.h"
#include "../q3/keycodes.h"

void trap_Error( const char *s );
void trap_Print( const char *s );
void trap_Cvar_Set( const char *name, const char *value );
float trap_Cvar_VariableValue( const char *name );
void trap_Cvar_VariableStringBuffer( const char *name, char *buf, int size );
void trap_Cvar_Register( vmCvar_t *v, const char *name, const char *value, int flags );
int trap_Argc( void );
void trap_Argv( int n, char *buf, int len );
void trap_Cmd_ExecuteText( int exec_when, const char *text );
qhandle_t trap_R_RegisterShaderNoMip( const char *name );
void trap_R_SetColor( const float *rgba );
void trap_R_DrawStretchPic( float x, float y, float w, float h, float s1, float t1, float s2, float t2, qhandle_t shader );
sfxHandle_t trap_S_RegisterSound( const char *sample, qboolean compressed );
void trap_S_StartLocalSound( sfxHandle_t sfx, int channel );
void trap_Key_ClearStates( void );
int trap_Key_GetCatcher( void );
void trap_Key_SetCatcher( int catcher );
void trap_GetGlconfig( glconfig_t *glconfig );
void trap_GetClientState( uiClientState_t *state );
int trap_GetConfigString( int index, char *buff, int buffsize );

#ifndef Vector4Set
#define Vector4Set(v,a,b,c,d)	((v)[0]=(a),(v)[1]=(b),(v)[2]=(c),(v)[3]=(d))
#endif

#include "../shared/hl_draw.h"

enum { M_NONE, M_MAIN, M_PLAY, M_JOIN, M_LOADOUT, M_SETTINGS, M_CONTROLS, M_INGAME };

static int			menu, parentMenu;
static float		mx = 320, my = 240;
static qboolean		click, rclick;
static int			editClass;
static int			field;				// focused text field
static char			address[64], playerName[32];
static glconfig_t	glconfig;
static sfxHandle_t	sClick;

static int			mode, mapIndex, bots = 7, skill = 2, limit = 30, minutes = 10;
static const char	*maps[] = { "depot", "outpost" };
static const char	*mapTitles[] = { "Depot", "Outpost" };
static const char	*mapBlurbs[] = { "Shipping yard. Tight lanes, long centre sightline.", "Walled compound. Buildings, rooftop cover, open courtyard." };
#define NUM_MAPS 2

static void UI_Init( void );
static void UI_KeyEvent( int key, int down );
static void UI_Refresh( int time );
static void SetMenu( int m );
static qboolean UI_ConsoleCommand( void );
static void DrawConnect( void );

int UI_Main( int command, int arg0, int arg1 ) {
	switch ( command ) {
	case UI_GETAPIVERSION:
		return UI_API_VERSION;
	case UI_INIT:
		UI_Init();
		return 0;
	case UI_SHUTDOWN:
		return 0;
	case UI_KEY_EVENT:
		UI_KeyEvent( arg0, arg1 );
		return 0;
	case UI_MOUSE_EVENT:
		mx += arg0 / scr_scale;
		my += arg1 / scr_scale;
		if ( mx < 0 ) mx = 0;
		if ( mx > scr_w ) mx = scr_w;
		if ( my < 0 ) my = 0;
		if ( my > 480 ) my = 480;
		return 0;
	case UI_REFRESH:
		UI_Refresh( arg0 );
		return 0;
	case UI_IS_FULLSCREEN:
		return menu != M_NONE && menu != M_INGAME && parentMenu != M_INGAME;
	case UI_SET_ACTIVE_MENU:
		if ( arg0 == UIMENU_NONE ) {
			SetMenu( M_NONE );
		} else if ( arg0 == UIMENU_INGAME ) {
			SetMenu( M_INGAME );
		} else {
			SetMenu( M_MAIN );
		}
		return 0;
	case UI_CONSOLE_COMMAND:
		return UI_ConsoleCommand();
	case UI_DRAW_CONNECT_SCREEN:
		if ( !arg0 ) {
			DrawConnect();
		}
		return 0;
	case UI_HASUNIQUECDKEY:
		return qtrue;
	}
	return -1;
}

void QDECL Com_Error( int level, const char *error, ... ) {
	trap_Error( error );
}

void QDECL Com_Printf( const char *msg, ... ) {
	va_list		argptr;
	char		text[1024];

	va_start( argptr, msg );
	Q_vsnprintf( text, sizeof( text ), msg, argptr );
	va_end( argptr );
	trap_Print( text );
}

static const char *CvarString( const char *name ) {
	static char	buf[256];

	trap_Cvar_VariableStringBuffer( name, buf, sizeof( buf ) );
	return buf;
}

static void UI_Init( void ) {
	static vmCvar_t	v;
	int				i;

	trap_GetGlconfig( &glconfig );
	Draw_Init( glconfig.vidWidth, glconfig.vidHeight );
	sClick = trap_S_RegisterSound( "sound/click.wav", qfalse );
	trap_Cvar_Register( &v, "hl_class", "0", CVAR_ARCHIVE );
	for ( i = 0 ; i < NUM_CLASSES ; i++ ) {
		trap_Cvar_Register( &v, va( "hl_class%i", i + 1 ), bg_classDefaults[i], CVAR_ARCHIVE );
	}
	trap_Cvar_Register( &v, "hl_loadout", bg_classDefaults[0], CVAR_USERINFO | CVAR_ARCHIVE );
	Q_strncpyz( address, "127.0.0.1", sizeof( address ) );
}

static void SetMenu( int m ) {
	if ( m == M_NONE ) {
		menu = M_NONE;
		parentMenu = M_NONE;
		field = 0;
		trap_Key_SetCatcher( trap_Key_GetCatcher() & ~KEYCATCH_UI );
		trap_Key_ClearStates();
		trap_Cvar_Set( "cl_paused", "0" );
		return;
	}
	if ( m == M_MAIN || m == M_INGAME ) {
		parentMenu = m;
	}
	if ( m == M_SETTINGS ) {
		Q_strncpyz( playerName, CvarString( "name" ), sizeof( playerName ) );
	}
	if ( m == M_LOADOUT ) {
		editClass = (int)trap_Cvar_VariableValue( "hl_class" ) % NUM_CLASSES;
	}
	menu = m;
	field = 0;
	trap_Key_SetCatcher( KEYCATCH_UI );
}

static qboolean UI_ConsoleCommand( void ) {
	char			cmd[64];
	uiClientState_t	cs;

	trap_Argv( 0, cmd, sizeof( cmd ) );
	if ( !Q_stricmp( cmd, "ui_loadout" ) ) {
		trap_GetClientState( &cs );
		parentMenu = cs.connState == CA_ACTIVE ? M_NONE : M_MAIN;
		SetMenu( M_LOADOUT );
		return qtrue;
	}
	return qfalse;
}

static void Back( void ) {
	uiClientState_t	cs;

	trap_GetClientState( &cs );
	if ( menu == M_INGAME || ( menu == M_LOADOUT && parentMenu == M_NONE ) ) {
		SetMenu( M_NONE );
	} else if ( menu != M_MAIN ) {
		SetMenu( parentMenu == M_INGAME && cs.connState == CA_ACTIVE ? M_INGAME : M_MAIN );
	}
}

static void EditText( char *buf, int size, int key ) {
	int		len;

	len = strlen( buf );
	if ( key & K_CHAR_FLAG ) {
		key &= ~K_CHAR_FLAG;
		if ( key >= 32 && key < 127 && len < size - 1 && key != '"' && key != '\\' && key != ';' ) {
			buf[len] = key;
			buf[len + 1] = 0;
		} else if ( ( key == 8 || key == 'h' - 'a' + 1 ) && len ) {
			buf[len - 1] = 0;
		}
	} else if ( key == K_BACKSPACE && len ) {
		buf[len - 1] = 0;
	}
}

static void UI_KeyEvent( int key, int down ) {
	if ( !down ) {
		return;
	}
	if ( key == K_MOUSE1 ) {
		click = qtrue;
	} else if ( key == K_MOUSE2 ) {
		rclick = qtrue;
	} else if ( key == K_ESCAPE ) {
		Back();
	} else if ( field == 1 ) {
		EditText( address, sizeof( address ), key );
	} else if ( field == 2 ) {
		EditText( playerName, sizeof( playerName ), key );
		if ( playerName[0] ) {
			trap_Cvar_Set( "name", playerName );
		}
	}
}

static qboolean Hover( float x, float y, float w, float h ) {
	return mx >= x && mx < x + w && my >= y && my < y + h;
}

static qboolean Button( float x, float y, float w, float h, const char *label, qboolean selected ) {
	qboolean	over;
	vec4_t		col;

	over = Hover( x, y, w, h );
	if ( selected ) {
		Vector4Set( col, 0.95f, 0.62f, 0.15f, 0.92f );
	} else if ( over ) {
		Vector4Set( col, 0.3f, 0.34f, 0.36f, 0.92f );
	} else {
		Vector4Set( col, 0.1f, 0.12f, 0.14f, 0.85f );
	}
	Draw_Rect( x, y, w, h, col );
	if ( over && !selected ) {
		Draw_Rect( x, y, 3, h, colAccent );
	}
	Draw_Text( x + w / 2, y + h / 2 - 5.5f, 11, colWhite, label, 1 );
	if ( over && click ) {
		click = qfalse;
		trap_S_StartLocalSound( sClick, CHAN_LOCAL_SOUND );
		return qtrue;
	}
	return qfalse;
}

// "label   < value >" row; returns -1, 0 or +1
static int Stepper( float x, float y, const char *label, const char *value ) {
	int		r = 0;

	Draw_Text( x, y + 5, 10, colDim, label, 0 );
	if ( Button( x + 130, y, 22, 20, "<", qfalse ) ) r = -1;
	Draw_Rect( x + 154, y, 122, 20, colPanel );
	Draw_Text( x + 215, y + 5, 10, colWhite, value, 1 );
	if ( Button( x + 278, y, 22, 20, ">", qfalse ) ) r = 1;
	return r;
}

static void Title( const char *sub ) {
	Draw_Text( 40, 30, 38, colWhite, "HARDLINE", 0 );
	Draw_Rect( 42, 74, 188, 3, colAccent );
	Draw_Text( 42, 84, 11, colDim, sub, 0 );
}

static void MainMenu( void ) {
	Title( "MODERN COMBAT ARENA" );
	if ( Button( 40, 140, 190, 30, "PLAY", qfalse ) ) SetMenu( M_PLAY );
	if ( Button( 40, 176, 190, 30, "JOIN SERVER", qfalse ) ) SetMenu( M_JOIN );
	if ( Button( 40, 212, 190, 30, "LOADOUTS", qfalse ) ) SetMenu( M_LOADOUT );
	if ( Button( 40, 248, 190, 30, "SETTINGS", qfalse ) ) SetMenu( M_SETTINGS );
	if ( Button( 40, 284, 190, 30, "CONTROLS", qfalse ) ) SetMenu( M_CONTROLS );
	if ( Button( 40, 334, 190, 30, "QUIT", qfalse ) ) trap_Cmd_ExecuteText( EXEC_APPEND, "quit\n" );
	Draw_Text( 40, 456, 7, colDim, "Built on ioquake3 (GPL). All art, sound and maps are original.", 0 );
}

static void PlayMenu( void ) {
	int		d;

	Title( "SKIRMISH / HOST" );
	Draw_Text( 40, 126, 10, colDim, "MODE", 0 );
	if ( Button( 170, 120, 134, 24, "FREE FOR ALL", mode == 0 ) ) { mode = 0; limit = 30; }
	if ( Button( 306, 120, 134, 24, "TEAM DEATHMATCH", mode == 1 ) ) { mode = 1; limit = 50; }
	if ( Button( 442, 120, 110, 24, "GUN GAME", mode == 2 ) ) mode = 2;

	d = Stepper( 40, 154, "MAP", mapTitles[mapIndex] );
	mapIndex = ( mapIndex + d + NUM_MAPS ) % NUM_MAPS;
	Draw_Text( 40, 180, 8, colDim, mapBlurbs[mapIndex], 0 );

	bots += Stepper( 40, 200, "BOTS", va( "%i", bots ) );
	if ( bots < 0 ) bots = 0;
	if ( bots > 15 ) bots = 15;
	d = skill + Stepper( 40, 226, "BOT SKILL", skill == 1 ? "Recruit" : skill == 2 ? "Regular" : "Veteran" );
	skill = d < 1 ? 1 : d > 3 ? 3 : d;
	if ( mode == 2 ) {
		d = (int)trap_Cvar_VariableValue( "hl_ggKills" );
		if ( d < 1 ) d = 2;
		d += Stepper( 40, 252, "KILLS PER LEVEL", va( "%i", d ) );
		trap_Cvar_Set( "hl_ggKills", va( "%i", d < 1 ? 1 : d > 5 ? 5 : d ) );
	} else {
		limit += 5 * Stepper( 40, 252, "SCORE LIMIT", va( "%i", limit ) );
	}
	if ( limit < 5 ) limit = 5;
	if ( limit > 200 ) limit = 200;
	minutes += Stepper( 40, 278, "TIME LIMIT", va( "%i min", minutes ) );
	if ( minutes < 1 ) minutes = 1;
	if ( minutes > 60 ) minutes = 60;

	if ( Button( 40, 330, 190, 34, "DEPLOY", qtrue ) ) {
		trap_Cmd_ExecuteText( EXEC_APPEND, va( "g_gametype %i; hl_bots %i; hl_skill %i; fraglimit %i; timelimit %i; map %s\n",
			mode == 1 ? GT_TEAM : mode == 2 ? GT_GUNGAME : GT_FFA, bots, skill, limit, minutes, maps[mapIndex] ) );
		SetMenu( M_NONE );
	}
	if ( Button( 240, 330, 100, 34, "BACK", qfalse ) ) Back();
}

static void JoinMenu( void ) {
	Title( "JOIN SERVER" );
	Draw_Text( 40, 150, 10, colDim, "ADDRESS  (click to type)", 0 );
	if ( Button( 40, 168, 300, 26, va( "%s%s", address, field == 1 ? "_" : "" ), qfalse ) ) field = 1;
	if ( Button( 40, 210, 140, 30, "CONNECT", qtrue ) && address[0] ) {
		trap_Cmd_ExecuteText( EXEC_APPEND, va( "connect \"%s\"\n", address ) );
		SetMenu( M_NONE );
	}
	if ( Button( 190, 210, 100, 30, "BACK", qfalse ) ) Back();
}

static void StatBar( float x, float y, const char *label, float frac ) {
	if ( frac > 1 ) frac = 1;
	if ( frac < 0.04f ) frac = 0.04f;
	Draw_Text( x, y, 8, colDim, label, 0 );
	Draw_Rect( x + 62, y + 2, 66, 5, colShadow );
	Draw_Rect( x + 62, y + 2, 66 * frac, 5, colAccent );
}

static void WeaponStats( float x, float y, int w ) {
	const weaponDef_t	*d = &bg_weapons[w];

	StatBar( x, y, "DAMAGE", d->damage * d->pellets / 126.0f );
	StatBar( x, y + 11, "FIRE RATE", 100.0f / d->fireMsec * 0.75f );
	StatBar( x, y + 22, "RANGE", d->farRange / 3600.0f );
	StatBar( x, y + 33, "CONTROL", 1 - d->kickPitch / 4.5f );
	StatBar( x, y + 44, "MOBILITY", ( d->moveScale - 0.82f ) * 4 );
}

static void LoadoutMenu( void ) {
	int		i, p, s, perk, sel;
	char	cur[32];
	float	x, y;

	Title( "LOADOUTS" );
	sel = (int)trap_Cvar_VariableValue( "hl_class" ) % NUM_CLASSES;
	for ( i = 0 ; i < NUM_CLASSES ; i++ ) {
		if ( Button( 40, 112 + i * 28, 140, 24, va( "%s%s", bg_classNames[i], i == sel ? " *" : "" ), i == editClass ) ) {
			editClass = i;
		}
	}
	Q_strncpyz( cur, CvarString( va( "hl_class%i", editClass + 1 ) ), sizeof( cur ) );
	BG_ParseLoadout( cur, &p, &s, &perk );

	x = 200;
	Draw_Text( x, 100, 9, colDim, "PRIMARY", 0 );
	for ( i = 0 ; i < NUM_PRIMARIES ; i++ ) {
		if ( Button( x, 112 + i * 28, 130, 24, bg_weapons[bg_primaries[i]].name, i == p ) ) p = i;
	}
	WeaponStats( x, 260, bg_primaries[p] );

	x = 340;
	Draw_Text( x, 100, 9, colDim, "SECONDARY", 0 );
	for ( i = 0 ; i < NUM_SECONDARIES ; i++ ) {
		if ( Button( x, 112 + i * 28, 118, 24, bg_weapons[bg_secondaries[i]].name, i == s ) ) s = i;
	}
	WeaponStats( x - 2, 260, bg_secondaries[s] );

	x = 510;
	Draw_Text( x, 100, 9, colDim, "PERK", 0 );
	for ( i = 0 ; i < NUM_PERKS ; i++ ) {
		if ( Button( x, 112 + i * 28, 118, 24, bg_perkNames[i], i == perk ) ) perk = i;
	}
	y = 232;
	Draw_Text( 340, 326, 8, colWhite, va( "%s: %s", bg_perkNames[perk], bg_perkDesc[perk] ), 0 );

	Com_sprintf( cur, sizeof( cur ), "%i %i %i", p, s, perk );
	trap_Cvar_Set( va( "hl_class%i", editClass + 1 ), cur );
	if ( sel == editClass ) {
		trap_Cvar_Set( "hl_loadout", cur );
	}

	if ( Button( 200, 360, 160, 32, "EQUIP CLASS", sel != editClass ) ) {
		trap_Cvar_Set( "hl_class", va( "%i", editClass ) );
		trap_Cvar_Set( "hl_loadout", cur );
		if ( parentMenu == M_NONE ) SetMenu( M_NONE );
	}
	if ( Button( 370, 360, 100, 32, "BACK", qfalse ) ) Back();
	Draw_Text( 200, 400, 8, colDim, "Every class carries a knife and frags. Changes apply on your next spawn.", 0 );
}

static float Adjust( float y, const char *label, const char *cvar, float step, float lo, float hi, const char *fmt ) {
	float	v;
	int		d;

	v = trap_Cvar_VariableValue( cvar );
	d = Stepper( 40, y, label, va( (char *)fmt, v ) );
	if ( d ) {
		v += d * step;
		if ( v < lo ) v = lo;
		if ( v > hi ) v = hi;
		trap_Cvar_Set( cvar, va( "%.2f", v ) );
	}
	return v;
}

static void SettingsMenu( void ) {
	int		full, w, d, i;
	static const int	res[][2] = { { 1280, 720 }, { 1600, 900 }, { 1920, 1080 }, { 2560, 1440 }, { 3840, 2160 } };

	Title( "SETTINGS" );
	Draw_Text( 40, 121, 10, colDim, "NAME", 0 );
	if ( Button( 170, 116, 170, 20, va( "%s%s", playerName, field == 2 ? "_" : "" ), qfalse ) ) field = 2;
	Adjust( 142, "SENSITIVITY", "sensitivity", 0.5f, 0.5f, 30, "%.1f" );
	Adjust( 168, "ADS SENSITIVITY", "cg_adsSensitivity", 0.1f, 0.2f, 2, "%.1f" );
	Adjust( 194, "FIELD OF VIEW", "cg_fov", 5, 60, 110, "%.0f" );
	Adjust( 220, "VOLUME", "s_volume", 0.1f, 0, 1, "%.1f" );
	Adjust( 246, "BRIGHTNESS", "r_gamma", 0.1f, 0.7f, 1.8f, "%.1f" );

	full = (int)trap_Cvar_VariableValue( "r_fullscreen" );
	if ( Stepper( 40, 272, "FULLSCREEN", full ? "On" : "Off" ) ) {
		trap_Cvar_Set( "r_fullscreen", full ? "0" : "1" );
	}
	w = (int)trap_Cvar_VariableValue( "r_customwidth" );
	for ( i = 4 ; i > 0 && res[i][0] > w ; i-- ) {
	}
	d = Stepper( 40, 298, "RESOLUTION", va( "%ix%i", res[i][0], res[i][1] ) );
	if ( d ) {
		i = ( i + d + 5 ) % 5;
		trap_Cvar_Set( "r_mode", "-1" );
		trap_Cvar_Set( "r_customwidth", va( "%i", res[i][0] ) );
		trap_Cvar_Set( "r_customheight", va( "%i", res[i][1] ) );
	}
	if ( Button( 40, 340, 190, 30, "APPLY VIDEO", qfalse ) ) trap_Cmd_ExecuteText( EXEC_APPEND, "vid_restart\n" );
	if ( Button( 240, 340, 100, 30, "BACK", qfalse ) ) Back();
}

static void ControlsMenu( void ) {
	static const char *rows[][2] = {
		{ "Move", "W A S D" }, { "Sprint", "Shift" }, { "Jump / Crouch", "Space / Ctrl or C" },
		{ "Fire", "Mouse 1" }, { "Aim down sights", "Mouse 2" }, { "Reload", "R" },
		{ "Frag grenade", "G" }, { "Quick melee", "V or F" }, { "Primary / Secondary / Knife", "1 / 2 / 3" },
		{ "Swap weapon", "Q or wheel" }, { "Loadouts", "L" }, { "Scoreboard", "Tab" }, { "Chat", "T" }
	};
	int		i;

	Title( "CONTROLS" );
	for ( i = 0 ; i < 13 ; i++ ) {
		Draw_Rect( 40, 110 + i * 20, 380, 18, colPanel );
		Draw_Text( 48, 114 + i * 20, 9, colDim, rows[i][0], 0 );
		Draw_Text( 412, 114 + i * 20, 9, colWhite, rows[i][1], 2 );
	}
	if ( Button( 40, 384, 100, 30, "BACK", qfalse ) ) Back();
}

static void InGameMenu( void ) {
	char	info[MAX_INFO_STRING];
	float	x;
	int		gt;

	x = scr_w / 2 - 100;
	trap_GetConfigString( CS_SERVERINFO, info, sizeof( info ) );
	gt = atoi( Info_ValueForKey( info, "g_gametype" ) );
	Draw_Rect( x - 20, 80, 240, 320, colPanel );
	Draw_Text( x + 100, 96, 20, colWhite, "HARDLINE", 1 );
	if ( Button( x, 130, 200, 28, "RESUME", qfalse ) ) SetMenu( M_NONE );
	if ( Button( x, 162, 200, 28, "LOADOUTS", qfalse ) ) SetMenu( M_LOADOUT );
	if ( gt == GT_TEAM ) {
		if ( Button( x, 194, 98, 28, "JOIN RED", qfalse ) ) { trap_Cmd_ExecuteText( EXEC_APPEND, "cmd team red\n" ); SetMenu( M_NONE ); }
		if ( Button( x + 102, 194, 98, 28, "JOIN BLUE", qfalse ) ) { trap_Cmd_ExecuteText( EXEC_APPEND, "cmd team blue\n" ); SetMenu( M_NONE ); }
	} else if ( Button( x, 194, 200, 28, "JOIN FIGHT", qfalse ) ) {
		trap_Cmd_ExecuteText( EXEC_APPEND, "cmd team free\n" );
		SetMenu( M_NONE );
	}
	if ( Button( x, 226, 200, 28, "SPECTATE", qfalse ) ) { trap_Cmd_ExecuteText( EXEC_APPEND, "cmd team spectator\n" ); SetMenu( M_NONE ); }
	if ( Button( x, 258, 200, 28, "SETTINGS", qfalse ) ) SetMenu( M_SETTINGS );
	if ( Button( x, 290, 200, 28, "LEAVE MATCH", qfalse ) ) { trap_Cmd_ExecuteText( EXEC_APPEND, "disconnect\n" ); }
	if ( Button( x, 322, 200, 28, "QUIT GAME", qfalse ) ) trap_Cmd_ExecuteText( EXEC_APPEND, "quit\n" );
}

static void Backdrop( void ) {
	vec4_t	c;
	int		i;

	Vector4Set( c, 0.045f, 0.055f, 0.065f, 1 );
	Draw_Rect( 0, 0, scr_w, 480, c );
	Vector4Set( c, 0.3f, 0.36f, 0.4f, 0.07f );
	for ( i = 0 ; i < 30 ; i++ ) {
		Draw_Rect( i * 40, 0, 1, 480, c );
		Draw_Rect( 0, i * 40, scr_w, 1, c );
	}
}

static void UI_Refresh( int time ) {
	uiClientState_t	cs;

	if ( menu == M_NONE || !( trap_Key_GetCatcher() & KEYCATCH_UI ) ) {
		click = rclick = qfalse;
		return;
	}
	trap_GetClientState( &cs );
	if ( cs.connState != CA_ACTIVE ) {
		Backdrop();
	} else if ( menu != M_INGAME ) {
		vec4_t	c;

		Vector4Set( c, 0.02f, 0.03f, 0.04f, 0.9f );
		Draw_Rect( 0, 0, scr_w, 480, c );
	}
	switch ( menu ) {
	case M_MAIN: MainMenu(); break;
	case M_PLAY: PlayMenu(); break;
	case M_JOIN: JoinMenu(); break;
	case M_LOADOUT: LoadoutMenu(); break;
	case M_SETTINGS: SettingsMenu(); break;
	case M_CONTROLS: ControlsMenu(); break;
	case M_INGAME: InGameMenu(); break;
	default: break;
	}
	// cursor
	Draw_Rect( mx - 1, my - 6, 2, 12, colAccent );
	Draw_Rect( mx - 6, my - 1, 12, 2, colAccent );
	click = rclick = qfalse;
}

static void DrawConnect( void ) {
	uiClientState_t	cs;

	trap_GetClientState( &cs );
	Backdrop();
	Draw_Text( scr_w / 2, 200, 28, colWhite, "HARDLINE", 1 );
	Draw_Text( scr_w / 2, 246, 11, colDim, va( "Connecting to %s...", cs.servername ), 1 );
	if ( cs.messageString[0] ) {
		Draw_Text( scr_w / 2, 270, 10, colRed, cs.messageString, 1 );
	}
}
