#include "../q3/q_shared.h"
#include "bg_public.h"
#include "hl_rank.h"

const weaponDef_t bg_weapons[WP_NUM_WEAPONS] = {
//	 name             file       dmg pel msec auto mag res  reload hip   ads   kickP  kickY  fov  adsms move  near  far   fscl  head  short       category      lvl flags
	{ "",             "none",      0, 0,  200, 0,   0,   0,    0,  0.0f, 0.0f, 0.0f,  0.0f,  90,  200, 1.00f,    0,    0, 1.0f, 1.0f, "",          CAT_OTHER,    1,  0 },
	{ "Knife",        "knife",   100, 1,  600, 0,   0,   0,    0,  0.0f, 0.0f, 0.0f,  0.0f,  90,  100, 1.12f,   80,   80, 1.0f, 1.0f, "Knife",     CAT_OTHER,    1,  0 },
	{ "M4 Carbine",   "ar",       28, 1,   90, 1,  30, 120, 2100,  3.2f, 0.25f, 0.55f, 0.30f, 58,  230, 1.00f, 1200, 2800, 0.7f, 1.7f, "M4",        CAT_AR,       1,  0 },
	{ "MP5 SMG",      "smg",      23, 1,   72, 1,  32, 160, 1800,  2.4f, 0.70f, 0.40f, 0.35f, 66,  170, 1.07f,  600, 1600, 0.6f, 1.5f, "MP5",       CAT_SMG,      1,  0 },
	{ "M870 Shotgun", "shotgun",  14, 9,  850, 0,   7,  35, 2600,  3.8f, 2.40f, 3.20f, 0.90f, 70,  220, 1.02f,  450, 1300, 0.4f, 1.3f, "M870",      CAT_SHOTGUN,  1,  0 },
	{ "M24 Sniper",   "sniper",  105, 1, 1300, 0,   5,  25, 3000,  7.0f, 0.00f, 4.00f, 0.80f, 22,  360, 0.92f, 9000, 9000, 1.0f, 2.0f, "M24",       CAT_SNIPER,   1,  WF_SCOPE },
	{ "M249 LMG",     "lmg",      25, 1,  100, 1,  75, 150, 4200,  4.6f, 0.55f, 0.48f, 0.42f, 58,  360, 0.88f, 1600, 3200, 0.75f, 1.6f, "M249",     CAT_LMG,      1,  0 },
	{ "M9 Pistol",    "pistol",   30, 1,  130, 0,  15,  60, 1400,  2.0f, 0.45f, 1.10f, 0.40f, 70,  140, 1.08f,  600, 1600, 0.6f, 1.7f, "M9",        CAT_PISTOL,   1,  0 },
	{ ".44 Magnum",   "magnum",   58, 1,  400, 0,   6,  30, 2300,  2.6f, 0.20f, 3.60f, 0.70f, 68,  180, 1.05f,  900, 2200, 0.65f, 1.8f, ".44",      CAT_PISTOL,   1,  0 },
	{ "Frag",         "grenade", 200, 1,  800, 0,   0,   0,    0,  0.0f, 0.0f, 0.0f,  0.0f,  90,  100, 1.00f,    0,    0, 1.0f, 1.0f, "Frag",      CAT_OTHER,    1,  0 },
	{ "AK-47",        "ak",       35, 1,  100, 1,  30, 120, 2400,  3.6f, 0.35f, 0.80f, 0.45f, 58,  250, 0.98f, 1100, 2600, 0.7f, 1.7f, "AK-47",     CAT_AR,       5,  0 },
	{ "FAL",          "fal",      48, 1,  170, 0,  20,  80, 2500,  3.8f, 0.12f, 1.30f, 0.40f, 55,  270, 0.97f, 1700, 3400, 0.75f, 1.8f, "FAL",      CAT_AR,       18, 0 },
	{ "Uzi",          "uzi",      21, 1,   62, 1,  32, 192, 1700,  2.3f, 0.85f, 0.45f, 0.45f, 68,  150, 1.08f,  500, 1400, 0.55f, 1.4f, "Uzi",      CAT_SMG,      3,  0 },
	{ "P90",          "p90",      22, 1,   66, 1,  50, 150, 2300,  2.5f, 0.65f, 0.35f, 0.30f, 65,  190, 1.05f,  650, 1700, 0.6f, 1.5f, "P90",       CAT_SMG,      13, 0 },
	{ "AA-12",        "aa12",     11, 8,  300, 1,   8,  40, 2900,  4.2f, 3.00f, 1.80f, 0.80f, 72,  250, 0.96f,  400, 1100, 0.35f, 1.2f, "AA-12",    CAT_SHOTGUN,  9,  0 },
	{ "Dragunov",     "dragunov", 70, 1,  400, 0,  10,  40, 2800,  6.0f, 0.02f, 2.40f, 0.60f, 28,  320, 0.94f, 3500, 7000, 0.85f, 2.0f, "Dragunov", CAT_SNIPER,   11, WF_SCOPE },
	{ "Barrett .50",  "barrett", 150, 1, 1500, 0,   5,  20, 3800,  8.5f, 0.00f, 6.50f, 1.40f, 18,  450, 0.84f, 9000, 9000, 1.0f, 2.0f, ".50 BMG",   CAT_SNIPER,   28, WF_SCOPE },
	{ "RPD",          "rpd",      31, 1,  115, 1, 100, 200, 5200,  5.0f, 0.60f, 0.60f, 0.50f, 58,  390, 0.85f, 1700, 3400, 0.75f, 1.5f, "RPD",      CAT_LMG,      21, 0 },
	{ "Glock 18",     "glock",    20, 1,   60, 1,  20, 100, 1500,  2.6f, 0.90f, 0.55f, 0.55f, 70,  140, 1.08f,  450, 1200, 0.5f, 1.5f, "Glock 18",  CAT_PISTOL,   7,  0 },
	{ "Desert Eagle", "deagle",   62, 1,  280, 0,   7,  35, 1900,  2.8f, 0.25f, 3.80f, 0.80f, 66,  190, 1.04f, 1000, 2400, 0.65f, 1.9f, "Deagle",   CAT_PISTOL,   15, 0 },
	{ "RPG-7",        "rpg",     180, 1, 1000, 0,   1,   4, 3000,  3.0f, 0.30f, 5.00f, 1.00f, 65,  350, 0.90f, 2000, 4000, 1.0f, 1.0f, "RPG",       CAT_PISTOL,   24, WF_ROCKET }
};

