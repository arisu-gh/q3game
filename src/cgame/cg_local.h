#include "../q3/q_shared.h"
#include "../q3/tr_types.h"
#include "../shared/bg_public.h"
#include "../q3/cg_public.h"

typedef struct { float muzzle[2], sight[2], hip[3], eye, dot[2], acog[2]; } weaponData_t;
extern const weaponData_t weaponData[WP_NUM_WEAPONS];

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
	int			xp, prestige;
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

enum { KC_OFF, KC_WAITING, KC_PLAYING };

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
	int			xpTime, xpAmount;		// score popup
	char		xpReason[32];
	int			rankTime;				// last promotion
	int			levelTime, lastLevel;	// Gun Game level up
	int			progStart, progMsec;	// planting or defusing
	int			chase, chaseButtons;	// teammate being watched in Search and Destroy
	int			nextBeep;
	int			kcState, kcFinal, kcVictim, kcKiller, kcMod, kcDeath, kcStart, kcFrom, kcMuzzle, kcShot, kcAtt, kcWeapon;
	float		kcAds;
	char		killText[64];
	int			oldHits;
	int			meleeTime, throwTime;
	int			reloadStart, reloadLen;
	int			muzzleTime;
	float		shake;
	int			deathTime;
	vec3_t		muzzleWorld;

	int			held[NUM_STREAKS], streak;
	int			earnedTime, earned;			// "air strike ready" popup
	int			unlockTime;					// challenge popup
	char		unlockTitle[64], unlockText[64];
	int			moabAt, moabPlayed;			// server time the MOAB lands
	int			acGun, acReady[NUM_SHIP_GUNS], acCooldown[NUM_SHIP_GUNS];	// AC-130 weapon and reloads

	qboolean	showScores;
	float		sprintFov;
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
	int				ggKills, sndRounds;
	int				gametype, fraglimit, timelimit, maxclients;
	int				levelStartTime;
	int				scores1, scores2;
	char			mapname[MAX_QPATH];
	clientInfo_t	clients[MAX_CLIENTS];
} cgs_t;

typedef struct {
	qhandle_t	vweap[WP_NUM_WEAPONS], wweap[WP_NUM_WEAPONS];
	qhandle_t	head, torsoCloth, torsoGear, pelvis, uleg, lleg, boot, uarm, farm, band;
	qhandle_t	nade, bomb;
	qhandle_t	skinRed, skinBlue, skinFfa[2];
	qhandle_t	att[WP_NUM_WEAPONS][NUM_ATTACHMENTS];	// [0] is the iron sights
	qhandle_t	skin[WP_NUM_WEAPONS][NUM_CAMOS][2];		// third person, first person
	qhandle_t	jet, heli, rotor, thermal;
	qhandle_t	rocket;
	sfxHandle_t	rocketLoop;
	sfxHandle_t	silenced[WP_NUM_WEAPONS], thunk, heliLoop, jetPass, siren, nuke, ship[NUM_SHIP_GUNS];
	qhandle_t	bandRed, bandBlue;
	qhandle_t	tracer, spark, smoke, flash, blood, fire, hole, scorch, shadow, dot, vignette, scope, arrow, hitmark;
	qhandle_t		snow;
	sfxHandle_t	fire_s[WP_NUM_WEAPONS];
	sfxHandle_t	reload, empty, raise, step[4], jump, land, pain, death, hit, kill, explode, bounce, throw_s, melee, impact, spawn, beep;
} media_t;

extern cg_t			cg;
extern cgs_t		cgs;
extern centity_t	cg_entities[MAX_GENTITIES];
extern media_t		media;
extern vmCvar_t		cg_fov, cg_sensAds, cg_loadout, cg_tracers, cg_draw2D;
extern vmCvar_t		cg_killcam, cg_xp, cg_prestige;
extern vmCvar_t		cg_progress[WP_NUM_WEAPONS];

const char	*CG_ConfigString( int index );
void		CG_Printf( const char *fmt, ... );
void		CG_EntityEvent( centity_t *cent, int event, int parm, vec3_t origin );
void		CG_PlayerEvent( int event, int parm );
void		CG_DrawScene( void );
void		CG_DrawHud( void );
void		CG_AddFeed( feed_t *list, const char *text );
int			CG_Team( int clientNum );
qboolean	CG_IsFriend( int clientNum );

void		CG_KillcamReset( void );
void		CG_KillcamRecord( void );
void		CG_KillcamStart( int killer, int mod );
void		CG_KillcamFinal( int killer, int victim, int mod, int age );
void		CG_Explosion( vec3_t origin, int size );
qboolean	CG_KillcamActive( void );
void		CG_DrawKillcam( void );
void		CG_AddSoldier( centity_t *cent );
void		CG_AddGun( refEntity_t *gun, int weapon, int att, int camo, int view );
qboolean	CG_Gunship( void );
void		CG_Tracer( const vec3_t start, const vec3_t end );
void		CG_AddEffects( void );
void		CG_ClearEffects( void );
const char	*CG_ModName( int mod );

#include "cg_syscalls.h"

#ifndef Vector4Set
#define Vector4Set(v,a,b,c,d)	((v)[0]=(a),(v)[1]=(b),(v)[2]=(c),(v)[3]=(d))
void CG_CountTime( void );
#endif
