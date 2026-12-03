# DOOM 3 — vanilla reference

## Purpose

This directory is a **reference copy of the original DOOM 3 (2004; GPL source release of 1.3.1,
2011)**. Use it to check how the original game does things, and how it looks and behaves: engine,
renderer (interactions, stencil shadows, ARB2 programs, materials), game logic (weapons, AI,
physics, scripts), GUIs, sound, file formats. Its value depends on it staying vanilla:

- **Do not "improve" the engine or the game code.** No gameplay or bug fixes, no renderer upgrades,
  no new features, no modernised defaults. Answer "how does DOOM 3 do X" from the code as id wrote it.
- The only acceptable changes are those needed to compile and run on modern macOS and Linux:
  platform layer, 64-bit correctness, compiler fixes. Keep them minimal and comment them
  (`// SDL port: ...`). Add any new deviation to the list below.
- When you cite behavior, cite file and function (e.g. `DOOM-3/neo/game/Weapon.cpp:idWeapon::Event_LaunchProjectiles`).

## Layout

```
doom3/
  Makefile           make / make data / make run / make clean  (wraps DOOM-3/neo/Makefile.sdl)
  run.sh             starts ./doom3 (builds first if missing); extra args are passed through
  tools/agentshot.py automation: place player, screenshot, fps/render stats (see Agent tooling)
  tools/getdata.sh   make data: paks from an install or the CD images, plus the 1.3.1 patch paks
  tools/getdemo.sh   make demo-data: id's free demo (demo/demo00.pk4)
  .github/workflows/build.yml  CI: compile on Linux (gcc, clang, x86_64 + aarch64) and macOS; no game data
  doom3              built executable (engine and game code in one binary)
  doom3-demo         the demo build (make demo: ID_DEMO_BUILD, game directory demo/)
  base/              game data: local only, git-ignored, NEVER commit or publish
    pak000-004.pk4   the retail paks (1.0)
    pak005-008.pk4   the 1.3.1 patch paks (scripts, GUIs, fixes); required by this source
    DoomConfig.cfg   written by the game on quit (your settings); savegames/ screenshots/ too
    agent/           scratch cfgs and the fs_savepath of tools/agentshot.py
  demo/              id's free demo data: local only, git-ignored (its license forbids redistribution)
    demo00.pk4       the whole demo (1.1, 2004); agent/ as in base/
  DOOM-3/            source of https://github.com/id-Software/DOOM-3 (commit a9c49da) + SDL2 port
    neo/Makefile.sdl build file for this port (detects Darwin/Linux); output in neo/build-darwin/ or build-linux/
    neo/sys/sdl/     new SDL2 platform layer (macOS and Linux) and agent commands (all new code lives here)
    neo/sys/posix/   id's POSIX layer: event queue, tty console, files, network, threads, signals (used)
    neo/sys/linux/ osx/ win32/   id's X11/OSS, Cocoa/CoreAudio and Windows layers (reference; only
                     linux/stack.cpp is compiled)
    neo/framework/   common, cvars, commands, filesystem (pk4), session (menus, save/load, demos), async network
    neo/renderer/    renderer: front end (tr_*.cpp), back ends (draw_arb2.cpp ...), images, models, GUI drawing
    neo/game/        the game code (built in, not as gamex86.so); neo/d3xp/ (Resurrection of Evil): NOT built
    neo/idlib/       math, containers, parser/lexer, SIMD (only Simd_Generic is compiled)
    neo/ui/ sound/ cm/   GUI system, sound system (and OggVorbis), collision models
    neo/tools/       dmap, aas, roq compilers and renderbump are built (as in id's Linux build); the
                     editors (MFC) are Windows only, NOT built
```

## Game data (never committed)

The repository contains **source code only**. Paks, the CD key, the built binary and everything
the game writes (DoomConfig.cfg, savegames, screenshots, demos, logs) are git-ignored
(`.gitignore` ignores the whole top-level `base/`, `*.pk4`, `doomkey`). Never add them, not even
with `git add -f`. Check `git status` before committing. To set up a checkout from your own copy:

```
make data                             # GAMEDIR defaults to ~/Games/DOOM 3
make data GAMEDIR="/path/to/DOOM 3"   # an install (base/*.pk4) or a folder with the 3 CD images
```

