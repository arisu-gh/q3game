#include "../q3/q_shared.h"
#include "../q3/tr_types.h"
#include "../shared/bg_public.h"
#include "../q3/cg_public.h"

typedef struct {
	entityState_t	currentState;
	entityState_t	nextState;
	qboolean		currentValid;
	qboolean		interpolate;
	int				previousEvent;
	int				snapShotTime;
	vec3_t			lerpOrigin, lerpAngles;
	vec3_t			lastOrigin;
	float			walkPhase, walkBlend;
	int				muzzleTime;
	int				dieTime;
} centity_t;

typedef struct {
	qboolean	valid;
	char		name[36];
	int			team;
	int			score, deaths;
} clientInfo_t;

typedef struct {
	int			type;			// LE_*
	int			start, end;
	vec3_t		origin, vel;
	float		radius, grow, gravity;
	float		color[4];
	qhandle_t	shader;
} localEnt_t;

enum { LE_FREE, LE_SPRITE, LE_TRACER };

#define MAX_LOCALS		384
#define MAX_MARKS		96
#define MAX_FEED		5

typedef struct {
	qhandle_t	shader;
	int			time, numVerts;
	polyVert_t	verts[10];
} mark_t;

typedef struct {
	int			time;
	char		text[96];
} feed_t;

typedef struct {
	int			time, oldTime, frametime;
	int			clientNum;
	int			serverCommandSequence;
	int			latestSnapshotNum, processedSnapshotNum;
	snapshot_t	*snap, *nextSnap;
	snapshot_t	activeSnapshots[2];

	playerState_t	predicted;
	qboolean	validPPS;
	int			eventSequence;
	int			weaponSelect;
	int			lastSpawnCount;

	refdef_t	refdef;
	vec3_t		viewangles;

	float		ads;			// 0..1
	float		bobCycle, bobAmt;
	float		swayYaw, swayPitch;
	vec3_t		lastAngles;
	float		kick;			// viewmodel recoil
	float		stepChange;
	int			stepTime;
	float		landChange;
	int			landTime;
	int			damageTime;
	float		damageYaw, damageAmount;
	int			hitTime, killTime;
	char		killText[64];
	int			oldHits;
	int			meleeTime, throwTime;
	int			reloadStart, reloadLen;
	int			muzzleTime;
	float		shake;
	int			deathTime;
	vec3_t		muzzleWorld;

	qboolean	showScores;
	int			scoresRequested;
	int			numScores;
	int			sortedScores[MAX_CLIENTS];
	int			teamScores[2];
	int			crosshairClient, crosshairTime;

	char		centerText[128];
	int			centerTime;
	feed_t		feed[MAX_FEED];
	feed_t		chat[MAX_FEED];
} cg_t;

typedef struct {
	gameState_t		gameState;
	glconfig_t		glconfig;
	int				ggKills;
	int				gametype, fraglimit, timelimit, maxclients;
	int				levelStartTime;
	int				scores1, scores2;
	char			mapname[MAX_QPATH];
	clientInfo_t	clients[MAX_CLIENTS];
} cgs_t;

typedef struct {
	qhandle_t	vweap[WP_NUM_WEAPONS], wweap[WP_NUM_WEAPONS];
	qhandle_t	head, torsoCloth, torsoGear, pelvis, uleg, lleg, boot, uarm, farm, band;
	qhandle_t	nade;
	qhandle_t	skinRed, skinBlue, skinFfa[2];
	qhandle_t	bandRed, bandBlue;
	qhandle_t	tracer, spark, smoke, flash, blood, fire, hole, scorch, shadow, dot, vignette, scope, arrow, hitmark;
	sfxHandle_t	fire_s[WP_NUM_WEAPONS];
	sfxHandle_t	reload, empty, raise, step[4], jump, land, pain, death, hit, kill, explode, bounce, throw_s, melee, impact, spawn;
} media_t;

extern cg_t			cg;
extern cgs_t		cgs;
extern centity_t	cg_entities[MAX_GENTITIES];
extern media_t		media;
extern vmCvar_t		cg_fov, cg_sensAds, cg_loadout, cg_tracers, cg_draw2D;

const char	*CG_ConfigString( int index );
void		CG_Printf( const char *fmt, ... );
void		CG_EntityEvent( centity_t *cent, int event, int parm, vec3_t origin );
void		CG_PlayerEvent( int event, int parm );
void		CG_DrawScene( void );
void		CG_DrawHud( void );
void		CG_AddFeed( feed_t *list, const char *text );
int			CG_Team( int clientNum );
qboolean	CG_IsFriend( int clientNum );

#include "cg_syscalls.h"

#ifndef Vector4Set
#define Vector4Set(v,a,b,c,d)	((v)[0]=(a),(v)[1]=(b),(v)[2]=(c),(v)[3]=(d))
#endif
