#!/bin/sh
# Launch DOOM 3 (id Software GPL source, SDL2 port for macOS and Linux). Extra args go to the
# engine, e.g.  ./run.sh +set r_fullscreen 0   or   ./run.sh +map game/mars_city1
cd "$(dirname "$0")" || exit 1
[ -x ./doom3 ] || make || exit 1
exec ./doom3 "$@"
