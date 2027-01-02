# HARDLINE

A modern military arena shooter built on [ioquake3](https://ioquake3.org), the GPL
Quake III engine. Loadouts, aiming down sights, Team Deathmatch, Free For All, Gun Game,
Search and Destroy, four maps and bots. Keyboard and mouse or controller.

Everything is in this repository: engine, game code and game data.
**No Quake III Arena files are needed.**

Runs on Linux and Windows (64-bit).

## Get a ready-made build

Open the **Actions** tab, pick the latest green **build** run, and download one:

- `hardline-linux`: unpack it and run `./play-hardline`.
- `hardline-windows`: unzip it and run `play-hardline.exe`. If Windows reports a
  missing `VCRUNTIME140.dll`, install the Microsoft Visual C++ Redistributable.

## Build it yourself

**Linux:** you need a compiler, CMake 3.25+ and the SDL2 headers
(`sudo apt install build-essential cmake libsdl2-dev`), then:

    ./build.sh

**Windows:** you need Visual Studio with the C++ workload and CMake 3.25+
(SDL2 is included), then:

    cmake -S . -B build -A x64
    cmake --build build --config Release

The game lands in `build/Release/`. Run `play-hardline` from there.

## Controls

| Key | Action |
|---|---|
| W A S D | Move |
| Left mouse | Fire |
| Right mouse (hold) | Aim down sights |
| Shift | Sprint (uses stamina) |
| Space / Ctrl | Jump / crouch |
| R | Reload |
| G | Grenade |
| V or F | Melee |
| 1 2 3, Q, wheel | Switch weapon |
| E (hold) | Plant or defuse the bomb |
| L | Loadouts |
| Tab | Scores |

### Controller

Plug one in and play. The left stick moves the cursor in menus, A selects and B
goes back. **Controls > Controller** picks the layout, look speed and inversion.

Every key and button can be rebound under **Controls**, from the main menu or the
pause menu: pick an action, then press the new input.

| Button | Regular | Tactical |
|---|---|---|
| Left / right stick | Move / look | Move / look |
| RT / LT | Fire / aim | Fire / aim |
| RB / LB | Grenade / launcher | Grenade / launcher |
| A | Jump | Jump |
| B | Crouch (tap) | Knife |
| X | Reload, plant, defuse | Reload, plant, defuse |
| Y | Switch weapon or cannon | Switch weapon or cannon |
| Left stick click | Sprint (tap) | Sprint (tap) |
| Right stick click | Knife | Crouch (tap) |
| D-pad | Killstreaks | Killstreaks |
| Back / Start | Scores / menu | Scores / menu |

## Search and Destroy

One life a round. Attackers carry a bomb to site A or B and hold the use key
inside the striped square to plant it (if you are attacking, you start with it); defenders stop them or defuse it. Sides swap every three rounds, and
you watch a teammate once you are out. Set the number of rounds to win (6 by
default) when you start the game.

## Maps

| Map | Size | |
|---|---|---|
| Depot | Small | Shipping containers around a loading platform |
| Outpost | Small | Walled compound with rooftops |
| Township | Large | A suburban street with houses and back yards |
| Railyard | Large | A snowbound yard: trains across the tracks, warehouses and a footbridge |

On Depot, Township and Railyard the two team spawns cannot see each other.

## Arsenal

Guns unlock as you rank up, and lock again when you prestige.

| Rank | Unlocks |
|---|---|
| 1 | M4, MP5, M870, M24, M249, M9, .44 Magnum |
| 3 / 5 / 7 | Uzi / AK-47 / Glock 18 |
| 9 / 11 / 13 | AA-12 / Dragunov / P90 |
| 15 / 18 / 21 | Desert Eagle / FAL / RPD |
| 24 / 28 | RPG-7 / Barrett .50 |

The main menu shows the build number and commit you are running.

## Stats

**Barracks > Stats** keeps your time played, matches, wins, kills, deaths,
headshots, knife kills, best killstreak, streaks used and bombs planted and
defused. Counting starts with this version.

## Ranks, prestige and kill cam

Kills earn XP (100, plus 50 for a headshot or 25 for a knife), and so does
finishing a match (200, plus 300 for winning). There are 55 ranks. At the top
rank, **Barracks** offers **Enter Prestige**: rank and XP start over and you get
one of 10 prestige emblems.

When another player kills you, the kill cam replays it from their view. Click to
skip it. When a match ends on a kill, everyone sees the final kill cam before the
scoreboard. Air support kills are shown from above the victim. Both can be turned
off in Options.

Sprinting lasts about four seconds. A bar appears while stamina is missing, and if
you run dry you have to recover a little before sprinting again. Health comes back
after a few quiet seconds; the screen edges turn red when you are low.

XP and prestige are saved in your own game config (`hl_xp`, `hl_prestige`), and
servers trust what the client reports, so treat ranks as cosmetic.

## Attachments, camos and killstreaks

Each gun has its own challenges, listed in the **Challenges** menu. Kills with it
unlock attachments (red dot, silencer, grip, extended mags, ACOG, grenade
launcher, depending on the gun) and headshots unlock camos, from Woodland up to
Gold. Equip one attachment and one camo per gun in **Create a Class**. Attachments
and camos are off in Gun Game, apart from the gold knife you get for the last kill.

| Kills in one life | Killstreak | Key |
|---|---|---|
| 5 | Air strike | 4 |
| 7 | Attack helicopter | 5 |
| 11 | AC-130, which you gun yourself (1 / 2 / 3 picks the cannon) | 6 |
| 25 | MOAB, which kills every enemy, and can win the match | 7 |

Earned streaks stack until you use them or the match ends. Their kills count
towards your streak, which starts over after 25. While you are on the AC-130 your
body stays on the ground and can be killed; you keep the guns until your time is up. The grenade launcher fires with B or
the middle mouse button.

## Multiplayer

Choose **Start Game** to host (bots fill the empty slots) or **Join Server** to connect to an address.
A dedicated server is included: `hardline-server +set g_gametype 3 +map depot`
(`g_gametype` 0 is Free For All, 1 is Gun Game, 3 is Team Deathmatch).

## Gun Game

Everyone climbs the same ladder: M9, Desert Eagle, .44 Magnum, M870, AA-12, Uzi,
P90, M4, AK-47, RPD, Dragunov, Barrett, RPG, knife. Two kills move you up (`hl_ggKills`), and one knife kill on the
last level wins. A knife kill costs the victim a level, as does killing yourself.

## Layout

- `engine/` ioquake3 source (lightly changed: name, defaults, anti-aliasing fallback)
- `src/` game, client and menu code
- `data/` textures, models, sounds and maps
- `tools/` generators for `data/` (`python3 tools/make_data.py`, needs numpy, Pillow and the DejaVu fonts;
  menu fonts are in `tools/fonts/`)

## Licence

GPL v2 or later, see `COPYING.txt`. Based on id Software's Quake III Arena source
and the ioquake3 project. The Anton and Roboto fonts are under the SIL Open Font
License (see `tools/fonts/`).
