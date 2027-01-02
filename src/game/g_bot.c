// Waypoint based combat bots. The map carries the navigation graph.
#include "g_local.h"

static const char *botNames[] = {
	"Vasquez", "Kowalski", "Okafor", "Reyes", "Novak", "Haddad", "Larsen", "Mbeki",
	"Ito", "Ferreira", "Quinn", "Sato", "Dragan", "Holt", "Amari", "Petrov"
};

static void AddBot( void ) {
	int			num, i, j;
	char		userinfo[MAX_INFO_STRING];
	const char	*name;

	num = trap_BotAllocateClient();
	if ( num < 0 ) {
		return;
	}
	name = "Bot";
	for ( i = 0 ; i < 16 ; i++ ) {
		name = botNames[( num + i ) % 16];
		for ( j = 0 ; j < g_maxclients.integer ; j++ ) {
			if ( g_clients[j].connected && !Q_stricmp( g_clients[j].name, name ) ) {
				break;
			}
		}
		if ( j == g_maxclients.integer ) {
			break;
		}
	}
	userinfo[0] = 0;
	Info_SetValueForKey( userinfo, "name", name );
	Info_SetValueForKey( userinfo, "rate", "25000" );
	Info_SetValueForKey( userinfo, "snaps", "20" );
	trap_SetUserinfo( num, userinfo );
	g_entities[num].r.svFlags |= SVF_BOT;
	ClientConnect( num, qtrue, qtrue );
	ClientBegin( num );
}

// keeps the number of bots matched to hl_bots, and teams even
void G_CheckBots( void ) {
	int		i, bots, humans, want, red, blue, victim, big;

	bots = humans = red = blue = 0;
	for ( i = 0 ; i < g_maxclients.integer ; i++ ) {
		if ( !g_clients[i].connected ) {
			continue;
		}
		if ( g_clients[i].isBot ) {
			bots++;
		} else {
			humans++;
		}
		if ( g_clients[i].team == TEAM_RED ) {
			red++;
		}
		if ( g_clients[i].team == TEAM_BLUE ) {
			blue++;
		}
	}
	want = g_bots.integer;
	if ( want > g_maxclients.integer - humans - 1 ) {
		want = g_maxclients.integer - humans - 1;
	}
	if ( want < 0 ) {
		want = 0;
	}
	// wait for the first human on a listen server
	if ( !humans && !trap_Cvar_VariableIntegerValue( "dedicated" ) ) {
		return;
	}
	if ( bots < want ) {
		AddBot();
		level.nextBotCheck = level.time + 100;
		return;
	}

	big = red > blue + 1 ? TEAM_RED : blue > red + 1 ? TEAM_BLUE : TEAM_FREE;
	victim = -1;
	for ( i = 0 ; i < g_maxclients.integer ; i++ ) {
		if ( g_clients[i].connected && g_clients[i].isBot
			&& ( big == TEAM_FREE || g_clients[i].team == big ) ) {
			victim = i;
		}
	}
	if ( victim < 0 ) {
		return;
	}
	if ( bots > want ) {
		trap_DropClient( victim, "was removed" );
	} else if ( big != TEAM_FREE && g_clients[victim].ps.stats[STAT_HEALTH] <= 0 ) {
		SetTeam( &g_entities[victim], big == TEAM_RED ? TEAM_BLUE : TEAM_RED );
	}
}

static qboolean Visible( vec3_t from, gentity_t *target, vec3_t spot ) {
	trace_t	tr;

	VectorCopy( target->client->ps.origin, spot );
	spot[2] += 8;
	trap_Trace( &tr, from, NULL, NULL, spot, ENTITYNUM_NONE, MASK_SOLID );
	if ( tr.fraction == 1.0f ) {
		return qtrue;
	}
	spot[2] += 18;		// head over cover
	trap_Trace( &tr, from, NULL, NULL, spot, ENTITYNUM_NONE, MASK_SOLID );
	return tr.fraction == 1.0f;
}

