// HARDLINE weapon, perk and loadout tables. Shared by server, client and menus.

#define BUTTON_ADS		32
#define BUTTON_RELOAD	64
#define BUTTON_GRENADE	128
#define BUTTON_SPRINT	256
#define BUTTON_MELEE	512
#define BUTTON_USE		4096	// +button12: plant and defuse

#define FLAG_NADE_HELD	1
#define FLAG_WINDED		4

// Gun Game takes the unused tournament slot. PERS_SCORE holds the level (0 based)
#define GT_GUNGAME		GT_TOURNAMENT
#define NUM_GG_LEVELS	14
#define PERS_GG_KILLS	PERS_IMPRESSIVE_COUNT	// kills towards the next level

// Search and Destroy takes the unused capture the flag slot
#define GT_SND			GT_CTF
#define TEAM_GAME( g )	( ( g ) == GT_TEAM || ( g ) == GT_SND )
#define CS_SND			28		// round state, see g_snd.c
#define CS_SND_SITES	29		// where A and B are
enum { SND_WAIT, SND_PLAY, SND_PLANTED, SND_OVER };

#define BASE_SPEED		240
#define BASE_HEALTH		100

typedef struct {
	const char	*name;
	const char	*file;		// model / sound prefix
	int			damage;
	int			pellets;
	int			fireMsec;
	int			automatic;
	int			mag;
	int			reserve;
	int			reloadMsec;
	float		hipSpread;	// degrees
	float		adsSpread;
	float		kickPitch;	// degrees of view climb per shot
	float		kickYaw;
	float		adsFov;
	int			adsMsec;
	float		moveScale;
	int			nearRange;	// full damage inside this
	int			farRange;	// farScale damage beyond this
	float		farScale;
	float		headScale;
	const char	*shortName;	// kill feed
	int			category;	// CAT_*
	int			level;		// level that unlocks it (rank + 1)
	int			flags;		// WF_*
} weaponDef_t;

#define WF_SCOPE	1		// full screen scope; useless from the hip
#define WF_ROCKET	2		// fires an explosive rocket

enum { CAT_AR, CAT_SMG, CAT_SHOTGUN, CAT_SNIPER, CAT_LMG, NUM_CATEGORIES, CAT_PISTOL = NUM_CATEGORIES, CAT_OTHER };

#define IS_GUN( w )		( ( w ) >= WP_AR && ( w ) < WP_NUM_WEAPONS && ( w ) != WP_GRENADE )
// something the player can hold
#define IS_HELD( w )	( ( w ) == WP_KNIFE || IS_GUN( w ) )

typedef enum { PERK_LIGHTWEIGHT, PERK_BANDOLIER, PERK_VEST, PERK_QUICKHANDS, NUM_PERKS } perk_t;

#define NUM_PRIMARIES	13
#define NUM_SECONDARIES	5
#define NUM_CLASSES		5

extern const weaponDef_t	bg_weapons[];
extern const int			bg_primaries[NUM_PRIMARIES];
extern const int			bg_secondaries[NUM_SECONDARIES];
extern const int			bg_ggLadder[NUM_GG_LEVELS];
extern const char			*bg_categoryNames[NUM_CATEGORIES + 1];
extern const char			*bg_perkNames[NUM_PERKS];
extern const char			*bg_perkDesc[NUM_PERKS];
extern const char			*bg_classNames[NUM_CLASSES];
extern const char			*bg_classDefaults[NUM_CLASSES];

typedef struct {
	int		primary, secondary, perk;	// indexes into the tables above
	int		att[2], camo[2];			// primary, secondary
} loadout_t;

// "primary secondary perk att1 att2 camo1 camo2"
void	BG_ParseLoadout( const char *s, loadout_t *l );
float	BG_Spread( const playerState_t *ps );
qboolean	BG_Unlocked( int weapon, int xp );
qboolean	BG_HasWeapon( const playerState_t *ps, int weapon );
// rounds in the magazine: ps->ammo[] is indexed by loadout slot, not by weapon
int		*BG_Clip( playerState_t *ps, int weapon );

#include "hl_unlocks.h"