On this machine `~/Games/DOOM 3` holds the three retail CD images (Windows, version 1.0):
disc 1 has `pak002.pk4`, disc 2 `pak000-001.pk4`, disc 3 `pak003-004.pk4` (in `Setup/Data/base/`;
`game00.pk4` is the Windows game DLL and is not needed). `tools/getdata.sh` extracts them with 7z
(macOS without 7z: hdiutil). The 1.3.1 patch paks (pak005-008) are not on the CDs: the script
takes them from the Mac patch image `Doom3Mac1.3.1RevA.dmg` if it is in GAMEDIR (or
`PATCH_DMG=/path/to/it`; its installer payload has identical paks), else it
downloads id's official Linux 1.3.1 patch (`doom3-linux-1.3.1.1304.x86.run`, a makeself archive,
from a mirror of ftp.idsoftware.com), checks its SHA-256 and extracts only `base/pak005-008.pk4`.
There is no CD key on this machine: the build doesn't need one (`ID_ENFORCE_KEY 0`, see below);
it only matters for internet multiplayer.

### The free demo

`make demo-data` (`tools/getdemo.sh`) downloads id's Linux demo installer
(`doom3-linux-1.1.1286-demo.x86.run`, 485 MB, from the same ftp.idsoftware.com mirror; or
`DEMO_FILE=/path/to/it`), checks its SHA-256 and extracts only `demo/demo00.pk4`. `make demo` builds
`./doom3-demo` with id's `ID_DEMO_BUILD` (SCons `TARGET_DEMO`): game directory `demo/`, the pak
checksum check ("Running in restricted demo mode"), `endOfDemo` at the end of the last map, no
nightmare skill. Maps: `game/demo_mars_city1`, `game/demo_mars_city2`, `game/demo_mc_underground`
(no timedemo in the demo pak). The demo's scripts are 1.1, older than this 1.3.1 game code: the only
incompatibility found is the weapon script field `WEAPON_NETFIRING` (see deviations). The demo pak
only has the assets of its own levels: spawning or giving things from later levels (`give all`,
`spawn monster_zombie_maint`) gives missing-asset warnings and can crash in image loading
(`R_Dropsample` on a missing image), as with any incomplete data. The demo's license forbids
redistribution, so it is never committed and CI does not use it either.

CI (`.github/workflows/build.yml`, job `demo-run`) runs the demo headless on ubuntu-latest:
`make demo-data` downloads it on every run (not cached, not uploaded), then `xvfb-run` +
`tools/agentshot.py --shareware` load `game/demo_mc_underground` and `game/demo_mars_city1` with
Mesa's llvmpipe (software OpenGL; ARB2 path, 24/8 depth/stencil), check the JSON and upload the
captures, JSON and logs as the `demo-captures` artifact (10-20 fps at 640x480). llvmpipe draws
scattered black speckles on lit walls that the Apple and other GPU drivers don't: the interaction
passes use `GL_EQUAL` depth tests against the depth prepass (`draw_common.cpp`), which needs
position-invariant vertex programs (`OPTION ARB_position_invariant`) to match the fixed-function
depth pass exactly. Treat llvmpipe captures as a smoke test, not a visual reference.

Without the game data (e.g. in the cloud) only the demo can run.

## Build and run

macOS: Homebrew `sdl2` (zlib and OpenGL are in the SDK). Linux (Debian/Ubuntu; x86_64 and
aarch64, gcc or clang):

```
sudo apt install build-essential libsdl2-dev zlib1g-dev libgl-dev libopenal-dev p7zip-full curl
```

```
make                                   # build ./doom3
make CC=gcc CXX=g++                    # pick the compiler (Linux: gcc or clang)
make run                               # build if needed, then play (fails if base/pak000.pk4 is missing)
make run ARGS="+set r_fullscreen 0 +map game/mars_city1"
make demo && make demo-data && make run-demo      # id's free demo
./run.sh +set r_mode -1 +set r_customWidth 1920 +set r_customHeight 1080
```

- Defaults are vanilla: `r_mode 3` (640x480) **fullscreen**; on a display without a 640x480 mode
  SDL picks the closest one and the renderer uses that size. Cmd/Alt+Enter toggles fullscreen
  (`r_fullscreen` + `vid_restart`), Cmd+Q quits (macOS), the key left of "1" opens the console.
- The first start detects a quality preset (`framework/Common.cpp:idCommonLocal::SetMachineSpec`,
  `com_machineSpec`): CPU GHz, system RAM, video RAM. This machine qualifies for Ultra (3).