const int bg_primaries[NUM_PRIMARIES] = { WP_AR, WP_SMG, WP_SHOTGUN, WP_SNIPER, WP_LMG,
	WP_AK, WP_FAL, WP_UZI, WP_P90, WP_AA12, WP_DRAGUNOV, WP_BARRETT, WP_RPD };
const int bg_secondaries[NUM_SECONDARIES] = { WP_PISTOL, WP_MAGNUM, WP_GLOCK, WP_DEAGLE, WP_RPG };
const char *bg_categoryNames[NUM_CATEGORIES + 1] = { "Assault Rifles", "SMGs", "Shotguns", "Sniper Rifles", "Machine Guns", "Sidearms" };

const int bg_ggLadder[NUM_GG_LEVELS] = {
	WP_PISTOL, WP_DEAGLE, WP_MAGNUM, WP_SHOTGUN, WP_AA12, WP_UZI, WP_P90, WP_AR, WP_AK, WP_RPD,
	WP_DRAGUNOV, WP_BARRETT, WP_RPG, WP_KNIFE
};

qboolean BG_Unlocked( int weapon, int xp ) {
	return BG_RankForXP( xp ) + 1 >= bg_weapons[weapon].level;
}

qboolean BG_HasWeapon( const playerState_t *ps, int weapon ) {
	return IS_HELD( weapon ) && ( weapon == WP_KNIFE || weapon == ps->stats[STAT_PRIMARY] || weapon == ps->stats[STAT_SECONDARY] );
}

int *BG_Clip( playerState_t *ps, int weapon ) {
	if ( weapon == ps->stats[STAT_PRIMARY] ) {
		return &ps->ammo[HL_CLIP_PRI];
	}
	if ( weapon == ps->stats[STAT_SECONDARY] ) {
		return &ps->ammo[HL_CLIP_SEC];
	}
	return &ps->ammo[HL_CLIP_NONE];
}

const char *bg_perkNames[NUM_PERKS] = { "Lightweight", "Bandolier", "Flak Vest", "Quick Hands" };
const char *bg_perkDesc[NUM_PERKS] = {
	"Move and sprint 10% faster",
	"Double reserve ammo, two extra frags",
	"Take 20% less damage",
	"Reload and aim 35% faster"
};

const char *bg_classNames[NUM_CLASSES] = { "Assault", "Run and Gun", "Breacher", "Recon", "Support" };
// "primary secondary perk" as indexes into the tables above
const char *bg_classDefaults[NUM_CLASSES] = { "0 0 2", "1 0 0", "2 1 0", "3 1 3", "4 0 1" };

void BG_ParseLoadout( const char *s, loadout_t *l ) {
	int		v[7];
	int		i, w;

	for ( i = 0 ; i < 7 ; i++ ) {
		while ( *s == ' ' ) {
			s++;
		}
		v[i] = atoi( s );
		while ( *s && *s != ' ' ) {
			s++;
		}
	}
	l->primary = ( v[0] >= 0 && v[0] < NUM_PRIMARIES ) ? v[0] : 0;
	l->secondary = ( v[1] >= 0 && v[1] < NUM_SECONDARIES ) ? v[1] : 0;
	l->perk = ( v[2] >= 0 && v[2] < NUM_PERKS ) ? v[2] : 0;
	for ( i = 0 ; i < 2 ; i++ ) {
		w = i ? bg_secondaries[l->secondary] : bg_primaries[l->primary];
		l->att[i] = BG_AttachKills( w, v[3 + i] ) >= 0 ? v[3 + i] : ATT_NONE;
		l->camo[i] = ( v[5 + i] >= 0 && v[5 + i] < NUM_CAMOS ) ? v[5 + i] : 0;
	}
}

// cone half angle in degrees, identical on server and client
float BG_Spread( const playerState_t *ps ) {
	const weaponDef_t	*w;
	float				ads, spread, speed;

	w = &bg_weapons[ps->weapon];
	ads = ps->stats[STAT_ADS] * 0.001f;
	spread = w->hipSpread + ( w->adsSpread - w->hipSpread ) * ads;

	if ( BG_Attachment( ps, ps->weapon ) == ATT_GRIP ) {
		spread *= 1.0f - 0.25f * ( 1.0f - ads );
	}

	speed = sqrt( ps->velocity[0] * ps->velocity[0] + ps->velocity[1] * ps->velocity[1] );
	spread *= 1.0f + ( speed / BASE_SPEED ) * ( 0.6f - 0.4f * ads );
	if ( ps->groundEntityNum == ENTITYNUM_NONE ) {
		spread = spread * 2.0f + 1.0f;
	} else if ( ps->pm_flags & PMF_DUCKED ) {
		spread *= 0.7f;
	}
	spread += ps->stats[STAT_BLOOM] * 0.01f * ( 1.0f - 0.75f * ads );
	// an unscoped sniper is never accurate
	if ( ( w->flags & WF_SCOPE ) && ads < 0.95f ) {
		spread += 3.0f;
	}
	return spread;
}
