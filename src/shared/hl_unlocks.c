#include "../q3/q_shared.h"
#include "bg_public.h"

const char *bg_attNames[NUM_ATTACHMENTS] = {
	"No Attachment", "Red Dot", "Silencer", "Grip", "Extended Mags", "ACOG Scope", "Grenade Launcher"
};
const char *bg_attDesc[NUM_ATTACHMENTS] = {
	"Iron sights", "A clean sight picture", "Quiet, no muzzle flash, shorter range", "Less recoil and hip spread",
	"Bigger magazine, more spare ammo", "4x style zoom, slower to aim", "Press B or middle mouse to fire, 2 rounds"
};

const char *bg_camoNames[NUM_CAMOS] = { "No Camo", "Woodland", "Desert", "Digital", "Red Tiger", "Gold" };
const char *bg_camoFiles[NUM_CAMOS] = { "", "woodland", "desert", "digital", "redtiger", "gold" };
const int bg_camoHeads[NUM_CAMOS] = { 0, 5, 15, 30, 60, 100 };

const char *bg_streakNames[NUM_STREAKS] = { "Air Strike", "Attack Helicopter", "AC-130", "MOAB" };
const int bg_streakKills[NUM_STREAKS] = { 5, 7, 11, 25 };

// kills with a gun needed for each attachment, -1 where it does not fit
static const int attKills[WP_NUM_WEAPONS][NUM_ATTACHMENTS] = {
//	  none dot  sil grip ext acog  gl
	{ 0,   -1,  -1,  -1,  -1,  -1,  -1 },	// nothing
	{ 0,   -1,  -1,  -1,  -1,  -1,  -1 },	// knife
	{ 0,   10,  25,  -1,  50, 100,  75 },	// M4
	{ 0,   10,  25,  -1,  50,  -1,  -1 },	// MP5
	{ 0,   10,  -1,  25,  50,  -1,  -1 },	// M870
	{ 0,   -1,  10,  -1,  25,  -1,  -1 },	// M24
	{ 0,   10,  -1,  25,  50,  75,  -1 },	// M249
	{ 0,   10,  25,  -1,  50,  -1,  -1 },	// M9
	{ 0,   10,  -1,  -1,  -1,  -1,  -1 },	// .44
	{ 0,   -1,  -1,  -1,  -1,  -1,  -1 },	// frag
	{ 0,   10,  25,  -1,  50, 100,  75 },	// AK-47
	{ 0,   10,  25,  -1,  50,  75,  -1 },	// FAL
	{ 0,   10,  25,  -1,  50,  -1,  -1 },	// Uzi
	{ 0,   10,  25,  -1,  50,  -1,  -1 },	// P90
	{ 0,   10,  -1,  25,  50,  -1,  -1 },	// AA-12
	{ 0,   -1,  10,  -1,  25,  -1,  -1 },	// Dragunov
	{ 0,   -1,  -1,  -1,  15,  -1,  -1 },	// Barrett
	{ 0,   10,  -1,  25,  50,  75,  -1 },	// RPD
	{ 0,   -1,  10,  -1,  25,  -1,  -1 },	// Glock
	{ 0,   10,  -1,  -1,  -1,  -1,  -1 },	// Deagle
	{ 0,   -1,  -1,  -1,  -1,  -1,  -1 }	// RPG
};

int BG_AttachKills( int weapon, int att ) {
	if ( att == ATT_NONE ) {
		return 0;
	}
	if ( !IS_GUN( weapon ) || att < 0 || att >= NUM_ATTACHMENTS ) {
		return -1;
	}
	return attKills[weapon][att];
}

int BG_Attachment( const playerState_t *ps, int weapon ) {
	if ( weapon == ps->stats[STAT_PRIMARY] ) {
		return ps->ammo[HL_ATT_PRI];
	}
	if ( weapon == ps->stats[STAT_SECONDARY] ) {
		return ps->ammo[HL_ATT_SEC];
	}
	return ATT_NONE;
}

int BG_Camo( const playerState_t *ps, int weapon ) {
	if ( weapon == ps->stats[STAT_PRIMARY] ) {
		return ps->ammo[HL_CAMOS] & 255;
	}
	if ( weapon == ps->stats[STAT_SECONDARY] ) {
		return ( ps->ammo[HL_CAMOS] >> 8 ) & 255;
	}
	return 0;
}

int BG_MagSize( int weapon, int att ) {
	int		mag = bg_weapons[weapon].mag;

	return att == ATT_EXTMAG ? mag + ( mag + 1 ) / 2 : mag;
}

void BG_ParseProgress( const char *s, int *kills, int *heads ) {
	*kills = atoi( s );
	while ( *s && *s != ' ' ) {
		s++;
	}
	*heads = atoi( s );
}