- Maps: `map game/mars_city1` (the start), `game/mc_underground`, `game/alphalabs1` ... `game/hell`.
  Cheats work in single player: `god`, `noclip`, `notarget`, `give all`, `give weapon_shotgun`.
  ESC skips in-game cinematics.
- `timeDemo demo1` benchmarks `demos/demo1.demo` (in pak000): "N frames rendered in S seconds = F fps".
- The game logic runs at 60 Hz; `idSessionLocal::Frame` waits for the next async tic
  (`com_minTics 1`), so the frame rate is capped near 60 (vanilla).
- `base/DoomConfig.cfg` is written on quit. Delete it to get the defaults back.
- Startup prints `Non-portable: path contains uppercase characters: base//Users/...` warnings: that
  is vanilla (`idParser::Directive_include` first tries the include relative to the full OS path of
  the including file; `fs_caseSensitiveOS` warns when the install path has capitals). Harmless.

## Agent tooling

Use this to look at how the original game renders a place, or to measure it.
`screencapture` does not work from the agent sandbox, so always use these tools.
The interface is the same as in the Quake references (`../quake`, `../quake2`, `../quake3`).

### tools/agentshot.py (start here)

```
tools/agentshot.py --map game/mars_city1 --out /tmp/d3/mc1
tools/agentshot.py --map game/alphalabs1 --pos -668 800 96.25 --angles 10 90 0 --weapon shotgun \
    --pause --bench 120 --out /tmp/d3/shot
tools/agentshot.py --map game/mc_underground --width 1280 --height 720 --nohud --nogun --out /tmp/d3/x
tools/agentshot.py --demo demo1 --out /tmp/d3/demo1       # timedemo fps + a capture during the demo
tools/agentshot.py --shareware --map game/demo_mc_underground --weapon shotgun --out /tmp/d3/s
```

`--shareware` runs `./doom3-demo` on `demo/demo00.pk4` (scratch files in `demo/agent/`); everything
else works the same. The demo has the fists, pistol, shotgun, machinegun and flashlight.

The script runs a hidden window (`--show` to see it) with silent sound (SDL's dummy audio driver;
`--sound` for real output), with `fs_savepath` = `base/agent/home` (your DoomConfig.cfg is not read,
nothing is written next to your saves: vanilla defaults, including the detected quality preset;
`--spec 0-3` forces `com_machineSpec`). It loads the map with `map`, ends in-game cinematics as
they start (`agent_skipCinematics 1`; `--cinematics` lets them play), waits until the map is
spawned, the 3D view is drawn and no menu, console or cinematic is up, then:

1. enables god and notarget (`--no-god`, `--no-notarget` to skip)
2. gives the weapon and ammo (`give weapon_<name>`, `give ammo`), then selects it (`agent_weapon <slot>`)
3. runs `setpos`, then any `--cmd` lines
4. waits `--settle` frames (default 150: the weapon raise animation)
5. runs `setpos` again and, with `--pause`, freezes the world 3 frames later (`agent_pause 1`)
6. measures `--bench` frames (default 60), captures the screenshot, and quits

Outputs: `<out>.png` (native engine resolution), `<out>.json` and `<out>.log` (engine output). The
JSON is also printed to stdout. Exit code 0 means success. A run takes about 8-12 s (map loading).

- Weapons: `fists pistol shotgun machinegun chaingun handgrenade plasmagun rocketlauncher bfg
  soulcube chainsaw flashlight`, the slot numbers `0`–`11` (`def_weapon<N>` in `def/player.def`),
  short names (`sg mg cg pg rl`), or the entityDef name (`weapon_shotgun`).
- Other options: `--width/--height` (default 640x480, any size via `r_mode -1`), `--fov` (`g_fov`),
  `--nohud` (`g_showHud 0`), `--nogun` (`ui_showGun 0`), `--skill` (`g_skill`, default 1),
  `--timeout`.
- `--pos` is the player **origin**, at the feet; the eye is origin + 68 z when standing
  (`pm_normalviewheight`; `state.eye` in the JSON is the actual eye position).
- `--angles` is pitch yaw roll in degrees: pitch > 0 looks **down**, yaw 0 = +X, 90 = +Y.
- Find coordinates with `getpos` in the console (or the vanilla cheat `getviewpos`, which prints the
  eye), or read `state.setpos` from a previous run's JSON: it is a ready-to-paste `setpos` line.
  Start points: mars_city1 `-3632 -3416 192.25` yaw 0, mc_underground `3848 -1216 232.25` yaw 180,
  alphalabs1 `-668 800 96.25` yaw 90. A point outside the map shows up as `state.area` -1.
