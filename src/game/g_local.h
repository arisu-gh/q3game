#include "../q3/q_shared.h"
#include "../shared/bg_public.h"
#include "../q3/g_public.h"

#define FRAMETIME		100
#define HISTORY			32
#define MAX_NODES		2048
#define MAX_LINKS		10
#define MAX_PATH		96

typedef struct gentity_s gentity_t;
typedef struct gclient_s gclient_t;

typedef struct {
	int		time;
	vec3_t	origin, mins, maxs;
} history_t;

typedef struct {
	int		target;			// enemy client, or -1
	int		seenTime;		// when the current target was first acquired
	int		lastSeen;		// last time it was visible
	vec3_t	lastPos;
	float	yaw, pitch;		// where the bot is looking
	float	errYaw, errPitch;
	int		nextErr;
	int		path[MAX_PATH];
	int		pathLen, pathPos;
	int		nextPath;
	int		strafe, strafeUntil;
	int		burstUntil, pauseUntil;
	int		stuckTime;
	vec3_t	stuckPos;
	int		jumpUntil;
	int		nadeTime;
} botState_t;

struct gclient_s {
	playerState_t	ps;				// communicated by server to clients, MUST be first

	int			connected;			// 0 no, 1 connecting, 2 in game
	int			isBot;
	team_t		team;
	char		name[36];
	usercmd_t	cmd;
	int			oldButtons;

	int			respawnTime;
	int			lastHurt;
	int			regenTime;
	int			deaths;
	int			enterTime;
	int			lastKiller;
	int			xp, prestige;		// only used to show a rank next to the name
	qboolean	headshot;			// set by the shot that is being applied

	int			damageTaken;
	vec3_t		damageFrom;

	history_t	history[HISTORY];
	int			historyHead;

	botState_t	bot;

	int			streak;				// kills since the last death
	int			stat[NUM_STATS];	// not yet sent to the player
	int			held[NUM_STREAKS];	// earned and not yet used, kept until spent
	int			botStreakTime;

	int			useStart;			// planting or defusing since, 0 if not
	vec3_t		useOrigin;

	int			gunshipEnd;			// level.time the AC-130 run finishes, 0 if not gunning
	int			gunshipNext[NUM_SHIP_GUNS];	// each cannon reloads on its own
	vec3_t		gunshipReturn;		// view to restore afterwards
};

struct gentity_s {
	entityState_t	s;				// communicated by server to clients
	entityShared_t	r;				// shared by both the server system and game

	gclient_t	*client;			// NULL if not a client
	qboolean	inuse;
	int			freetime;
	char		classname[24];
	int			health;
	qboolean	takedamage;
	int			eventTime;
	qboolean	freeAfterEvent;
	int			nextthink;
	void		(*think)( gentity_t *self );
	gentity_t	*parent;
	int			explodeTime;
};

typedef struct {
	int			time, previousTime;
	int			startTime;
	int			framenum;
	int			numEntities;
	int			teamScores[TEAM_NUM_TEAMS];
	int			intermission;		// time the match ended
	int			newMatch;
	int			nextBotCheck;
	int			numSpawns;
	vec3_t		spawnOrigin[64];
	float		spawnAngle[64];
	int			numNodes;
	vec3_t		nodeOrigin[MAX_NODES];
	int			nodeLinks[MAX_NODES][MAX_LINKS];
	int			nodeNumLinks[MAX_NODES];
	vec3_t		mapCenter;			// where aircraft circle
	float		mapRadius;
	float		airHeight;
	int			moabTime;			// detonation, 0 if none is falling
	int			moabOwner;
	// the latest scoring kill, for the final kill cam
	qboolean	winKill;
	int			killVictim, killAttacker, killMod, killTime;
	int			finalHold;		// extra intermission while it plays
	// Search and Destroy, from the map
	vec3_t		siteOrigin[2];
	int			numSideSpawns[2];	// attackers, defenders
	vec3_t		sideOrigin[2][16];
	float		sideAngle[2][16];
} level_locals_t;

extern level_locals_t	level;
extern gentity_t		g_entities[MAX_GENTITIES];
extern gclient_t		g_clients[MAX_CLIENTS];

extern vmCvar_t	g_gametype, g_fraglimit, g_timelimit, g_maxclients;
extern vmCvar_t	g_ggKills;
extern vmCvar_t	g_bots, g_botSkill, g_gravity, g_speed, g_friendlyFire;

// g_main.c
void		G_Printf( const char *fmt, ... ) Q_PRINTF_FUNC( 1, 2 );
gentity_t	*G_Spawn( void );
void		G_FreeEntity( gentity_t *e );
gentity_t	*G_TempEntity( vec3_t origin, int event );
void		G_SetOrigin( gentity_t *ent, vec3_t origin );
void		G_CalculateRanks( void );
void		G_SendScores( gentity_t *ent );

