#include "../q3/q_shared.h"
#include "bg_public.h"

const weaponDef_t bg_weapons[WP_NUM_WEAPONS] = {
//	 name           file      dmg pel msec auto mag res  reload hip   ads   kickP  kickY  fov  adsms move  near  far   fscl  head
	{ "",           "none",     0, 0,  200, 0,   0,   0,    0,  0.0f, 0.0f, 0.0f,  0.0f,  90,  200, 1.00f,    0,    0, 1.0f, 1.0f },
	{ "Knife",      "knife",  100, 1,  600, 0,   0,   0,    0,  0.0f, 0.0f, 0.0f,  0.0f,  90,  100, 1.12f,   80,   80, 1.0f, 1.0f },
	{ "M4 Carbine", "ar",      28, 1,   90, 1,  30, 120, 2100,  3.2f, 0.25f, 0.55f, 0.30f, 58,  230, 1.00f, 1200, 2800, 0.7f, 1.7f },
	{ "MP5 SMG",    "smg",     23, 1,   72, 1,  32, 160, 1800,  2.4f, 0.70f, 0.40f, 0.35f, 66,  170, 1.07f,  600, 1600, 0.6f, 1.5f },
	{ "M870 Shotgun","shotgun",14, 9,  850, 0,   7,  35, 2600,  3.8f, 2.40f, 3.20f, 0.90f, 70,  220, 1.02f,  450, 1300, 0.4f, 1.3f },
	{ "M24 Sniper", "sniper", 105, 1, 1300, 0,   5,  25, 3000,  7.0f, 0.00f, 4.00f, 0.80f, 22,  360, 0.92f, 9000, 9000, 1.0f, 2.0f },
	{ "M249 LMG",   "lmg",     25, 1,  100, 1,  75, 150, 4200,  4.6f, 0.55f, 0.48f, 0.42f, 58,  360, 0.88f, 1600, 3200, 0.75f, 1.6f },
	{ "M9 Pistol",  "pistol",  30, 1,  130, 0,  15,  60, 1400,  2.0f, 0.45f, 1.10f, 0.40f, 70,  140, 1.08f,  600, 1600, 0.6f, 1.7f },
	{ ".44 Magnum", "magnum",  58, 1,  400, 0,   6,  30, 2300,  2.6f, 0.20f, 3.60f, 0.70f, 68,  180, 1.05f,  900, 2200, 0.65f, 1.8f },
	{ "Frag",       "grenade",130, 1,  800, 0,   0,   0,    0,  0.0f, 0.0f, 0.0f,  0.0f,  90,  100, 1.00f,    0,    0, 1.0f, 1.0f }
};

const int bg_primaries[NUM_PRIMARIES] = { WP_AR, WP_SMG, WP_SHOTGUN, WP_SNIPER, WP_LMG };
const int bg_secondaries[NUM_SECONDARIES] = { WP_PISTOL, WP_MAGNUM };

const int bg_ggLadder[NUM_GG_LEVELS] = {
	WP_PISTOL, WP_MAGNUM, WP_SHOTGUN, WP_SMG, WP_AR, WP_LMG, WP_SNIPER, WP_KNIFE
};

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
	if ( ps->weapon == WP_SNIPER && ads < 0.95f ) {
		spread += 3.0f;
	}
	return spread;
}