- Captures are the back buffer right before the swap. Doom 3's gamma is hardware gamma
  (`r_gamma`, `r_brightness`, identity by default) and is not applied to captures.
- Some places don't draw the view weapon (mars_city1 is a no-weapons map; at mc_underground's start
  the weapon is hidden too: `idPlayer::hiddenWeapon`); `state.weapon` still names the selected one.

JSON fields:
- `bench.fps`: real frame rate, capped near 60 by the 60 Hz game tic (see above).
  `bench.fps_uncapped`: 1000 / (render_ms + present_ms).
- `bench.render_ms`: `renderSystem->BeginFrame` to the buffer swap (game GUIs, the renderer front
  end, the back end issuing GL commands). `bench.backend_ms`: `renderSystem->EndFrame` to the swap
  (the back end: `tr_backend.cpp`, `draw_arb2.cpp`). `bench.present_ms`: `SDL_GL_SwapWindow`.
- `bench.per_frame_avg` / `per_frame_max`: the renderer's own counters (what `r_showPrimitives`,
  `r_showDynamic`, `r_showCull`, `r_showInteractions`, `r_showDefs`, `r_showUpdates` print:
  `RenderSystem.cpp:R_PerformanceCounters`): `draws`, `triangles`, `shadow_triangles`,
  `draw_vertexes`, `image_mb`, `md5_generated`, `deformed_*`, culls, `create_interactions`,
  `create_shadow_volumes`, `view_entities`, `shadow_entities`, `view_lights`, entity/light updates
  and references, `draw_surfs` of the primary view, `frontend_msec`/`backend_msec`.
- `state`: map, in_game, skill, time (game seconds), in_cinematic, paused, origin, eye, angles,
  `setpos`, velocity, on_ground, health, armor, weapon (script object name), ammo (clip, available),
  weapons_owned (bit mask), god/noclip/notarget, area, entities, menu/console/loading, resolution,
  `view` (origin, forward, fov, viewport, area of the last primary 3D view), g_fov, hud,
  com_machineSpec, r_renderer, GL renderer/vendor/version.
- Demo mode writes `{"timedemo": {demo, frames, seconds, fps}, "screenshot", "log"}`.

### Console commands (sys/sdl/agent.cpp; not in vanilla DOOM 3)

| Command | Effect |
|---|---|
| `setpos x y z [pitch yaw roll]` | Move the local player (origin = feet). Does what `idPlayer::Teleport` does minus the floor snap, the weapon lowering and the telefrag: `SetOrigin`, zero velocity, `SetViewAngles`, `UpdateVisuals`. |
| `getpos` | Print the current position as a `setpos ...` line. |
| `agent_when_ready <cmds>` | Run `<cmds>` once in the game (map spawned, 3D view drawn, no menu, console, loading screen or cinematic) and `agent_settle` (default 10) more frames have passed. |
| `agent_sleep <frames> <cmds>` | Run `<cmds>` after N rendered frames. Quote multiple commands: `agent_sleep 10 "give weapon_shotgun; agent_weapon 2"`. |
| `agent_capture <file.png>` | Write the next finished frame as a PNG at native resolution (`.tga` also works). |
| `agent_bench <frames> <file.json>` | Measure the next N frames and write bench + state JSON (also prints a summary line). |
| `agent_info [file.json]` | Write the state JSON (or print to stdout) and print a `setpos` line. |
| `agent_pause [0\|1]` | Freeze the world: the vanilla cvar `g_stopTime` (`game/Game_local.cpp:idGameLocal::RunFrame` then only thinks for the player; the view and GUIs keep rendering). |
| `agent_weapon <slot>` | Select weapon slot 0-12 (forced `idPlayer::SelectWeapon`, what the `_impulse<N>` key buttons do; there is no `impulse` console command in DOOM 3). |
| `agent_skipcinematic` | End a running in-game cinematic (`idGameLocal::SkipCinematic`, what ESC does). |
| `agent_quit` | Exit immediately: no `DoomConfig.cfg` write. |
| `+set agent_skipCinematics 1` | End in-game cinematics as soon as they start. |
| `+set vid_hidden 1` | Create the window hidden; rendering and capture still work; hardware gamma is not applied. |