void		G_GiveXP( gentity_t *ent, int amount, const char *reason );

// g_client.c
char		*ClientConnect( int clientNum, qboolean firstTime, qboolean isBot );
void		ClientBegin( int clientNum );
void		ClientUserinfoChanged( int clientNum );
void		ClientDisconnect( int clientNum );
void		ClientCommand( int clientNum );
void		GiveLoadout( gentity_t *ent );
void		ClientSpawn( gentity_t *ent );
void		ClientThink_real( gentity_t *ent );
void		ClientEndFrame( gentity_t *ent );
void		SetTeam( gentity_t *ent, team_t team );
team_t		PickTeam( int ignore );

// g_combat.c
void		G_Damage( gentity_t *targ, gentity_t *inflictor, gentity_t *attacker, vec3_t dir, int damage, int mod );
void		G_RadiusDamage( vec3_t origin, gentity_t *attacker, float damage, float radius, int mod );
void		FireWeapon( gentity_t *ent );
void		FireMelee( gentity_t *ent );
void		FireLauncher( gentity_t *ent );
void		G_Explosion( vec3_t origin, gentity_t *attacker, int damage, int radius, int mod );
void		ThrowGrenade( gentity_t *ent );
void		G_RunMissile( gentity_t *ent );
qboolean	G_IsStreakMod( int mod );
void		G_StoreHistory( gentity_t *ent );
qboolean	G_OnSameTeam( gentity_t *a, gentity_t *b );

void		G_Stat( gentity_t *ent, int stat, int amount );

// g_streaks.c
void		G_StreakKill( gentity_t *attacker );
void		G_SendStreaks( gentity_t *ent, int earned );
void		G_UseStreak( gentity_t *ent, int streak );
void		G_StreakFrame( void );
void		G_EndGunship( gentity_t *ent );
void		G_ClearStreakObjects( void );
void		G_InitStreaks( void );

// g_snd.c
#define SNDBOT_URGENT	1		// matters more than chasing someone
#define SNDBOT_USE		2		// hold use once there
extern vmCvar_t	g_sndRounds;
void		G_SndReset( void );
int			G_SndSide( int team );
qboolean	G_SndLive( void );
qboolean	G_SndMustWait( void );
void		G_SndFrame( void );
qboolean	G_SndBotGoal( gentity_t *ent, vec3_t goal, int *flags );

void		G_EndMatch( const char *reason );

// g_bot.c
void		G_CheckBots( void );
void		G_BotThink( gentity_t *ent );
void		G_AddNode( void );

// syscalls
void	trap_Print( const char *text );
void	trap_Error( const char *text );
int		trap_Milliseconds( void );
int		trap_Argc( void );
void	trap_Argv( int n, char *buffer, int bufferLength );
void	trap_SendConsoleCommand( int exec_when, const char *text );
void	trap_Cvar_Register( vmCvar_t *cvar, const char *var_name, const char *value, int flags );
void	trap_Cvar_Update( vmCvar_t *cvar );
void	trap_Cvar_Set( const char *var_name, const char *value );
int		trap_Cvar_VariableIntegerValue( const char *var_name );
void	trap_Cvar_VariableStringBuffer( const char *var_name, char *buffer, int bufsize );
void	trap_LocateGameData( gentity_t *gEnts, int numGEntities, int sizeofGEntity_t, playerState_t *gameClients, int sizeofGameClient );
void	trap_DropClient( int clientNum, const char *reason );
void	trap_SendServerCommand( int clientNum, const char *text );
void	trap_SetConfigstring( int num, const char *string );
void	trap_GetConfigstring( int num, char *buffer, int bufferSize );
void	trap_GetUserinfo( int num, char *buffer, int bufferSize );
void	trap_SetUserinfo( int num, const char *buffer );
void	trap_GetServerinfo( char *buffer, int bufferSize );
void	trap_Trace( trace_t *results, const vec3_t start, const vec3_t mins, const vec3_t maxs, const vec3_t end, int passEntityNum, int contentmask );
int		trap_PointContents( const vec3_t point, int passEntityNum );
void	trap_LinkEntity( gentity_t *ent );
void	trap_UnlinkEntity( gentity_t *ent );
int		trap_EntitiesInBox( const vec3_t mins, const vec3_t maxs, int *list, int maxcount );
int		trap_BotAllocateClient( void );
void	trap_BotFreeClient( int clientNum );
void	trap_GetUsercmd( int clientNum, usercmd_t *cmd );
int		trap_BotGetServerCommand( int clientNum, char *message, int size );
qboolean	trap_GetEntityToken( char *buffer, int bufferSize );
void	trap_SnapVector( float *v );
