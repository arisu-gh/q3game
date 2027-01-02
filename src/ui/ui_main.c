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
void trap_Key_KeynumToStringBuf( int keynum, char *buf, int buflen );
void trap_Key_GetBindingBuf( int keynum, char *buf, int buflen );
void trap_Key_SetBinding( int keynum, const char *binding );
int trap_Key_GetCatcher( void );
void trap_Key_SetCatcher( int catcher );
void trap_GetGlconfig( glconfig_t *glconfig );
void trap_GetClientState( uiClientState_t *state );
int trap_GetConfigString( int index, char *buff, int buffsize );

#ifndef Vector4Set
#define Vector4Set(v,a,b,c,d)	((v)[0]=(a),(v)[1]=(b),(v)[2]=(c),(v)[3]=(d))
#endif

#include "../shared/hl_draw.h"

enum { M_NONE, M_MAIN, M_PLAY, M_JOIN, M_LOADOUT, M_SETTINGS, M_CONTROLS, M_INGAME, M_BARRACKS, M_CHALLENGES };

static int			menu, parentMenu;
static float		mx = 320, my = 240;
static qboolean		click, rclick;
static int			editClass;
static int			field;				// focused text field
static char			address[64], playerName[32];
static glconfig_t	glconfig;
static sfxHandle_t	sClick;
static const char	*hint;				// bottom bar text for whatever is hovered
static int			confirmPrestige;
static int			capture = -1;		// the control waiting for a new key

static int			mode, mapIndex, bots = 7, skill = 2, limit = 30, minutes = 10;
static const char	*maps[] = { "depot", "outpost", "township", "railyard" };
static const char	*mapTitles[] = { "Depot", "Outpost", "Township", "Railyard" };
static const char	*mapBlurbs[] = { "Shipping yard. Tight lanes around a loading platform.", "Walled compound. Buildings, rooftop cover, open courtyard.",
	"Large. A suburban street: houses both sides, back yards to flank through.", "Large. A snowbound rail yard: trains across the tracks and warehouses." };
#define NUM_MAPS 4

static void UI_Init( void );
static void UI_KeyEvent( int key, int down );
static void UI_Refresh( int time );
static void SetMenu( int m );
static void KeyLabels( void );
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
	case UI_IS_FULLSCREEN: {
		uiClientState_t	cs;

		// in a match the game must keep drawing behind the menu, or the screen smears
		trap_GetClientState( &cs );
		return menu != M_NONE && cs.connState != CA_ACTIVE;
	}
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

// Regular and Tactical differ only in which of B and the right stick does crouch or knife
static void PadBinds( int layout ) {
	static const char	*binds[][2] = {
		{ "LEFTSTICK_UP", "+forward" }, { "LEFTSTICK_DOWN", "+back" }, { "LEFTSTICK_LEFT", "+moveleft" },
		{ "LEFTSTICK_RIGHT", "+moveright" }, { "RIGHTSTICK_LEFT", "+left" }, { "RIGHTSTICK_RIGHT", "+right" },
		{ "RIGHTSTICK_UP", "+lookup" }, { "RIGHTSTICK_DOWN", "+lookdown" }, { "RIGHTTRIGGER", "+attack" },
		{ "LEFTTRIGGER", "+button5" }, { "RIGHTSHOULDER", "+button7" }, { "LEFTSHOULDER", "+button10" },
		{ "A", "+moveup; +padjump" }, { "X", "+button6; +button12" }, { "Y", "weapnext" },
		{ "LEFTSTICK_CLICK", "+padsprint" }, { "DPAD_UP", "streak 1" }, { "DPAD_RIGHT", "streak 2" },
		{ "DPAD_DOWN", "streak 3" }, { "DPAD_LEFT", "streak 4" }, { "BACK", "+scores" } };
	int		i;

	for ( i = 0 ; i < sizeof( binds ) / sizeof( binds[0] ) ; i++ ) {
		trap_Cmd_ExecuteText( EXEC_APPEND, va( "bind PAD0_%s \"%s\"\n", binds[i][0], binds[i][1] ) );
	}
	trap_Cmd_ExecuteText( EXEC_APPEND, va( "bind PAD0_B \"%s\"\n", layout ? "+button9" : "+padcrouch" ) );
	trap_Cmd_ExecuteText( EXEC_APPEND, va( "bind PAD0_RIGHTSTICK_CLICK \"%s\"\n", layout ? "+padcrouch" : "+button9" ) );
	trap_Cvar_Set( "hl_padLayout", va( "%i", layout ) );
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
	trap_Cvar_Register( &v, "hl_xp", "0", CVAR_USERINFO | CVAR_ARCHIVE );
	trap_Cvar_Register( &v, "hl_prestige", "0", CVAR_USERINFO | CVAR_ARCHIVE );
	trap_Cvar_Register( &v, "cg_killcam", "1", CVAR_ARCHIVE );
	trap_Cvar_Register( &v, "cg_adsSensitivity", "1.0", CVAR_ARCHIVE );
	trap_Cvar_Register( &v, "hl_loadout", bg_classDefaults[0], CVAR_USERINFO | CVAR_ARCHIVE );
	for ( i = FIRST_GUN ; i <= LAST_GUN ; i++ ) {
		if ( !IS_GUN( i ) ) continue;
		trap_Cvar_Register( &v, va( "hl_w%i", i ), "0 0", CVAR_ARCHIVE );
	}
	// saved configs from before killstreaks need the new keys
	trap_Cvar_Register( &v, "hl_binds", "0", CVAR_ARCHIVE );
	if ( v.integer < 4 ) {
		trap_Cmd_ExecuteText( EXEC_APPEND, "bind 4 \"streak 1\"; bind 5 \"streak 2\"; bind 6 \"streak 3\"; bind 7 \"streak 4\"; "
			"bind b \"+button10\"; bind MOUSE3 \"+button10\"; bind e \"+button12\"; set hl_binds 4\n" );
		// controllers were off, with stick scaling meant for keys
		trap_Cmd_ExecuteText( EXEC_APPEND, "set in_joystick 1; set in_joystickUseAnalog 1; set j_forward -0.0039; set j_side 0.0039; in_restart\n" );
		PadBinds( 0 );
	}
	Q_strncpyz( address, "127.0.0.1", sizeof( address ) );
	trap_Cvar_Set( "ui_bindCapture", "0" );
	KeyLabels();
}

static int	controlsTab;

typedef struct {
	const char	*label, *command;
	int			key1, key2;		// defaults
} control_t;

static const control_t keyControls[] = {
	{ "Forward", "+forward", 'w', 0 }, { "Back", "+back", 's', 0 },
	{ "Strafe left", "+moveleft", 'a', 0 }, { "Strafe right", "+moveright", 'd', 0 },
	{ "Sprint", "+button8", K_SHIFT, 0 }, { "Jump", "+moveup", K_SPACE, 0 }, { "Crouch", "+movedown", K_CTRL, 'c' },
	{ "Fire", "+attack", K_MOUSE1, 0 }, { "Aim down sights", "+button5", K_MOUSE2, 0 }, { "Reload", "+button6", 'r', 0 },
	{ "Frag grenade", "+button7", 'g', 0 }, { "Quick melee", "+button9", 'v', 'f' }, { "Plant / defuse", "+button12", 'e', 0 },
	{ "Grenade launcher", "+button10", 'b', K_MOUSE3 }, { "Primary", "weapon 1", '1', 0 }, { "Secondary", "weapon 2", '2', 0 },
	{ "Knife", "weapon 3", '3', 0 }, { "Next weapon", "weapnext", 'q', K_MWHEELDOWN }, { "Previous weapon", "weapprev", K_MWHEELUP, 0 },
	{ "Air Strike", "streak 1", '4', 0 }, { "Helicopter", "streak 2", '5', 0 }, { "AC-130", "streak 3", '6', 0 },
	{ "MOAB", "streak 4", '7', 0 }, { "Loadouts", "ui_loadout", 'l', 0 }, { "Scoreboard", "+scores", K_TAB, 0 },
	{ "Chat", "messagemode", 't', 0 } };

