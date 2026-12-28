# HARDLINE

A modern military arena shooter built on [ioquake3](https://ioquake3.org), the GPL
Quake III engine. Loadouts, aiming down sights, Team Deathmatch, Free For All, Gun Game and bots.

Everything is in this repository: engine, game code and game data.
**No Quake III Arena files are needed.**

Linux only.

## Get a ready-made build

Open the **Actions** tab, pick the latest green **build** run, and download
`hardline-linux`. Unpack it and run `./play-hardline`.

## Build it yourself

You need a compiler, CMake 3.25+ and the SDL2 headers
(`sudo apt install build-essential cmake libsdl2-dev`), then:

    ./build.sh

The game lands in `build/Release/`. Run `play-hardline` from there.

## Controls

| Key | Action |
|---|---|
| W A S D | Move |
| Left mouse | Fire |
| Right mouse (hold) | Aim down sights |
| Shift | Sprint |
| Space / Ctrl | Jump / crouch |
| R | Reload |
| G | Grenade |
| V or F | Melee |
| 1 2 3, Q, wheel | Switch weapon |
| L | Loadouts |
| Tab | Scores |

## Multiplayer

Choose **Play** to host (bots fill the empty slots) or **Join** to connect to an address.
A dedicated server is included: `hardline-server +set g_gametype 3 +map depot`
(`g_gametype` 0 is Free For All, 1 is Gun Game, 3 is Team Deathmatch).

## Gun Game

Everyone climbs the same ladder: M9, .44 Magnum, shotgun, SMG, carbine, LMG,
sniper, knife. Two kills move you up (`hl_ggKills`), and one knife kill on the
last level wins. A knife kill costs the victim a level, as does killing yourself.

## Layout

- `engine/` ioquake3 source (lightly changed: name, defaults, anti-aliasing fallback)
- `src/` game, client and menu code
- `data/` textures, models, sounds and maps
- `tools/` generators for `data/` (`python3 tools/make_data.py`, needs numpy, Pillow and the DejaVu fonts)

## Licence

GPL v2 or later, see `COPYING.txt`. Based on id Software's Quake III Arena source
and the ioquake3 project.
