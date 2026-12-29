// Ranks, XP and prestige, shared by the server, HUD and menus.

#define NUM_RANKS		55
#define MAX_PRESTIGE	10

#define XP_KILL			100
#define XP_HEADSHOT		50		// bonus
#define XP_KNIFE		25		// bonus
#define XP_MATCH		200		// finishing a match
#define XP_WIN			300		// bonus

int			BG_XPForRank( int rank );		// total XP needed to reach a rank, 0 based
int			BG_RankForXP( int xp );
const char	*BG_RankName( int rank );
const char	*BG_RankIcon( int rank, int prestige );
