# DOOM 3 (id Software GPL release) -- SDL2 build for macOS and Linux, kept as a vanilla reference.
#   make              build ./doom3 (engine and game in one executable)
#   make data         copy the game data from your own DOOM 3 install or CDs (GAMEDIR) into base/
#   make run          build (if needed) and start the game
#   make demo         build ./doom3-demo, the build for id's free DOOM 3 demo (game dir demo/)
#   make demo-data    download the demo data into demo/ (or DEMO_FILE=/path/to/the demo .run)
#   make run-demo     build (if needed) and start the demo
#   make clean        remove build output
# Pass engine arguments with ARGS, e.g.  make run ARGS="+set r_fullscreen 0 +map game/mars_city1"
# Game data is copyrighted and is never part of this repository.

SRC      := DOOM-3/neo
JOBS     ?= $(shell getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)
MAKE_D3   = $(MAKE) -s -j$(JOBS) -C $(SRC) -f Makefile.sdl INSTALLDIR=$(CURDIR)
GAMEDIR  ?= $(HOME)/Games/DOOM 3
ARGS     ?=

all:
	$(MAKE_D3) install

data:
	@GAMEDIR="$(GAMEDIR)" ./tools/getdata.sh

run: all
	@[ -f base/pak000.pk4 ] || { echo "base/pak000.pk4 missing: run 'make data' (GAMEDIR=/path/to/DOOM 3)"; exit 1; }
	./doom3 $(ARGS)

demo:
	$(MAKE_D3) DEMO=1 install

demo-data:
	@./tools/getdemo.sh

run-demo: demo
	@[ -f demo/demo00.pk4 ] || { echo "demo/demo00.pk4 missing: run 'make demo-data'"; exit 1; }
	./doom3-demo $(ARGS)

clean:
	$(MAKE_D3) clean
	$(MAKE_D3) DEMO=1 clean
	rm -f doom3 doom3-demo

.PHONY: all data run demo demo-data run-demo clean
