#include "../q3/q_shared.h"
#include "bg_public.h"

// three steps in each, then General
static const char *tiers[18] = {
	"Private", "Private First Class", "Specialist", "Corporal", "Sergeant", "Staff Sergeant",
	"Sergeant First Class", "Master Sergeant", "First Sergeant", "Sergeant Major",
	"Second Lieutenant", "First Lieutenant", "Captain", "Major", "Lieutenant Colonel",
	"Colonel", "Brigadier General", "Commander"
};

static int ClampRank( int rank ) {
	return rank < 0 ? 0 : rank >= NUM_RANKS ? NUM_RANKS - 1 : rank;
}

// each rank costs 60 more than the one before, starting at 400
int BG_XPForRank( int rank ) {
	rank = ClampRank( rank );
	return 400 * rank + 30 * rank * ( rank - 1 );
}

int BG_RankForXP( int xp ) {
	int		r;

	for ( r = 0 ; r < NUM_RANKS - 1 && xp >= BG_XPForRank( r + 1 ) ; r++ ) {
	}
	return r;
}

const char *BG_RankName( int rank ) {
	static const char	*steps[3] = { "", " II", " III" };

	rank = ClampRank( rank );
	if ( rank == NUM_RANKS - 1 ) {
		return "General";
	}
	return va( "%s%s", tiers[rank / 3], steps[rank % 3] );
}

// a prestige emblem replaces the rank badge
const char *BG_RankIcon( int rank, int prestige ) {
	if ( prestige > 0 ) {
		return va( "gfx/rank/p%02i", prestige > MAX_PRESTIGE ? MAX_PRESTIGE : prestige );
	}
	return va( "gfx/rank/r%02i", ClampRank( rank ) );
}
