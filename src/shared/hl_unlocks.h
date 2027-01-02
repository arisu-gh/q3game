// Weapon challenges (attachments for kills, camos for headshots) and killstreaks.

enum { ATT_NONE, ATT_REDDOT, ATT_SILENCER, ATT_GRIP, ATT_EXTMAG, ATT_ACOG, ATT_LAUNCHER, NUM_ATTACHMENTS };

#define NUM_CAMOS		6		// 0 is the bare gun
#define CAMO_GOLD		5
#define FIRST_GUN		WP_AR
#define LAST_GUN		( WP_NUM_WEAPONS - 1 )	// skip WP_GRENADE with IS_GUN
#define CHALLENGE_XP	250

// ps->ammo[] slots past the weapons carry the rest of the loadout state
#define HL_CLIP_PRI		0
#define HL_CLIP_SEC		1
#define HL_CLIP_NONE	2		// always empty
#define HL_ATT_PRI		10
#define HL_ATT_SEC		11
#define HL_CAMOS		12		// primary | secondary << 8
#define HL_GL_AMMO		13
#define HL_GUNSHIP_TIME	14		// seconds left on the AC-130
#define HL_STAMINA		15		// msec of sprint left
#define STAMINA_MAX		4000
#define STAMINA_RECOVER	1200	// run dry and this much must come back first

#define BUTTON_LAUNCHER	1024	// +button10
#define FLAG_GUNSHIP	2		// in STAT_FLAGS: the player is gunning the AC-130

enum { STREAK_AIRSTRIKE, STREAK_HELI, STREAK_GUNSHIP, STREAK_MOAB, NUM_STREAKS };
#define STREAK_CYCLE	25		// the ladder starts over after the MOAB
#define MAX_HELD		99

enum { GUN_105, GUN_40, GUN_25, NUM_SHIP_GUNS };

// what an ET_GENERAL entity with a modelindex is
enum { PROP_NONE, PROP_JET, PROP_HELI, PROP_BOMB };

// career stats: the server says what happened ("st" command), the player's own game keeps the totals
enum { ST_TIME, ST_MATCHES, ST_WINS, ST_KILLS, ST_DEATHS, ST_HEADSHOTS, ST_KNIFE, ST_BESTSTREAK,
	ST_AIRSTRIKE, ST_HELI, ST_GUNSHIP, ST_MOAB, ST_PLANTS, ST_DEFUSES, NUM_STATS };

extern const char	*bg_attNames[NUM_ATTACHMENTS];
extern const char	*bg_attDesc[NUM_ATTACHMENTS];
extern const char	*bg_camoNames[NUM_CAMOS];
extern const char	*bg_camoFiles[NUM_CAMOS];
extern const int	bg_camoHeads[NUM_CAMOS];
extern const char	*bg_streakNames[NUM_STREAKS];
extern const int	bg_streakKills[NUM_STREAKS];

int		BG_AttachKills( int weapon, int att );		// -1 if the gun cannot take it
int		BG_Attachment( const playerState_t *ps, int weapon );
int		BG_Camo( const playerState_t *ps, int weapon );
int		BG_MagSize( int weapon, int att );
void	BG_ParseProgress( const char *s, int *kills, int *heads );