static int NearestNode( vec3_t pos ) {
	int		i, best;
	float	d, bestD;
	vec3_t	delta, a, b, mins, maxs;
	trace_t	tr;

	VectorSet( mins, -15, -15, -4 );
	VectorSet( maxs, 15, 15, 24 );
	best = 0;
	bestD = 1e9;
	for ( i = 0 ; i < level.numNodes ; i++ ) {
		VectorSubtract( level.nodeOrigin[i], pos, delta );
		delta[2] *= 4;
		d = VectorLengthSquared( delta );
		if ( d >= bestD ) {
			continue;
		}
		VectorCopy( pos, a );
		VectorCopy( level.nodeOrigin[i], b );
		// a body has to fit: a bare line would pick nodes seen through windows
		trap_Trace( &tr, a, mins, maxs, b, ENTITYNUM_NONE, MASK_PLAYERSOLID & ~CONTENTS_BODY );
		if ( tr.fraction < 1.0f && d > 64 * 64 ) {
			continue;
		}
		best = i;
		bestD = d;
	}
	return best;
}

// breadth first search, returns the path from start toward goal
static void FindPath( botState_t *bs, int start, int goal ) {
	static int	from[MAX_NODES], queue[MAX_NODES], rev[MAX_NODES];
	int			head, tail, n, i, m, len;

	for ( i = 0 ; i < level.numNodes ; i++ ) {
		from[i] = -1;
	}
	head = tail = 0;
	queue[tail++] = start;
	from[start] = start;
	while ( head < tail ) {
		n = queue[head++];
		if ( n == goal ) {
			break;
		}
		for ( i = 0 ; i < level.nodeNumLinks[n] ; i++ ) {
			// vary the order so bots do not all take one route
			m = level.nodeLinks[n][( i + start ) % level.nodeNumLinks[n]];
			if ( m >= 0 && m < level.numNodes && from[m] < 0 ) {
				from[m] = n;
				queue[tail++] = m;
			}
		}
	}
	bs->pathPos = 0;
	bs->pathLen = 0;
	if ( from[goal] < 0 ) {
		return;
	}
	len = 0;
	for ( n = goal ; n != start && len < MAX_NODES ; n = from[n] ) {
		rev[len++] = n;
	}
	rev[len++] = start;
	for ( i = len - 1 ; i >= 0 && bs->pathLen < MAX_PATH ; i-- ) {
		bs->path[bs->pathLen++] = rev[i];
	}
}

static float TurnToward( float current, float target, float maxStep ) {
	float	d;

	d = AngleNormalize180( target - current );
	if ( d > maxStep ) {
		d = maxStep;
	} else if ( d < -maxStep ) {
		d = -maxStep;
	}
	return AngleNormalize180( current + d );
}

// how far away a player can be heard
static float Noise( gentity_t *o ) {
	playerState_t	*ps = &o->client->ps;
	float			speed;

	if ( ps->weaponstate == WEAPON_FIRING && ps->weapon > WP_KNIFE ) {
		return BG_Attachment( ps, ps->weapon ) == ATT_SILENCER ? 240 : 900;
	}
	speed = sqrt( ps->velocity[0] * ps->velocity[0] + ps->velocity[1] * ps->velocity[1] );
	if ( ps->pm_flags & PMF_SPRINTING ) {
		return 220;
	}
	return speed > 120 ? 130 : 36;		// crouched or still is all but silent
}

static void FindTarget( gentity_t *ent, botState_t *bs, vec3_t eye, int skill ) {
	int			i, best;
	float		d, bestD, yaw;
	gentity_t	*o;
	vec3_t		dir, angles, spot;

	best = -1;
	bestD = 1e9;
	for ( i = 0 ; i < g_maxclients.integer ; i++ ) {
		o = &g_entities[i];
		if ( o == ent || !o->inuse || o->health <= 0 || o->client->team == TEAM_SPECTATOR || G_OnSameTeam( ent, o ) ) {
			continue;
		}
		VectorSubtract( o->client->ps.origin, eye, dir );
		d = VectorLength( dir );
		if ( i == bs->target ) {
			d *= 0.6f;		// stick with the current fight
		}
		if ( d >= bestD ) {
			continue;
		}
		vectoangles( dir, angles );
		yaw = fabs( AngleNormalize180( angles[YAW] - bs->yaw ) );
		// outside its view a bot only notices what it could hear
		if ( i != bs->target && yaw > 45 + skill * 15 && d > Noise( o ) ) {
			continue;
		}
		if ( !Visible( eye, o, spot ) ) {
			continue;
		}
		best = i;
		bestD = d;
	}
	if ( best >= 0 ) {
		if ( best != bs->target || level.time - bs->lastSeen > 1200 ) {
			bs->seenTime = level.time;
		}
		bs->target = best;
		bs->lastSeen = level.time;
		VectorCopy( g_clients[best].ps.origin, bs->lastPos );
	}
}