The console tokenizer splits unquoted paths at punctuation (`/tmp/my-file` becomes several
tokens): quote file names in cfg files and console lines (`agent_capture "/tmp/x.png"`).

Vanilla commands that are useful here: `god`, `noclip`, `notarget`, `give all|weapons|ammo|health|armor|<entityDef>`,
`map`/`devmap`, `getviewpos`/`setviewpos`, `teleport <entity>`, `g_fov`, `g_showHud 0`,
`ui_showGun 0`, `g_stopTime 1`, `timescale`, `timeDemo demo1`, `screenshot`, `r_showPrimitives 1`,
`r_showTris 1`, `r_showLights 1`, `r_showShadows 1`, `r_useScissor`, `r_skipInteractions`,
`r_renderer arb2|arb|nv20|r200`, `com_showFPS 1`, `listEntities`, `spawn <entityDef>`.

You can also drive the engine by hand:
`./doom3 +set fs_savepath $PWD/base/agent/home +set vid_hidden 1 +set r_fullscreen 0 +map game/alphalabs1 +agent_when_ready "exec agent/x.cfg"`.
Write the cfg into `base/agent/` and end it with `agent_quit`. Set `SDL_AUDIODRIVER=dummy` for
silence (`s_noSound 1` crashes demo playback: a vanilla NULL sample in
`snd_emitter.cpp:idSoundEmitterLocal::StopSound`). Always make sure no `doom3` process is left
running (`pkill -x doom3`).

## Deviations from upstream id source

To see the exact edits, diff against upstream id-Software/DOOM-3 commit a9c49da (`git log` here
starts with the pristine upstream import). Every edited line in id's files carries an `SDL port`
comment.

Build (`DOOM-3/neo/Makefile.sdl`, replaces SCons/Xcode; the file lists are id's
`sys/scons/SConscript.*`):
- the game code is linked into the executable (SCons `gamedll=0`), base game only (no d3xp);
  `Frustum_gcc.cpp` and `optimize_gcc.cpp` built at -O1 on Linux, as SCons did
- `-DUSE_LIBC_MALLOC=1` (SCons `LIBC_MALLOC=1`, its documented default: idHeap's allocator is
  32-bit only), `-DID_ENABLE_CURL=0` (SCons `NOCURL=1`: no pak autodownload), `-DID_OPENAL=0` (as on
  Linux; `openal/stubs.cpp` provides the AL symbols), `-DID_GL_HARDLINK` (GL linked, `qgl_linked.h`),
  `-DID_ENFORCE_KEY=0` (no CD key prompt; normally only demo/dedicated builds; only affects
  internet multiplayer authentication)