// the sticks always move and look
static const control_t padControls[] = {
	{ "Fire", "+attack", K_PAD0_RIGHTTRIGGER, 0 }, { "Aim down sights", "+button5", K_PAD0_LEFTTRIGGER, 0 },
	{ "Frag grenade", "+button7", K_PAD0_RIGHTSHOULDER, 0 }, { "Grenade launcher", "+button10", K_PAD0_LEFTSHOULDER, 0 },
	{ "Jump", "+moveup; +padjump", K_PAD0_A, 0 }, { "Crouch (tap)", "+padcrouch", K_PAD0_B, 0 },
	{ "Reload, plant, defuse", "+button6; +button12", K_PAD0_X, 0 }, { "Switch weapon", "weapnext", K_PAD0_Y, 0 },
	{ "Sprint (tap)", "+padsprint", K_PAD0_LEFTSTICK_CLICK, 0 }, { "Knife", "+button9", K_PAD0_RIGHTSTICK_CLICK, 0 },
	{ "Air Strike", "streak 1", K_PAD0_DPAD_UP, 0 }, { "Helicopter", "streak 2", K_PAD0_DPAD_RIGHT, 0 },
	{ "AC-130", "streak 3", K_PAD0_DPAD_DOWN, 0 }, { "MOAB", "streak 4", K_PAD0_DPAD_LEFT, 0 },
	{ "Scoreboard", "+scores", K_PAD0_BACK, 0 } };

#define NUM_KEY_CONTROLS	(int)( sizeof( keyControls ) / sizeof( keyControls[0] ) )
#define NUM_PAD_CONTROLS	(int)( sizeof( padControls ) / sizeof( padControls[0] ) )

static qboolean IsPadKey( int key ) {
	return key >= K_PAD0_A && key <= K_PAD0_TOUCHPAD;
}

static const char *KeyName( int key ) {
	static const char	*pad[][2] = { { "PAD0_A", "A" }, { "PAD0_B", "B" }, { "PAD0_X", "X" }, { "PAD0_Y", "Y" },
		{ "PAD0_BACK", "Back" }, { "PAD0_LEFTSTICK_CLICK", "L3" }, { "PAD0_RIGHTSTICK_CLICK", "R3" },
		{ "PAD0_LEFTSHOULDER", "LB" }, { "PAD0_RIGHTSHOULDER", "RB" }, { "PAD0_LEFTTRIGGER", "LT" },
		{ "PAD0_RIGHTTRIGGER", "RT" }, { "PAD0_DPAD_UP", "D-pad up" }, { "PAD0_DPAD_DOWN", "D-pad down" },
		{ "PAD0_DPAD_LEFT", "D-pad left" }, { "PAD0_DPAD_RIGHT", "D-pad right" } };
	char	name[32];
	int		i;

	trap_Key_KeynumToStringBuf( key, name, sizeof( name ) );
	for ( i = 0 ; i < (int)( sizeof( pad ) / sizeof( pad[0] ) ) ; i++ ) {
		if ( !Q_stricmp( name, pad[i][0] ) ) {
			return pad[i][1];
		}
	}
	if ( name[0] && !name[1] && name[0] >= 'a' && name[0] <= 'z' ) {
		name[0] += 'A' - 'a';
	}
	return va( "%s", name );
}

// up to two keys for every control in a table
static void FindKeys( const control_t *table, int count, qboolean pad, int keys[][2] ) {
	char	bind[64];
	int		k, i;

	for ( i = 0 ; i < count ; i++ ) {
		keys[i][0] = keys[i][1] = 0;
	}
	for ( k = 1 ; k < MAX_KEYS ; k++ ) {
		if ( IsPadKey( k ) != pad ) {
			continue;
		}
		trap_Key_GetBindingBuf( k, bind, sizeof( bind ) );
		if ( !bind[0] ) {
			continue;
		}
		for ( i = 0 ; i < count ; i++ ) {
			if ( !Q_stricmp( bind, table[i].command ) ) {
				if ( !keys[i][0] ) {
					keys[i][0] = k;
				} else if ( !keys[i][1] ) {
					keys[i][1] = k;
				}
				break;
			}
		}
	}
}

static void Unbind( const char *command, qboolean pad ) {
	char	bind[64];
	int		k;

	for ( k = 1 ; k < MAX_KEYS ; k++ ) {
		if ( IsPadKey( k ) == pad ) {
			trap_Key_GetBindingBuf( k, bind, sizeof( bind ) );
			if ( !Q_stricmp( bind, command ) ) {
				trap_Key_SetBinding( k, "" );
			}
		}
	}
}

// the HUD prompts name whatever is bound now
static void KeyLabels( void ) {
	static const char	*cvars[] = { "hl_key_use", "hl_key_reload", "hl_key_gl", "hl_key_streak1", "hl_key_streak2", "hl_key_streak3", "hl_key_streak4" };
	static const char	*commands[] = { "+button12", "+button6", "+button10", "streak 1", "streak 2", "streak 3", "streak 4" };
	static const char	*padCommands[] = { "+button6; +button12", "+button6; +button12", "+button10", "streak 1", "streak 2", "streak 3", "streak 4" };
	char	bind[64], text[64];
	int		i, k, key, padKey;

	for ( i = 0 ; i < 7 ; i++ ) {
		key = padKey = 0;
		for ( k = 1 ; k < MAX_KEYS ; k++ ) {
			trap_Key_GetBindingBuf( k, bind, sizeof( bind ) );
			if ( !IsPadKey( k ) && !key && !Q_stricmp( bind, commands[i] ) ) {
				key = k;
			} else if ( IsPadKey( k ) && !padKey && !Q_stricmp( bind, padCommands[i] ) ) {
				padKey = k;
			}
		}
		Q_strncpyz( text, key ? KeyName( key ) : "-", sizeof( text ) );
		// only the plant prompt has room for both
		if ( i == 0 && padKey ) {
			Q_strcat( text, sizeof( text ), va( " / %s", KeyName( padKey ) ) );
		}
		trap_Cvar_Set( cvars[i], text );
	}
}

static void EndCapture( void ) {
	capture = -1;
	trap_Cvar_Set( "ui_bindCapture", "0" );
}

// the next key pressed takes the waiting control
static void Capture( int key ) {
	const control_t	*c;
	qboolean		pad;

	pad = controlsTab == 1;
	c = pad ? &padControls[capture] : &keyControls[capture];
	if ( key == K_ESCAPE ) {
		EndCapture();
		return;
	}
	if ( !pad && ( key == K_BACKSPACE || key == K_DEL ) ) {
		Unbind( c->command, pad );
	} else if ( IsPadKey( key ) == pad ) {
		Unbind( c->command, pad );		// the new key replaces the old ones
		trap_Key_SetBinding( key, c->command );
	} else {
		return;		// wrong device for this page
	}
	EndCapture();
	KeyLabels();
}

