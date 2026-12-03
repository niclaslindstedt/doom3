# DOOM 3 for macOS and Linux (id Software GPL source) — vanilla reference

Native macOS (Apple Silicon / x86_64) and Linux (x86_64 / aarch64) build of the original DOOM 3
source released by id Software under the GPL (https://github.com/id-Software/DOOM-3, commit
`a9c49da`, version 1.3.1). It is meant as a **vanilla reference**: you can check how the original
game works, looks and performs. The engine and game code in `DOOM-3/neo/` are unchanged except for
64-bit and compiler fixes. The SDL2 platform layer (video, input, audio) and the automation tooling
live in `DOOM-3/neo/sys/sdl/` and `tools/`. The game code is linked into the executable (id's
SCons option `gamedll=0`).

The first commit is the pristine upstream import, so `git diff <first commit>` shows every change.

## Requirements

macOS (Homebrew):

    brew install sdl2 p7zip

Debian / Ubuntu:

    sudo apt install build-essential libsdl2-dev zlib1g-dev libgl-dev libopenal-dev p7zip-full curl

(OpenAL is never used; the sound code only needs its headers. 7z and curl are for `make data`.)

## Game data (not included)

This repository contains source code only. DOOM 3's game data is copyrighted: copy it from your
own copy of the game:

    make data                             # from ~/Games/DOOM 3
    make data GAMEDIR="/path/to/DOOM 3"   # an installed game, or a folder with the 3 CD images (.iso)

`make data` reads `pak000.pk4`–`pak004.pk4` out of the CD images (or an install) and, if your copy
isn't patched, takes `pak005.pk4`–`pak008.pk4` from the Mac 1.3.1 patch image
(`Doom3Mac1.3.1RevA.dmg` in GAMEDIR, or `PATCH_DMG=...`) or else downloads id Software's
official 1.3.1 Linux patch (checked against known SHA-256 sums). The GPL source is 1.3.1 and needs that data.
Everything goes to `base/`, which is git-ignored.

### The free demo

id's DOOM 3 demo (version 1.1, 2004: Mars City and Mars City Underground) runs on its own build:

    make demo-data   # downloads id's Linux demo (485 MB) and installs demo/demo00.pk4 (or DEMO_FILE=...)
    make run-demo    # builds ./doom3-demo (id's ID_DEMO_BUILD) and starts it

The demo's license forbids redistributing it: `demo/` is git-ignored like `base/`.

## Build and run

    make             # build ./doom3
    make run         # build if needed, then play (ARGS="+set r_fullscreen 0 +map game/mars_city1")
    ./run.sh         # same as make run

Vanilla defaults: 640x480 fullscreen (`r_mode 3`; on displays without that mode, the closest one).
For a native resolution use `+set r_mode -1 +set r_customWidth 1920 +set r_customHeight 1080`.
Cmd/Alt+Enter toggles fullscreen, Cmd+Q quits on macOS, the key left of "1" opens the console.

## Automation

    tools/agentshot.py --map game/alphalabs1 --weapon shotgun --pause --out /tmp/shot
    tools/agentshot.py --demo demo1 --out /tmp/demo1
    tools/agentshot.py --shareware --map game/demo_mc_underground --out /tmp/shot   # the free demo

This loads the map, places the player, writes `/tmp/shot.png` and `/tmp/shot.json` (fps, render
timings, the renderer's own counters, player state). See `AGENTS.md`.

## License

GPL v3 with id's additional terms: see `LICENSE` (`DOOM-3/COPYING.txt`) and `DOOM-3/README.txt`.