// A bot has no connection reading what the server sends it. Left to pile up,
// those commands overflow and the server drops the bot mid-match.
static void DiscardServerCommands( int clientNum ) {
	char	cmd[MAX_STRING_CHARS];

	while ( trap_BotGetServerCommand( clientNum, cmd, sizeof( cmd ) ) ) {
	}
}

void G_BotThink( gentity_t *ent ) {
	gclient_t			*cl;
	botState_t			*bs;
	usercmd_t			*cmd;
	playerState_t		*ps;
	gentity_t			*enemy;
	const weaponDef_t	*w;
	vec3_t				eye, dir, angles, spot, move;
	float				dist, wantYaw, wantPitch, turn, errScale, fwd, side, len;
	int					skill, msec, reserve;
	qboolean			fighting, visible, obj, arrived;
	vec3_t				objective;
	int					objFlags, goalNode;

	DiscardServerCommands( ent - g_entities );

	cl = ent->client;
	bs = &cl->bot;
	ps = &cl->ps;
	cmd = &cl->cmd;
	skill = g_botSkill.integer < 1 ? 1 : g_botSkill.integer > 3 ? 3 : g_botSkill.integer;
	msec = level.time - level.previousTime;

	memset( cmd, 0, sizeof( *cmd ) );
	cmd->serverTime = level.time;
	cmd->weapon = ps->weapon;

	if ( ps->stats[STAT_HEALTH] <= 0 || level.intermission ) {
		return;		// auto respawn handles the rest
	}

	VectorCopy( ps->origin, eye );
	eye[2] += ps->viewheight;
	FindTarget( ent, bs, eye, skill );

	enemy = NULL;
	visible = qfalse;
	dist = 0;
	if ( bs->target >= 0 ) {
		enemy = &g_entities[bs->target];
		if ( !enemy->inuse || enemy->health <= 0 || G_OnSameTeam( ent, enemy ) || level.time - bs->lastSeen > 5000 ) {
			bs->target = -1;
			enemy = NULL;
		} else {
			visible = bs->lastSeen == level.time && Visible( eye, enemy, spot );
		}
	}
	fighting = enemy && visible;
	objFlags = 0;
	arrived = qfalse;
	obj = G_SndBotGoal( ent, objective, &objFlags );
	// shoot back first; otherwise the objective may matter more than a memory
	if ( obj && ( fighting || ( enemy && !( objFlags & SNDBOT_URGENT ) ) ) ) {
		obj = qfalse;
	}

	// ---- weapon choice ----
	cmd->weapon = ps->stats[STAT_PRIMARY];
	reserve = ps->stats[STAT_RESERVE_PRI];
	if ( !*BG_Clip( ps, cmd->weapon ) && ( fighting || !reserve ) ) {
		cmd->weapon = ps->stats[STAT_SECONDARY];
		if ( !*BG_Clip( ps, cmd->weapon ) && !ps->stats[STAT_RESERVE_SEC] ) {
			cmd->weapon = WP_KNIFE;
		}
	}
	w = &bg_weapons[ps->weapon];

	// ---- navigation ----
	VectorClear( move );
	if ( level.numNodes && obj ) {
		float	dx = objective[0] - ps->origin[0], dy = objective[1] - ps->origin[1];
		float	away = sqrt( dx * dx + dy * dy );

		// planting, defusing and picking the bomb up need to be close; guarding does not
		arrived = away < ( objFlags & ( SNDBOT_USE | SNDBOT_URGENT ) ? 48 : 220 ) && fabs( objective[2] - ps->origin[2] ) < 72;
		if ( !arrived ) {
			goalNode = NearestNode( objective );
			if ( bs->pathPos >= bs->pathLen || level.time > bs->nextPath || bs->path[bs->pathLen - 1] != goalNode ) {
				FindPath( bs, NearestNode( ps->origin ), goalNode );
				bs->nextPath = level.time + 3000;
			}
			// the last stretch is off the graph
			if ( away < 180 || bs->pathPos >= bs->pathLen ) {
				VectorSubtract( objective, ps->origin, move );
			} else {
				VectorSubtract( level.nodeOrigin[bs->path[bs->pathPos]], ps->origin, move );
				if ( move[0] * move[0] + move[1] * move[1] < 40 * 40 && fabs( move[2] ) < 48 ) {
					bs->pathPos++;
				}
			}
			move[2] = 0;
			VectorNormalize( move );
		}
	} else if ( level.numNodes && !( fighting && dist < 0 ) ) {
		if ( bs->pathPos >= bs->pathLen || level.time > bs->nextPath ) {
			int		start, goal;

			start = NearestNode( ps->origin );
			if ( enemy ) {
				goal = NearestNode( bs->lastPos );
			} else {
				goal = rand() % level.numNodes;
				// hunt: often head for where an opponent actually is
				if ( random() < 0.25f * skill ) {
					int		k = rand() % g_maxclients.integer;

					if ( g_entities[k].inuse && &g_entities[k] != ent && g_entities[k].health > 0
						&& !G_OnSameTeam( ent, &g_entities[k] ) ) {
						goal = NearestNode( g_clients[k].ps.origin );
					}
				}
			}
			FindPath( bs, start, goal );
			bs->nextPath = level.time + ( enemy ? 1500 : 9000 );
		}
		if ( bs->pathPos < bs->pathLen ) {
			VectorSubtract( level.nodeOrigin[bs->path[bs->pathPos]], ps->origin, move );
			if ( move[0] * move[0] + move[1] * move[1] < 40 * 40 && fabs( move[2] ) < 48 ) {
				bs->pathPos++;
			}
			move[2] = 0;
			VectorNormalize( move );
		} else if ( enemy ) {
			VectorSubtract( bs->lastPos, ps->origin, move );
			move[2] = 0;
			VectorNormalize( move );
		}
	}

	// ---- aim ----
	wantPitch = 0;
	wantYaw = bs->yaw;
	turn = ( 180 + skill * 110 ) * msec / 1000.0f;
	if ( enemy ) {
		if ( visible ) {
			VectorSubtract( spot, eye, dir );
		} else {
			VectorSubtract( bs->lastPos, eye, dir );
		}
		dist = VectorLength( dir );
		vectoangles( dir, angles );
		if ( level.time > bs->nextErr ) {
			bs->nextErr = level.time + 250 + rand() % 250;
			errScale = ( 4 - skill ) * 2.4f;
			// aim settles the longer the target is in view
			if ( level.time - bs->seenTime > 900 ) {
				errScale *= 0.6f;
			}
			bs->errYaw = crandom() * errScale;
			bs->errPitch = crandom() * errScale * 0.6f;
		}
		wantYaw = angles[YAW] + bs->errYaw;
		wantPitch = AngleNormalize180( angles[PITCH] ) + bs->errPitch;
	} else if ( VectorLengthSquared( move ) > 0.1f ) {
		vectoangles( move, angles );
		wantYaw = angles[YAW];
	} else if ( arrived ) {
		// keep watch
		wantYaw = bs->yaw + 40;
		turn = 90 * msec / 1000.0f;
	}
	bs->yaw = TurnToward( bs->yaw, wantYaw, turn );
	bs->pitch = TurnToward( bs->pitch, wantPitch, turn );

	// ---- fire control ----
	if ( fighting ) {
		if ( level.time - bs->seenTime > 650 - skill * 150
			&& fabs( AngleNormalize180( wantYaw - bs->yaw ) ) < 8 && level.time > bs->pauseUntil ) {
			if ( ps->weapon == WP_KNIFE ) {
				if ( dist < 80 ) {
					cmd->buttons |= BUTTON_ATTACK;
				}
			} else if ( ( !( w->flags & WF_SCOPE ) || ps->stats[STAT_ADS] >= 950 )
				&& ( !( w->flags & WF_ROCKET ) || dist > 220 ) ) {		// no rockets at their own feet
				if ( w->automatic ) {
					if ( level.time > bs->burstUntil + 250 ) {
						bs->burstUntil = level.time + 250 + rand() % ( dist < 500 ? 900 : 300 );
					}
					if ( level.time < bs->burstUntil ) {
						cmd->buttons |= BUTTON_ATTACK;
					}
				} else if ( !( cl->oldButtons & BUTTON_ATTACK ) ) {
					cmd->buttons |= BUTTON_ATTACK;
					bs->pauseUntil = level.time + ( 4 - skill ) * 90;
				}
			}
		}
		if ( ps->weapon > WP_KNIFE && ( dist > 450 || ( w->flags & WF_SCOPE ) ) && w->category != CAT_SHOTGUN ) {
			cmd->buttons |= BUTTON_ADS;
		}
		if ( level.time > bs->strafeUntil ) {
			bs->strafe = rand() % 3 - 1;
			bs->strafeUntil = level.time + 300 + rand() % 600;
		}
		if ( dist > 250 && dist < 800 && ps->stats[STAT_GRENADES] > 0 && level.time > bs->nadeTime ) {
			bs->nadeTime = level.time + 9000 + rand() % 9000;
			if ( rand() % 3 == 0 ) {
				cmd->buttons |= BUTTON_GRENADE;
				bs->pitch -= 5;
			}
		}
		if ( dist < 70 && !( cl->oldButtons & BUTTON_MELEE ) && rand() % 4 < skill ) {
			cmd->buttons |= BUTTON_MELEE;
		}
	} else if ( ps->weapon > WP_KNIFE && *BG_Clip( ps, ps->weapon ) < w->mag / 2 ) {
		cmd->buttons |= BUTTON_RELOAD;
	}

	// ---- turn world movement into forward/right relative to view ----
	fwd = side = 0;
	if ( VectorLengthSquared( move ) > 0.1f ) {
		float	yaw = DEG2RAD( bs->yaw );

		fwd = move[0] * cos( yaw ) + move[1] * sin( yaw );
		side = move[0] * sin( yaw ) - move[1] * cos( yaw );
	}
	if ( fighting ) {
		// hold ground at the weapon's preferred range and strafe
		len = w->category == CAT_SHOTGUN || ps->weapon == WP_KNIFE ? 40 : ( w->flags & WF_SCOPE ) ? 1600 : 450;
		if ( dist < len ) {
			fwd = dist < len * 0.4f && ps->weapon != WP_KNIFE ? -0.6f : 0;
			side = 0;
		}
		side += bs->strafe * 0.8f;
	}
	cmd->forwardmove = (int)( fwd > 1 ? 127 : fwd < -1 ? -127 : fwd * 127 );
	cmd->rightmove = (int)( side > 1 ? 127 : side < -1 ? -127 : side * 127 );
	if ( !enemy && fwd > 0.85f ) {
		cmd->buttons |= BUTTON_SPRINT;
	}

	if ( trap_Cvar_VariableIntegerValue( "hl_botdebug" ) && level.framenum % 100 == ent - g_entities ) {
		G_Printf( "bot %i obj %i %i %i pos %i %i %i tgt %i fight %i path %i/%i fwd %i side %i weap %i ammo %i hp %i\n", (int)( ent - g_entities ), obj ? (int)objective[0] : 0, obj ? (int)objective[1] : 0, obj ? objFlags : -1,
			(int)ps->origin[0], (int)ps->origin[1], (int)ps->origin[2], bs->target, fighting, bs->pathPos, bs->pathLen,
			cmd->forwardmove, cmd->rightmove, ps->weapon, *BG_Clip( ps, ps->weapon ), ps->stats[STAT_HEALTH] );
	}

	// ---- unstick ----
	if ( level.time > bs->stuckTime ) {
		vec3_t	d;

		VectorSubtract( ps->origin, bs->stuckPos, d );
		if ( !fighting && !arrived && VectorLength( d ) < 30 ) {
			bs->jumpUntil = level.time + 250;
			bs->pathLen = 0;
			bs->strafe = rand() & 1 ? 1 : -1;
			bs->strafeUntil = level.time + 600;
		}
		VectorCopy( ps->origin, bs->stuckPos );
		bs->stuckTime = level.time + 900;
	}
	if ( level.time < bs->jumpUntil ) {
		cmd->upmove = 127;
		cmd->rightmove = bs->strafe * 127;
	}

	if ( arrived && ( objFlags & SNDBOT_USE ) ) {
		cmd->forwardmove = cmd->rightmove = cmd->upmove = 0;
		cmd->buttons = BUTTON_USE;
	}

	cmd->angles[PITCH] = ANGLE2SHORT( bs->pitch ) - ps->delta_angles[PITCH];
	cmd->angles[YAW] = ANGLE2SHORT( bs->yaw ) - ps->delta_angles[YAW];
	// cheat only: hold bots still to look at them
	if ( trap_Cvar_VariableIntegerValue( "hl_botfreeze" ) && trap_Cvar_VariableIntegerValue( "sv_cheats" ) ) {
		cmd->forwardmove = cmd->rightmove = cmd->upmove = 0;
		cmd->buttons = 0;
	}
}