- `-std=gnu++98 -fno-strict-aliasing -ffp-contract=off`, `-fpermissive` with g++, `-DNDEBUG`,
  generic SIMD only (`Simd_Generic.cpp`, as id's Linux/x86_64-less builds)
- macOS is built like Linux (no `MACOS_X` define): one code path for both

Platform layer (new files in `DOOM-3/neo/sys/sdl/`; id's `sys/posix/*.cpp` and
`sys/linux/stack.cpp` are used as they are):
- `sys_sdl.cpp`: id's `sys/linux/main.cpp` adapted: base path = the executable's directory
  (`_NSGetExecutablePath` or `/proc/self/exe`), **`fs_savepath` defaults to it too** (configs,
  savegames, screenshots go to `./base`, not `~/.doom3`), `Sys_GetClockTicks` is a monotonic clock
  in CPU clock units (`Sys_ClockTicksPerSecond`: `/proc/cpuinfo`, cpufreq, `hw.cpufrequency`; 3 GHz
  when unknown, e.g. Apple Silicon; it feeds `SetMachineSpec`), `OpenURL` via `SDL_OpenURL`, stdout
  line buffered.
- `sdl_glimp.cpp`: `GLimp_*` over SDL (OpenGL 2.1 compatibility context, 24/8 depth/stencil, the
  same fallbacks as `GLX_Init`), fullscreen as a real mode change, hardware gamma via
  `SDL_SetWindowGammaRamp`, `GLimp_ExtensionPointer` via `SDL_GL_GetProcAddress`, no SMP back end
  (as on Linux), `Sys_GetVideoRam`: `sys_videoRam`, else `GL_NVX_gpu_memory_info`/`GL_ATI_meminfo`,
  else **512 MB** (id's Linux guess fell back to 64 MB, i.e. the low quality preset).
- `sdl_input.cpp`: keyboard by position (US layout, like id's X keycode table), text input as
  SE_CHAR, relative mouse when grabbed (`in_nograb`; fullscreen never releases it, like Linux),
  the key left of "1" is always the console key, Cmd/Alt+Enter, Cmd+Q. No joystick.
- `sdl_snd.cpp`: `idAudioHardware` over SDL audio in the macOS model (callback mixing,
  `idSoundSystemLocal::AsyncMix`, float samples), `com_asyncSound 2` on both platforms
  (`framework/Common.cpp`, was 3 = OSS/ALSA write mixing on Linux).
- `include/AL/al.h`, `alc.h`: point `<AL/*.h>` at OpenAL.framework on macOS (headers only).
- `renderer/qgl.h`: `USE_SDL` includes `<OpenGL/gl.h>` / `<GL/gl.h>`; `renderer/glext.h`: no
  `GLhandleARB` typedef on macOS (the SDK has it).

Agent tooling (debug aids, not original; none of it changes game or renderer behavior):
- `agent.cpp` (commands above), `agent_game.cpp` (setpos/getpos/state, built with the game
  headers), `agent_ref.cpp` (captures, renderer counters, and a forwarding wrapper around the global
  `renderSystem` pointer to time BeginFrame/EndFrame and keep the front end counters that
  `R_PerformanceCounters` clears), `agent_ref.h`.
- `sys_sdl.cpp` calls `Agent_Init` after `common->Init` and `Agent_Frame` after every `common->Frame`;
  `sdl_glimp.cpp` calls the capture hook before every swap and has `vid_hidden`.
- No id file was changed for the tooling.

Engine and game edits (64-bit; each marked `SDL port`):
- Events: `idEventArg::value`, the argument arrays of `idClass::ProcessEventArgs`,
  `idEvent::CopyArgs`, `idEvent::ServiceEvents`, `idInterpreter::CallEvent`/`CallSysEvent` and
  `idClass::ProcessEventArgPtr` are `intptr_t` (were `int`; they carry entity, vector and string
  pointers). The 64-bit build uses id's `!CPU_EASYARGS` dispatch (made for PPC: floats in FP
  registers, which x86_64 and arm64 do too) with `Callbacks.cpp`'s `const int` parameters made
  `const intptr_t`. `idEventArg( long )` added: `NULL` is a `long` on LP64.
- `idClass::operator new/delete`: the size header is `intptr_t` (objects were 4-byte aligned).
- Script VM: `type_entity` and `type_object` are `sizeof( int )` (were `sizeof( int * )`; the
  interpreter pushes entity numbers as `int`); `<RESULT>` temporaries get room for a pointer
  (`idProgram::AllocDef`: `idCompiler::GetExpression` retypes an `OP_INDIRECT` result to
  `type_pointer`).
- `idlib/math/Math.h`: `FLOATSIGNBITSET`, `INTSIGNBITSET`, `FLOAT_IS_*` use `unsigned int` (were
  `unsigned long`), `RSqrt` uses `int`; `Simd_Generic.cpp:DeriveTangents` sign bit as `unsigned int`
  (it wrote 8 bytes over a float); `game/Pvs.cpp` vis words are `int` (were `long`).
- `ui/Window.h:wexpOp_t` operands and `idWindow::EmitOp`/`ParseTerm` are `intptr_t` (GUI
  expressions store `idWinVar` and string pointers); offset casts `(int)(intptr_t)&(( T * )0)->x`.
- `renderer/Cinematic.cpp`: RoQ motion offsets `mcomp[]` are signed `int` (were `unsigned int`),
  `t[]` computed without 32-bit pointer wrap (same as the quake3 port).
- `renderer/tr_font.cpp`: the font file size check uses the 32-bit `fontInfo_t` size (20548).
- Demos/savegames: pointers stored as 32-bit ints are read with `ReadPointerBits` (zero-extends;
  `ReadInt( (int&)ptr )` left the upper half garbage): `RenderWorld_demo.cpp`, `GuiModel.cpp`,
  `snd_world.cpp`.
- `sys/sys_public.h`: `xthreadInfo::threadHandle` is `intptr_t` (pthread_create wrote a 64-bit
  `pthread_t` into an `int`), x86_64/arm64 `CPUSTRING`/`BUILD_STRING`s, `_alloca16` via `intptr_t`.
- `idlib/hashing/MD4.cpp`, `MD5.cpp`: 32-bit words (`UINT4`, the block checksum digests).
- `idlib/Heap.cpp`: `Allocate16`/`Free16` store a full pointer; the (unused with libc malloc)
  page allocator casts through `intptr_t`. `idlib/Heap.h`, `math/Matrix.cpp`, `math/Vector.cpp`,
  `snd_system.cpp`, `snd_world.cpp`: alignment arithmetic through `intptr_t`.
- `idlib/Lib.cpp`: `USE_SDL` is little endian (color packing), `AssertFailed` uses `__builtin_trap`.
- `idlib/containers/VectorSet.h`: `idList<type>::Append` (dependent base class lookup).
- Demo build only (`ID_DEMO_BUILD`): `game/Weapon.cpp` links `WEAPON_NETFIRING` only when the
  weapon script has it (the demo's 1.1 scripts don't; it is only used for multiplayer prediction),
  `framework/FileSystem.cpp:OSPathToRelativePath` casts `strstr` results to `char *` like the
  non-demo code.
- `idlib/precompiled.h` includes `<stdint.h>` (`intptr_t`); `tools/compilers/roqvq/codec.cpp`
  defines the SVID `HUGE` (FLT_MAX) that modern glibc dropped.
- `renderer/Model_lwo.cpp`, `posix_main.cpp` (DLL handles; nothing loads a DLL in this build),
  `sys_local.cpp` (DLL file name): pointer/int casts made explicit.

## Where things are

| Area | Files |
|---|---|
| Main loop, cvars, commands, filesystem (pk4, pure) | `framework/Common.cpp`, `CVarSystem.cpp`, `CmdSystem.cpp`, `FileSystem.cpp` |
| Session: menus, map loading, save/load, demos, timedemo | `framework/Session.cpp`, `Session_menu.cpp` |
| Input to usercmds, key bindings | `framework/UsercmdGen.cpp`, `KeyInput.cpp`, `EventLoop.cpp` |
| Declarations (materials, entityDefs, sounds, skins, FX, particles, PDA) | `framework/DeclManager.cpp`, `Decl*.cpp`, `renderer/Material.cpp` |
| Multiplayer networking | `framework/async/AsyncServer.cpp`, `AsyncClient.cpp`, `MsgChannel.cpp` |
| Renderer front end (views, portals, interactions, shadows) | `renderer/tr_main.cpp`, `RenderWorld*.cpp`, `tr_light.cpp`, `Interaction.cpp`, `tr_stencilshadow.cpp`, `tr_turboshadow.cpp`, `tr_subview.cpp` |
| Renderer back end | `renderer/tr_backend.cpp`, `tr_render.cpp`, `draw_common.cpp`, `draw_arb2.cpp` (ARB2 path), `draw_arb.cpp`, `draw_nv20.cpp`, `draw_r200.cpp`; programs in `base/glprogs/` (pak) |
| Images, models | `renderer/Image_*.cpp`, `Model_md5.cpp`, `Model_lwo.cpp`, `Model_ase.cpp`, `ModelDecal.cpp`, `ModelOverlay.cpp` |
| GUIs | `ui/Window.cpp`, `UserInterface.cpp`, `GuiScript.cpp`, `renderer/GuiModel.cpp` |
| Sound | `sound/snd_system.cpp`, `snd_world.cpp` (mixing, spatialization), `snd_emitter.cpp`, `snd_shader.cpp`, `snd_decoder.cpp` (Ogg) |
| Collision | `cm/CollisionModel_*.cpp` |
| Game: entities, player, weapons | `game/Entity.cpp`, `Player.cpp`, `Weapon.cpp`, `Projectile.cpp`, `Item.cpp`, `Mover.cpp`, `Trigger.cpp`, `Misc.cpp` |
| Game: AI, animation, physics | `game/ai/AI*.cpp`, `game/anim/Anim*.cpp`, `game/physics/Physics_*.cpp`, `game/AF.cpp` |
| Game: script VM, events | `game/script/Script_*.cpp`, `game/gamesys/Event.cpp`, `Class.cpp`; scripts in `base/script/*.script` (pak) |
| Game: cheats and debug commands | `game/gamesys/SysCmds.cpp`, `SysCvar.cpp` |
| Platform (this port) | `sys/sdl/*.cpp`, `sys/posix/*.cpp` |