static void DefaultControls( qboolean pad ) {
	const control_t	*table;
	int				i, count;

	table = pad ? padControls : keyControls;
	count = pad ? NUM_PAD_CONTROLS : NUM_KEY_CONTROLS;
	for ( i = 0 ; i < count ; i++ ) {
		Unbind( table[i].command, pad );
	}
	for ( i = 0 ; i < count ; i++ ) {
		trap_Key_SetBinding( table[i].key1, table[i].command );
		if ( table[i].key2 ) {
			trap_Key_SetBinding( table[i].key2, table[i].command );
		}
	}
	if ( pad ) {
		trap_Cvar_Set( "hl_padLayout", "0" );
	}
	KeyLabels();
}

static void SetMenu( int m ) {
	if ( capture >= 0 ) {
		EndCapture();
	}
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
	confirmPrestige = 0;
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
	if ( capture >= 0 ) {
		if ( !( key & K_CHAR_FLAG ) ) {
			Capture( key );
		}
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

static qboolean Clicked( qboolean over ) {
	if ( over && click ) {
		click = qfalse;
		trap_S_StartLocalSound( sClick, CHAN_LOCAL_SOUND );
		return qtrue;
	}
	return qfalse;
}

// a line in a text menu: the olive bar follows the mouse
static qboolean Item( float x, float y, float w, float h, float inset, const char *label, qboolean selected, const char *help ) {
	qboolean	over;

	over = Hover( x, y, w, h );
	if ( over || selected ) {
		Draw_Grad( x, y, w, h, colBar, qfalse );
		if ( over && help ) {
			hint = help;
		}
	}
	Draw_Text( x + inset, y + h * 0.12f, h * 0.68f, over || selected ? colWhite : colText, label, 0 );
	return Clicked( over );
}

// a boxed choice
static qboolean Button( float x, float y, float w, float h, const char *label, qboolean selected ) {
	qboolean	over;
	vec4_t		col;

	over = Hover( x, y, w, h );
	if ( selected ) {
		Vector4Copy( colPick, col );
	} else if ( over ) {
		Vector4Set( col, 0.25f, 0.23f, 0.13f, 0.9f );
	} else {
		Vector4Set( col, 0, 0, 0, 0.55f );
	}
	Draw_Rect( x, y, w, h, col );
	Draw_Text( x + 9, y + h / 2 - h * 0.34f, h * 0.64f, selected || over ? colWhite : colText, label, 0 );
	return Clicked( over );
}

// "label   < value >" row; returns -1, 0 or +1
static int Stepper( float x, float y, const char *label, const char *value ) {
	int		r = 0;

	Draw_Text( x, y + 3, 13, colDim, label, 0 );
	if ( Button( x + 140, y, 22, 20, "<", qfalse ) ) r = -1;
	Draw_Rect( x + 164, y, 130, 20, colPanel );
	Draw_Text( x + 229, y + 3, 13, colWhite, value, 1 );
	if ( Button( x + 296, y, 22, 20, ">", qfalse ) ) r = 1;
	return r;
}

static void Title( const char *title ) {
	Draw_Head( 40, 48, 32, colTitle, title, 0 );
}

static float XP( void ) {
	return trap_Cvar_VariableValue( "hl_xp" );
}

static void Icon( float x, float y, float size, const char *name, const float *color ) {
	Draw_Tinted( x, y, size, size, trap_R_RegisterShaderNoMip( name ), color );
}

// rank badge, name and progress
static void RankCard( float x, float y ) {
	int		xp, rank, lo, hi, prestige;

	xp = (int)XP();
	prestige = (int)trap_Cvar_VariableValue( "hl_prestige" );
	rank = BG_RankForXP( xp );
	lo = BG_XPForRank( rank );
	hi = BG_XPForRank( rank + 1 );
	Icon( x, y, 28, BG_RankIcon( rank, prestige ), colWhite );
	Draw_Text( x + 34, y, 13, colTitle, BG_RankName( rank ), 0 );
	Draw_Text( x + 34, y + 14, 10, colDim, prestige ? va( "Prestige %i  -  rank %i", prestige, rank + 1 ) : va( "Rank %i", rank + 1 ), 0 );
	Draw_Rect( x + 34, y + 27, 130, 2.5f, colLine );
	if ( hi > lo ) {
		Draw_Rect( x + 34, y + 27, 130.0f * ( xp - lo ) / ( hi - lo ), 2.5f, colYellow );
	}
}

static void MainMenu( void ) {
	Draw_Head( 56, 52, 72, colTitle, "HARDLINE", 0 );
	Draw_Font( 59, 144, 14, colOlive, "MULTIPLAYER", 0, shd_body, font_body_w, 7 );
	if ( Item( 0, 180, 340, 27, 58, "Start Game", qfalse, "Play Free-for-All, Team Deathmatch, Gun Game or Search and Destroy." ) ) SetMenu( M_PLAY );
	if ( Item( 0, 208, 340, 27, 58, "Join Server", qfalse, "Connect to a game by address." ) ) SetMenu( M_JOIN );
	if ( Item( 0, 236, 340, 27, 58, "Create a Class", qfalse, "Choose your weapons, attachments, camos and perk." ) ) SetMenu( M_LOADOUT );
	if ( Item( 0, 264, 340, 27, 58, "Challenges", qfalse, "Kills unlock attachments, headshots unlock camos." ) ) SetMenu( M_CHALLENGES );
	if ( Item( 0, 292, 340, 27, 58, "Barracks", qfalse, "Your rank, XP and prestige." ) ) SetMenu( M_BARRACKS );
	if ( Item( 0, 320, 340, 27, 58, "Options", qfalse, "Video, sound and mouse settings." ) ) SetMenu( M_SETTINGS );
	if ( Item( 0, 348, 340, 27, 58, "Controls", qfalse, "Change your keys and buttons." ) ) SetMenu( M_CONTROLS );
	if ( Item( 0, 390, 340, 27, 58, "Quit", qfalse, "Leave the game." ) ) trap_Cmd_ExecuteText( EXEC_APPEND, "quit\n" );
	RankCard( scr_w - 210, 440 );
	{
		char	version[64];

		trap_Cvar_VariableStringBuffer( "hl_version", version, sizeof( version ) );
		Draw_Text( 59, 164, 10, colDim, version, 0 );
	}
}

static void PlayMenu( void ) {
	int		d;

	Title( "START GAME" );
	Draw_Text( 40, 122, 13, colDim, "Mode", 0 );
	if ( Button( 100, 118, 100, 22, "Free-for-All", mode == 0 ) ) { mode = 0; limit = 30; }
	if ( Button( 203, 118, 128, 22, "Team Deathmatch", mode == 1 ) ) { mode = 1; limit = 50; }
	if ( Button( 334, 118, 80, 22, "Gun Game", mode == 2 ) ) mode = 2;
	if ( Button( 417, 118, 140, 22, "Search & Destroy", mode == 3 ) ) mode = 3;

	d = Stepper( 40, 154, "Map", mapTitles[mapIndex] );
	mapIndex = ( mapIndex + d + NUM_MAPS ) % NUM_MAPS;
	Draw_Text( 40, 179, 11, colDim, mapBlurbs[mapIndex], 0 );

	bots += Stepper( 40, 200, "Bots", va( "%i", bots ) );
	if ( bots < 0 ) bots = 0;
	if ( bots > 15 ) bots = 15;
	d = skill + Stepper( 40, 226, "Bot skill", skill == 1 ? "Recruit" : skill == 2 ? "Regular" : "Veteran" );
	skill = d < 1 ? 1 : d > 3 ? 3 : d;
	if ( mode == 2 ) {
		d = (int)trap_Cvar_VariableValue( "hl_ggKills" );
		if ( d < 1 ) d = 2;
		d += Stepper( 40, 252, "Kills per level", va( "%i", d ) );
		trap_Cvar_Set( "hl_ggKills", va( "%i", d < 1 ? 1 : d > 5 ? 5 : d ) );
	} else if ( mode == 3 ) {
		d = (int)trap_Cvar_VariableValue( "hl_sndRounds" );
		if ( d < 1 ) d = 6;
		d += Stepper( 40, 252, "Rounds to win", va( "%i", d ) );
		trap_Cvar_Set( "hl_sndRounds", va( "%i", d < 1 ? 1 : d > 15 ? 15 : d ) );
	} else {
		limit += 5 * Stepper( 40, 252, "Score limit", va( "%i", limit ) );
	}
	if ( limit < 5 ) limit = 5;
	if ( limit > 200 ) limit = 200;
	minutes += Stepper( 40, 278, "Time limit", va( "%i min", minutes ) );
	if ( minutes < 1 ) minutes = 1;
	if ( minutes > 60 ) minutes = 60;

	if ( Item( 0, 330, 260, 30, 40, "Start Match", qtrue, NULL ) ) {
		trap_Cmd_ExecuteText( EXEC_APPEND, va( "g_gametype %i; hl_bots %i; hl_skill %i; fraglimit %i; timelimit %i; map %s\n",
			mode == 1 ? GT_TEAM : mode == 2 ? GT_GUNGAME : mode == 3 ? GT_SND : GT_FFA, bots, skill, limit, minutes, maps[mapIndex] ) );
		SetMenu( M_NONE );
	}
}

static void JoinMenu( void ) {
	Title( "JOIN SERVER" );
	Draw_Text( 40, 150, 13, colDim, "Address  (click to type)", 0 );
	if ( Button( 40, 168, 300, 26, va( "%s%s", address, field == 1 ? "_" : "" ), qfalse ) ) field = 1;
	if ( Button( 40, 210, 140, 30, "Connect", qtrue ) && address[0] ) {
		trap_Cmd_ExecuteText( EXEC_APPEND, va( "connect \"%s\"\n", address ) );
		SetMenu( M_NONE );
	}
}

static void StatBar( float x, float y, float w, const char *label, float frac ) {
	int		i, n;

	frac = frac > 1 ? 1 : frac < 0.05f ? 0.05f : frac;
	Draw_Text( x, y - 2, 11, colText, label, 0 );
	n = (int)( frac * ( w - 80 ) / 11 );
	for ( i = 0 ; i <= n ; i++ ) {
		Draw_Rect( x + 80 + i * 11, y, 9, 8, colOlive );
	}
}

static void Progress( int weapon, int *kills, int *heads ) {
	BG_ParseProgress( CvarString( va( "hl_w%i", weapon ) ), kills, heads );
}

static void Swatch( float x, float y, float w, float h, int camo ) {
	if ( camo ) {
		Draw_Tinted( x, y, w, h, trap_R_RegisterShaderNoMip( va( "textures/models/gc_%s", bg_camoFiles[camo] ) ), colWhite );
	}
}

// the next or previous thing this gun has unlocked
static int CycleAttachment( int weapon, int att, int dir ) {
	int		i, kills, heads, need;

	Progress( weapon, &kills, &heads );
	for ( i = 0 ; i < NUM_ATTACHMENTS ; i++ ) {
		att = ( att + dir + NUM_ATTACHMENTS ) % NUM_ATTACHMENTS;
		need = BG_AttachKills( weapon, att );
		if ( need >= 0 && kills >= need ) {
			return att;
		}
	}
	return ATT_NONE;
}

static int CycleCamo( int weapon, int camo, int dir ) {
	int		i, kills, heads;

	Progress( weapon, &kills, &heads );
	for ( i = 0 ; i < NUM_CAMOS ; i++ ) {
		camo = ( camo + dir + NUM_CAMOS ) % NUM_CAMOS;
		if ( heads >= bg_camoHeads[camo] ) {
			return camo;
		}
	}
	return 0;
}

// a narrow "< value >" picker under the class columns
static int Picker( float x, float y, float w, const char *value ) {
	int		d = 0;

	if ( Button( x, y, 20, 21, "<", qfalse ) ) d = -1;
	if ( Button( x + w - 20, y, 20, 21, ">", qfalse ) ) d = 1;
	Draw_Rect( x + 22, y, w - 44, 21, colPanel );
	Draw_Text( x + w / 2, y + 4, 12, colWhite, value, 1 );
	return d;
}

static void LoadoutMenu( void ) {
	int						i, sel, d, slot, kills, heads, next, need, mag, xp, gun, att;
	qboolean				locked, equipped;
	static int				editShown = -1, category, sidearm;
	char					cur[48];
	float					px, pw, cw, y, iw;
	static int				shown;		// weapon in the details panel
	const weaponDef_t		*w;
	loadout_t				l;

	Title( "CREATE A CLASS" );
	sel = (int)trap_Cvar_VariableValue( "hl_class" ) % NUM_CLASSES;
	for ( i = 0 ; i < NUM_CLASSES ; i++ ) {
		if ( Item( 0, 110 + i * 29, 200, 28, 40, va( "%s%s", bg_classNames[i], i == sel ? "  *" : "" ), i == editClass, NULL ) ) {
			editClass = i;
			editShown = -1;
			shown = 0;
		}
	}
	Q_strncpyz( cur, CvarString( va( "hl_class%i", editClass + 1 ) ), sizeof( cur ) );
	BG_ParseLoadout( cur, &l );

	// the details panel moves left and narrows on 4:3 screens
	px = scr_w < 760 ? 366 : 440;
	cw = px - 222;
	pw = scr_w - px - 14;
	if ( pw > 373 ) pw = 373;

	xp = (int)XP();
	// primaries by category, so a dozen guns fit one column
	if ( editShown != editClass ) {
		editShown = editClass;
		category = bg_weapons[bg_primaries[l.primary]].category;
	}
	Draw_Text( 207, 94, 10, colOlive, "PRIMARY", 0 );
	d = Picker( 207, 105, cw, bg_categoryNames[category] );
	category = ( category + d + NUM_CATEGORIES ) % NUM_CATEGORIES;
	y = 130;
	for ( i = 0 ; i < NUM_PRIMARIES ; i++ ) {
		gun = bg_primaries[i];
		if ( bg_weapons[gun].category != category ) {
			continue;
		}
		locked = !BG_Unlocked( gun, xp );
		if ( Button( 207, y, cw, 20, bg_weapons[gun].name, i == l.primary ) ) {
			if ( !locked && i != l.primary ) {
				l.att[0] = ATT_NONE;
				l.camo[0] = 0;
				l.primary = i;
			}
			shown = gun;		// a locked gun can still be looked over
		}
		if ( locked ) {
			Draw_Text( 207 + cw - 6, y + 4, 10, colDim, va( "Lv %i", bg_weapons[gun].level ), 2 );
		}
		y += 22;
	}

	Draw_Text( 207, 220, 10, colOlive, "SIDEARM", 0 );
	d = Picker( 207, 231, cw, bg_weapons[bg_secondaries[sidearm]].name );
	if ( d ) {
		sidearm = ( sidearm + d + NUM_SECONDARIES ) % NUM_SECONDARIES;
		shown = bg_secondaries[sidearm];
		if ( BG_Unlocked( shown, xp ) ) {
			l.secondary = sidearm;
			l.att[1] = ATT_NONE;
			l.camo[1] = 0;
		}
	}
	if ( !BG_Unlocked( bg_secondaries[sidearm], xp ) ) {
		Draw_Text( 207 + cw / 2, 254, 10, colRed, va( "Unlocks at level %i", bg_weapons[bg_secondaries[sidearm]].level ), 1 );
	}
	if ( !shown ) {
		shown = bg_primaries[l.primary];
		sidearm = l.secondary;
	}
	// attachments and camos belong to whichever slot is being looked at
	slot = bg_weapons[shown].category == CAT_PISTOL;
	Progress( shown, &kills, &heads );

	Draw_Text( 207, 279, 10, colOlive, "ATTACHMENT", 0 );
	// a locked gun only gets looked at
	equipped = shown == ( slot ? bg_secondaries[l.secondary] : bg_primaries[l.primary] );
	d = Picker( 207, 290, cw, bg_attNames[equipped ? l.att[slot] : 0] );
	if ( d && equipped ) l.att[slot] = CycleAttachment( shown, l.att[slot], d );
	Draw_Text( 207, 314, 10, colOlive, "CAMO", 0 );
	d = Picker( 207, 325, cw, bg_camoNames[equipped ? l.camo[slot] : 0] );
	if ( d && equipped ) l.camo[slot] = CycleCamo( shown, l.camo[slot], d );
	Swatch( 232, 329, 13, 13, equipped ? l.camo[slot] : 0 );
	Draw_Text( 207, 349, 10, colOlive, "PERK", 0 );
	d = Picker( 207, 360, cw, bg_perkNames[l.perk] );
	l.perk = ( l.perk + d + NUM_PERKS ) % NUM_PERKS;

	att = equipped ? l.att[slot] : ATT_NONE;
	w = &bg_weapons[shown];
	mag = BG_MagSize( shown, att );
	Draw_Rect( px, 94, pw, 319, colPanel );
	Draw_Rect( px, 94, pw, 1, colLine );
	Draw_Rect( px, 413, pw, 1, colLine );
	Draw_Head( px + 16, 102, 23, colTitle, w->name, 0 );
	Draw_Text( px + 16, 131, 11, colDim, va( "%i rounds  -  %s", mag, w->automatic ? "automatic" : "semi-automatic" ), 0 );
	iw = pw - 24 > 264 ? 264 : pw - 24;
	Draw_Tinted( px + ( pw - iw ) / 2, 144, iw, iw / 2, trap_R_RegisterShaderNoMip(
		att ? va( "gfx/menu/w_%s_%i", w->file, att ) : va( "gfx/menu/w_%s", w->file ) ), colWhite );
	Swatch( px + pw - 44, 104, 28, 28, equipped ? l.camo[slot] : 0 );

	// what this gun is working towards
	next = -1;
	need = 0;
	for ( i = 1 ; i < NUM_ATTACHMENTS ; i++ ) {
		d = BG_AttachKills( shown, i );
		if ( d > kills && ( next < 0 || d < need ) ) {
			next = i;
			need = d;
		}
	}
	Draw_Text( px + 16, 281, 11, next < 0 ? colYellow : colText, next < 0 ? va( "All attachments unlocked  -  %i kills", kills )
		: va( "%s: %i / %i kills", bg_attNames[next], kills, need ), 0 );
	for ( i = 1 ; i < NUM_CAMOS && bg_camoHeads[i] <= heads ; i++ ) {
	}
	Draw_Text( px + 16, 295, 11, i == NUM_CAMOS ? colYellow : colText, i == NUM_CAMOS ? va( "All camos unlocked  -  %i headshots", heads )
		: va( "%s camo: %i / %i headshots", bg_camoNames[i], heads, bg_camoHeads[i] ), 0 );

	y = 316;
	StatBar( px + 16, y, pw - 32, "Damage", w->damage * w->pellets / 150.0f );
	StatBar( px + 16, y + 14, pw - 32, "Fire rate", 72.0f / w->fireMsec );
	StatBar( px + 16, y + 28, pw - 32, "Range", w->farRange * ( att == ATT_SILENCER ? 0.7f : 1.0f ) / 3600.0f );
	StatBar( px + 16, y + 42, pw - 32, "Control", 1 - w->kickPitch * ( att == ATT_GRIP ? 0.62f : 1.0f ) / 4.5f );
	StatBar( px + 16, y + 56, pw - 32, "Mobility", ( w->moveScale - 0.82f ) * 4 );
	Draw_Text( px + 16, 394, 11, colText, va( "%s: %s", bg_perkNames[l.perk], bg_perkDesc[l.perk] ), 0 );

	Com_sprintf( cur, sizeof( cur ), "%i %i %i %i %i %i %i", l.primary, l.secondary, l.perk,
		l.att[0], l.att[1], l.camo[0], l.camo[1] );
	trap_Cvar_Set( va( "hl_class%i", editClass + 1 ), cur );
	if ( sel == editClass ) {
		trap_Cvar_Set( "hl_loadout", cur );
	}
	if ( !BG_Unlocked( shown, xp ) ) {
		Draw_Text( px + pw / 2, 262, 12, colRed, va( "LOCKED  -  reach level %i", w->level ), 1 );
	}
	hint = att ? bg_attDesc[att] : "Every class carries a knife and frags. Changes apply on your next spawn.";

	if ( Item( 0, 352, 200, 28, 40, sel == editClass ? "Equipped" : "Equip Class", qfalse, NULL ) ) {
		trap_Cvar_Set( "hl_class", va( "%i", editClass ) );
		trap_Cvar_Set( "hl_loadout", cur );
		if ( parentMenu == M_NONE ) SetMenu( M_NONE );
	}
}

// every gun's unlock ladder
static void ChallengesMenu( void ) {
	static int	gun = FIRST_GUN, category;
	int			i, d, n, kills, heads, need;
	float		x, y, w;

	Title( "CHALLENGES" );
	d = Picker( 20, 100, 170, bg_categoryNames[category] );
	if ( d ) {
		category = ( category + d + NUM_CATEGORIES + 1 ) % ( NUM_CATEGORIES + 1 );
		for ( i = FIRST_GUN ; i <= LAST_GUN ; i++ ) {
			if ( IS_GUN( i ) && bg_weapons[i].category == category ) {
				gun = i;
				break;
			}
		}
	}
	for ( i = FIRST_GUN, n = 0 ; i <= LAST_GUN ; i++ ) {
		if ( !IS_GUN( i ) || bg_weapons[i].category != category ) {
			continue;
		}
		if ( Item( 0, 130 + n * 29, 200, 28, 20, bg_weapons[i].name, i == gun, NULL ) ) {
			gun = i;
		}
		n++;
	}
	Progress( gun, &kills, &heads );
	w = scr_w - 228;
	if ( w > 590 ) w = 590;
	x = 214;
	Draw_Rect( x, 94, w, 320, colPanel );
	Draw_Head( x + 14, 101, 19, colTitle, bg_weapons[gun].name, 0 );
	if ( !BG_Unlocked( gun, (int)XP() ) ) {
		Draw_Text( x + 200, 106, 11, colRed, va( "Unlocks at level %i", bg_weapons[gun].level ), 0 );
	}
	Draw_Text( x + w - 14, 106, 11, colText, va( "%i kills   -   %i headshots", kills, heads ), 2 );

	Draw_Text( x + 14, 130, 10, colOlive, "ATTACHMENTS  -  KILLS", 0 );
	y = 144;
	for ( i = 1 ; i < NUM_ATTACHMENTS ; i++ ) {
		need = BG_AttachKills( gun, i );
		if ( need < 0 ) {
			continue;
		}
		Draw_Text( x + 14, y, 12, kills >= need ? colWhite : colDim, bg_attNames[i], 0 );
		Draw_Text( x + w / 2 - 14, y, 11, kills >= need ? colYellow : colDim,
			kills >= need ? "Unlocked" : va( "%i / %i", kills, need ), 2 );
		Draw_Rect( x + 14, y + 16, w / 2 - 28, 3, colBlack );
		Draw_Rect( x + 14, y + 16, ( w / 2 - 28 ) * ( kills >= need ? 1.0f : (float)kills / need ), 3, colYellow );
		y += 27;
	}

	Draw_Text( x + w / 2 + 6, 130, 10, colOlive, "CAMOS  -  HEADSHOTS", 0 );
	y = 144;
	for ( i = 1 ; i < NUM_CAMOS ; i++ ) {
		need = bg_camoHeads[i];
		Swatch( x + w / 2 + 6, y, 22, 20, i );
		Draw_Text( x + w / 2 + 34, y, 12, heads >= need ? colWhite : colDim, bg_camoNames[i], 0 );
		Draw_Text( x + w - 14, y, 11, heads >= need ? colYellow : colDim,
			heads >= need ? "Unlocked" : va( "%i / %i", heads, need ), 2 );
		Draw_Rect( x + w / 2 + 34, y + 16, w / 2 - 48, 3, colBlack );
		Draw_Rect( x + w / 2 + 34, y + 16, ( w / 2 - 48 ) * ( heads >= need ? 1.0f : (float)heads / need ), 3, colYellow );
		y += 27;
	}

	Draw_Text( x + 14, 318, 10, colOlive, "KILLSTREAKS  -  KILLS IN ONE LIFE", 0 );
	for ( i = 0 ; i < NUM_STREAKS ; i++ ) {
		Draw_Text( x + 14, 332 + i * 15, 12, colText, va( "%i   %s   [key %i]", bg_streakKills[i], bg_streakNames[i], 4 + i ), 0 );
	}
	Draw_Text( x + 14, 397, 10, colDim, "Unused streaks are lost when the match ends.", 0 );
	hint = gun == WP_RPG ? "Rockets cannot headshot, so every RPG kill counts towards its camos." : va( "Each attachment or camo unlocked is worth %i XP.", CHALLENGE_XP );
}

static int	barracksTab;

static void StatLine( float x, float y, const char *label, const char *value ) {
	Draw_Rect( x, y, 254, 19, colPanel );
	Draw_Text( x + 8, y + 3, 11, colDim, label, 0 );
	Draw_Text( x + 246, y + 3, 11, colWhite, value, 2 );
}

static const char *Ratio( int a, int b ) {
	return va( "%.2f", (float)a / ( b > 0 ? b : 1 ) );
}

// the career record the game keeps in hl_stats
static void ServiceRecord( void ) {
	int		s[NUM_STATS], i, w, kills, heads, best, bestKills;
	char	*p;
	float	y;

	p = (char *)CvarString( "hl_stats" );
	for ( i = 0 ; i < NUM_STATS ; i++ ) {
		s[i] = atoi( COM_Parse( &p ) );
	}
	best = 0;
	bestKills = 0;
	for ( w = FIRST_GUN ; w <= LAST_GUN ; w++ ) {
		if ( !IS_GUN( w ) ) continue;
		BG_ParseProgress( CvarString( va( "hl_w%i", w ) ), &kills, &heads );
		if ( kills > bestKills ) {
			best = w;
			bestKills = kills;
		}
	}

	Draw_Text( 40, 112, 10, colOlive, "CAREER", 0 );
	y = 128;
	StatLine( 40, y, "Time played", va( "%ih %02im", s[ST_TIME] / 3600, s[ST_TIME] / 60 % 60 ) );
	StatLine( 40, y += 21, "Matches finished", va( "%i", s[ST_MATCHES] ) );
	StatLine( 40, y += 21, "Wins", va( "%i", s[ST_WINS] ) );
	StatLine( 40, y += 21, "Losses", va( "%i", s[ST_MATCHES] - s[ST_WINS] ) );
	StatLine( 40, y += 21, "Kills", va( "%i", s[ST_KILLS] ) );
	StatLine( 40, y += 21, "Deaths", va( "%i", s[ST_DEATHS] ) );
	StatLine( 40, y += 21, "Kill / death ratio", Ratio( s[ST_KILLS], s[ST_DEATHS] ) );
	StatLine( 40, y += 21, "Headshot kills", va( "%i", s[ST_HEADSHOTS] ) );
	StatLine( 40, y += 21, "Knife kills", va( "%i", s[ST_KNIFE] ) );
	StatLine( 40, y += 21, "Favourite gun", best ? va( "%s  (%i)", bg_weapons[best].name, bestKills ) : "-" );

	Draw_Text( 306, 112, 10, colOlive, "KILLSTREAKS", 0 );
	y = 128;
	StatLine( 306, y, "Best killstreak", va( "%i", s[ST_BESTSTREAK] ) );
	for ( i = 0 ; i < NUM_STREAKS ; i++ ) {
		StatLine( 306, y += 21, va( "%s used", bg_streakNames[i] ), va( "%i", s[ST_AIRSTRIKE + i] ) );
	}
	Draw_Text( 306, y += 30, 10, colOlive, "SEARCH AND DESTROY", 0 );
	StatLine( 306, y += 16, "Bombs planted", va( "%i", s[ST_PLANTS] ) );
	StatLine( 306, y += 21, "Bombs defused", va( "%i", s[ST_DEFUSES] ) );
}

static void BarracksMenu( void ) {
	int		xp, rank, lo, hi, prestige, i;
	float	x;
	vec4_t	faded;

	Title( "BARRACKS" );
	if ( Button( 390, 62, 82, 20, "Rank", barracksTab == 0 ) ) barracksTab = 0;
	if ( Button( 478, 62, 82, 20, "Stats", barracksTab == 1 ) ) barracksTab = 1;
	if ( barracksTab ) {
		ServiceRecord();
		return;
	}
	xp = (int)XP();
	prestige = (int)trap_Cvar_VariableValue( "hl_prestige" );
	rank = BG_RankForXP( xp );
	lo = BG_XPForRank( rank );
	hi = BG_XPForRank( rank + 1 );

	Draw_Rect( 40, 100, 520, 130, colPanel );
	Icon( 58, 112, 96, BG_RankIcon( rank, prestige ), colWhite );
	Draw_Head( 176, 112, 26, colTitle, BG_RankName( rank ), 0 );
	Draw_Text( 176, 147, 13, colDim, va( "Rank %i of %i   -   Prestige %i", rank + 1, NUM_RANKS, prestige ), 0 );
	Draw_Rect( 176, 172, 366, 9, colBlack );
	if ( rank < NUM_RANKS - 1 ) {
		Draw_Rect( 176, 172, 366.0f * ( xp - lo ) / ( hi - lo ), 9, colYellow );
		Draw_Text( 176, 186, 12, colText, va( "%i XP to go", hi - xp ), 0 );
		Icon( 524, 185, 18, BG_RankIcon( rank + 1, 0 ), colWhite );
		Draw_Text( 520, 186, 12, colText, va( "Next: %s", BG_RankName( rank + 1 ) ), 2 );
	} else {
		Draw_Rect( 176, 172, 366, 9, colYellow );
		Draw_Text( 176, 186, 12, colText, "Highest rank reached", 0 );
	}
	Draw_Text( 176, 207, 11, colDim, va( "Kill %i   Headshot +%i   Knife +%i   Match %i   Win +%i",
		XP_KILL, XP_HEADSHOT, XP_KNIFE, XP_MATCH, XP_WIN ), 0 );

	Draw_Text( 40, 244, 10, colOlive, "PRESTIGE", 0 );
	Vector4Set( faded, 0.25f, 0.25f, 0.25f, 0.55f );
	for ( i = 1 ; i <= MAX_PRESTIGE ; i++ ) {
		x = 40 + ( i - 1 ) * 53;
		Draw_Rect( x, 258, 49, 62, i == prestige ? colPick : colPanel );
		Icon( x + 5, 262, 40, BG_RankIcon( 0, i ), i <= prestige ? colWhite : faded );
		Draw_Text( x + 24, 304, 11, i <= prestige ? colWhite : colDim, va( "%i", i ), 1 );
	}

	if ( prestige >= MAX_PRESTIGE ) {
		Draw_Text( 40, 338, 13, colYellow, "Maximum prestige.", 0 );
	} else if ( rank < NUM_RANKS - 1 ) {
		Draw_Text( 40, 338, 12, colDim, va( "Reach %s to enter the next prestige.", BG_RankName( NUM_RANKS - 1 ) ), 0 );
	} else if ( Item( 0, 336, 300, 28, 40, confirmPrestige ? "Click again to confirm" : "Enter Prestige", confirmPrestige,
			"Your rank and XP start over. You keep the new emblem." ) ) {
		if ( confirmPrestige ) {
			trap_Cvar_Set( "hl_prestige", va( "%i", prestige + 1 ) );
			trap_Cvar_Set( "hl_xp", "0" );
			confirmPrestige = 0;
		} else {
			confirmPrestige = 1;
		}
	}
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

#define MAX_RES		24

// the engine lists what the display supports in r_availableModes
static int Resolutions( int res[][2] ) {
	static const int	fallback[][2] = { { 1280, 720 }, { 1600, 900 }, { 1920, 1080 } };
	const char			*s;
	int					n, w, h;

	n = 0;
	for ( s = CvarString( "r_availableModes" ) ; *s && n < MAX_RES ; ) {
		w = atoi( s );
		while ( *s >= '0' && *s <= '9' ) s++;
		h = *s == 'x' ? atoi( s + 1 ) : 0;
		while ( *s && *s != ' ' ) s++;
		while ( *s == ' ' ) s++;
		if ( w >= 1024 && h >= 600 ) {
			res[n][0] = w;
			res[n][1] = h;
			n++;
		}
	}
	if ( !n ) {
		for ( ; n < 3 ; n++ ) {
			res[n][0] = fallback[n][0];
			res[n][1] = fallback[n][1];
		}
	}
	return n;
}

static int	resSel = -1;

static void SettingsMenu( void ) {
	int		full, w, d, i;
	int		res[MAX_RES][2], count;

	Title( "OPTIONS" );
	Draw_Text( 40, 119, 13, colDim, "Name", 0 );
	if ( Button( 180, 116, 154, 20, va( "%s%s", playerName, field == 2 ? "_" : "" ), qfalse ) ) field = 2;
	Adjust( 142, "Sensitivity", "sensitivity", 0.5f, 0.5f, 30, "%.1f" );
	Adjust( 168, "Aim sensitivity", "cg_adsSensitivity", 0.1f, 0.2f, 2, "%.1f" );
	Adjust( 194, "Field of view", "cg_fov", 5, 60, 110, "%.0f" );
	Adjust( 220, "Volume", "s_volume", 0.1f, 0, 1, "%.1f" );
	Adjust( 246, "Brightness", "r_gamma", 0.1f, 0.7f, 1.8f, "%.1f" );

	full = (int)trap_Cvar_VariableValue( "r_fullscreen" );
	if ( Stepper( 40, 272, "Fullscreen", full ? "On" : "Off" ) ) {
		trap_Cvar_Set( "r_fullscreen", full ? "0" : "1" );
	}
	i = (int)trap_Cvar_VariableValue( "cg_killcam" );
	if ( Stepper( 40, 324, "Kill cam", i ? "On" : "Off" ) ) {
		trap_Cvar_Set( "cg_killcam", i ? "0" : "1" );
	}
	// the video cvars are latched: they read the old value until Apply, so remember the pick here
	count = Resolutions( res );
	if ( resSel < 0 || resSel > count ) {
		resSel = 0;		// the desktop's own size
		if ( (int)trap_Cvar_VariableValue( "r_mode" ) == -1 ) {
			w = (int)trap_Cvar_VariableValue( "r_customwidth" );
			for ( i = 0 ; i < count ; i++ ) {
				if ( res[i][0] == w && res[i][1] == (int)trap_Cvar_VariableValue( "r_customheight" ) ) {
					resSel = i + 1;
				}
			}
		}
	}
	d = Stepper( 40, 298, "Resolution", resSel ? va( "%ix%i", res[resSel - 1][0], res[resSel - 1][1] ) : "Desktop" );
	if ( d ) {
		resSel = ( resSel + d + count + 1 ) % ( count + 1 );
		if ( resSel ) {
			trap_Cvar_Set( "r_mode", "-1" );
			trap_Cvar_Set( "r_customwidth", va( "%i", res[resSel - 1][0] ) );
			trap_Cvar_Set( "r_customheight", va( "%i", res[resSel - 1][1] ) );
		} else {
			trap_Cvar_Set( "r_mode", "-2" );
		}
	}
	Draw_Text( 372, 301, 11, colDim, va( "Now %ix%i", glconfig.vidWidth, glconfig.vidHeight ), 0 );
	if ( Item( 0, 360, 260, 28, 40, "Apply Video", qfalse, NULL ) ) trap_Cmd_ExecuteText( EXEC_APPEND, "vid_restart\n" );
}

// one clickable row: the action and what is bound to it
static void ControlRow( float x, float y, float w, float h, int index, const char *label, const int *keys ) {
	const char	*value;
	char		first[32];
	qboolean	over;

	over = Hover( x, y, w, h );
	Draw_Rect( x, y, w, h, colPanel );
	if ( over || capture == index ) {
		Draw_Grad( x, y, w, h, colBar, qfalse );
	}
	if ( capture == index ) {
		value = "press...";
	} else if ( !keys[0] ) {
		value = "-";
	} else {
		Q_strncpyz( first, KeyName( keys[0] ), sizeof( first ) );
		value = keys[1] ? va( "%s, %s", first, KeyName( keys[1] ) ) : first;
	}
	Draw_Text( x + 8, y + 3, 11, over ? colWhite : colDim, label, 0 );
	Draw_Text( x + w - 8, y + 3, 11, capture == index ? colYellow : colWhite, value, 2 );
	if ( capture < 0 && Clicked( over ) ) {
		capture = index;
		trap_Cvar_Set( "ui_bindCapture", "1" );
	}
}

static void PadMenu( void ) {
	int		keys[NUM_PAD_CONTROLS][2];
	int		i, d, layout;
	float	sens, w;
	int		invert;

	layout = (int)trap_Cvar_VariableValue( "hl_padLayout" ) != 0;
	if ( Stepper( 40, 96, "Preset", layout ? "Tactical" : "Regular" ) ) {
		PadBinds( !layout );
	}
	sens = trap_Cvar_VariableValue( "joy_sensitivity" );
	d = Stepper( 40, 122, "Look speed", va( "%.1f", sens ) );
	if ( d ) {
		sens += d * 0.1f;
		trap_Cvar_Set( "joy_sensitivity", va( "%.1f", sens < 0.3f ? 0.3f : sens > 2.5f ? 2.5f : sens ) );
	}
	invert = (int)trap_Cvar_VariableValue( "joy_invert" );
	if ( Stepper( 40, 148, "Invert look", invert ? "On" : "Off" ) ) {
		trap_Cvar_Set( "joy_invert", invert ? "0" : "1" );
	}
	w = ( scr_w - 88 ) / 2;
	if ( w > 300 ) w = 300;
	FindKeys( padControls, NUM_PAD_CONTROLS, qtrue, keys );
	for ( i = 0 ; i < NUM_PAD_CONTROLS ; i++ ) {
		ControlRow( 40 + ( i / 8 ) * ( w + 8 ), 180 + ( i % 8 ) * 22, w, 20, i, padControls[i].label, keys[i] );
	}
	Draw_Text( 40, 364, 11, colDim, "Click an action, then press a button. Start cancels. Sticks move and look.", 0 );
}

static void ControlsMenu( void ) {
	int		keys[NUM_KEY_CONTROLS][2];
	int		i;
	float	w;

	Title( "CONTROLS" );
	if ( Button( 340, 62, 106, 20, "Keyboard", controlsTab == 0 ) && capture < 0 ) controlsTab = 0;
	if ( Button( 454, 62, 106, 20, "Controller", controlsTab == 1 ) && capture < 0 ) controlsTab = 1;
	if ( Item( 0, 408, 200, 22, 40, "Reset to defaults", qfalse, NULL ) && capture < 0 ) {
		DefaultControls( controlsTab == 1 );
	}
	if ( controlsTab ) {
		PadMenu();
		return;
	}
	w = ( scr_w - 88 ) / 2;
	if ( w > 300 ) w = 300;
	FindKeys( keyControls, NUM_KEY_CONTROLS, qfalse, keys );
	for ( i = 0 ; i < NUM_KEY_CONTROLS ; i++ ) {
		ControlRow( 40 + ( i / 13 ) * ( w + 8 ), 92 + ( i % 13 ) * 22, w, 20, i, keyControls[i].label, keys[i] );
	}
	Draw_Text( 40, 386, 11, colDim, "Click an action, then press a key or mouse button. Delete clears, Esc cancels.", 0 );
}

static void InGameMenu( void ) {
	char	info[MAX_INFO_STRING];
	int		gt;

	trap_GetConfigString( CS_SERVERINFO, info, sizeof( info ) );
	gt = atoi( Info_ValueForKey( info, "g_gametype" ) );
	Draw_Grad( 0, 0, 420, 480, colBlack, qfalse );
	Draw_Head( 40, 60, 40, colTitle, "HARDLINE", 0 );
	if ( Item( 0, 118, 280, 28, 40, "Resume", qfalse, NULL ) ) SetMenu( M_NONE );
	if ( Item( 0, 146, 280, 28, 40, "Change Class", qfalse, NULL ) ) SetMenu( M_LOADOUT );
	if ( TEAM_GAME( gt ) ) {
		if ( Item( 0, 174, 280, 28, 40, "Join Red", qfalse, NULL ) ) { trap_Cmd_ExecuteText( EXEC_APPEND, "cmd team red\n" ); SetMenu( M_NONE ); }
		if ( Item( 0, 202, 280, 28, 40, "Join Blue", qfalse, NULL ) ) { trap_Cmd_ExecuteText( EXEC_APPEND, "cmd team blue\n" ); SetMenu( M_NONE ); }
	} else if ( Item( 0, 174, 280, 28, 40, "Join Fight", qfalse, NULL ) ) {
		trap_Cmd_ExecuteText( EXEC_APPEND, "cmd team free\n" );
		SetMenu( M_NONE );
	}
	if ( Item( 0, 230, 280, 28, 40, "Spectate", qfalse, NULL ) ) { trap_Cmd_ExecuteText( EXEC_APPEND, "cmd team spectator\n" ); SetMenu( M_NONE ); }
	if ( Item( 0, 258, 280, 28, 40, "Barracks", qfalse, NULL ) ) SetMenu( M_BARRACKS );
	if ( Item( 0, 286, 280, 28, 40, "Challenges", qfalse, NULL ) ) SetMenu( M_CHALLENGES );
	if ( Item( 0, 314, 280, 28, 40, "Options", qfalse, NULL ) ) SetMenu( M_SETTINGS );
	if ( Item( 0, 342, 280, 28, 40, "Controls", qfalse, NULL ) ) SetMenu( M_CONTROLS );
	if ( Item( 0, 376, 280, 28, 40, "Leave Match", qfalse, NULL ) ) trap_Cmd_ExecuteText( EXEC_APPEND, "disconnect\n" );
	if ( Item( 0, 406, 280, 28, 40, "Quit Game", qfalse, NULL ) ) trap_Cmd_ExecuteText( EXEC_APPEND, "quit\n" );
}

// the photo, cropped to the screen's shape
static void Backdrop( void ) {
	float	s;

	s = scr_w / 480 / 2;
	if ( s > 1 ) s = 1;
	trap_R_SetColor( colWhite );
	Draw_Part( 0, 0, scr_w, 480, ( 1 - s ) / 2, 0, ( 1 + s ) / 2, 1, trap_R_RegisterShaderNoMip( "gfx/menu/bg" ) );
	trap_R_SetColor( NULL );
	Draw_Grad( 0, 0, 470, 480, colPanel, qfalse );
}

static void Bars( void ) {
	Draw_Rect( 0, 0, scr_w, 34, colBlack );
	Draw_Rect( 0, 34, scr_w, 1, colLine );
	Draw_Rect( 0, 434, scr_w, 46, colBlack );
	Draw_Rect( 0, 433, scr_w, 1, colLine );
}

static void UI_Refresh( int time ) {
	uiClientState_t	cs;

	if ( menu == M_NONE || !( trap_Key_GetCatcher() & KEYCATCH_UI ) ) {
		click = rclick = qfalse;
		return;
	}
	hint = NULL;
	trap_GetClientState( &cs );
	if ( menu != M_INGAME ) {
		if ( cs.connState != CA_ACTIVE ) {
			Backdrop();
		} else {
			vec4_t	c;

			Vector4Set( c, 0.02f, 0.025f, 0.015f, 0.9f );
			Draw_Rect( 0, 0, scr_w, 480, c );
		}
		Bars();
	}
	switch ( menu ) {
	case M_MAIN: MainMenu(); break;
	case M_PLAY: PlayMenu(); break;
	case M_JOIN: JoinMenu(); break;
	case M_LOADOUT: LoadoutMenu(); break;
	case M_SETTINGS: SettingsMenu(); break;
	case M_CONTROLS: ControlsMenu(); break;
	case M_INGAME: InGameMenu(); break;
	case M_BARRACKS: BarracksMenu(); break;
	case M_CHALLENGES: ChallengesMenu(); break;
	default: break;
	}
	if ( menu != M_MAIN && menu != M_INGAME ) {
		if ( Item( 0, 444, 120, 26, 40, "Back", qfalse, NULL ) ) Back();
	}
	if ( hint ) {
		Draw_Text( menu == M_MAIN ? 58 : 140, 450, 12, colDim, hint, 0 );
	}
	// cursor
	Draw_Rect( mx - 1, my - 7, 2, 14, colYellow );
	Draw_Rect( mx - 7, my - 1, 14, 2, colYellow );
	click = rclick = qfalse;
}

static void DrawConnect( void ) {
	uiClientState_t	cs;

	trap_GetClientState( &cs );
	Backdrop();
	Bars();
	Draw_Head( scr_w / 2, 190, 40, colTitle, "HARDLINE", 1 );
	Draw_Text( scr_w / 2, 250, 14, colDim, va( "Connecting to %s...", cs.servername ), 1 );
	if ( cs.messageString[0] ) {
		Draw_Text( scr_w / 2, 274, 13, colRed, cs.messageString, 1 );
	}
}
