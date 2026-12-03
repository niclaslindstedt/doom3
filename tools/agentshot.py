#!/usr/bin/env python3.12
"""agentshot.py -- drive vanilla DOOM 3 from scripts: load a map, place the player, pick a
weapon, take a screenshot and collect fps / renderer statistics.
Same interface as the Quake 1, 2 and III tools (../quake, ../quake2, ../quake3: tools/agentshot.py).

Examples
  tools/agentshot.py --map game/mars_city1 --out /tmp/d3/mc1
  tools/agentshot.py --map game/mc_underground --pos 100 200 0 --angles 10 90 0 --weapon shotgun \\
      --pause --bench 120 --out /tmp/d3/shot
  tools/agentshot.py --map game/alphalabs1 --width 1280 --height 720 --nohud --nogun --out /tmp/d3/x
  tools/agentshot.py --demo demo1 --out /tmp/d3/demo1        # timedemo benchmark (demos/demo1.demo)
  tools/agentshot.py --shareware --map game/demo_mc_underground --weapon pistol --out /tmp/d3/s
                                                             # id's free demo (make demo-data)

Headless Linux: run under a virtual X server, e.g. xvfb-run -a tools/agentshot.py ... (Mesa llvmpipe).

Outputs <out>.png (native engine resolution), <out>.json (bench + state), <out>.log
(engine output). Prints the JSON to stdout. Exit status 0 on success.
Positions are the player origin, at the feet (the eye is origin + 68 z when standing:
pm_normalviewheight). Angles are pitch yaw roll in degrees (pitch > 0 looks down, yaw 0 = +x, 90 = +y).
"""

import argparse
import json
import os
import re
import subprocess
import sys
import threading
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ENGINE = os.path.join(ROOT, "doom3")
GAME_DIR = os.path.join(ROOT, "base")
AGENT_DIR = os.path.join(GAME_DIR, "agent")   # cfg scratch files (exec'd as agent/*.cfg)

# name -> (entityDef for "give", weapon slot for "agent_weapon"): def/player.def def_weapon0..12
WEAPONS = {
    "fists": ("weapon_fists", 0),
    "pistol": ("weapon_pistol", 1),
    "shotgun": ("weapon_shotgun", 2),
    "machinegun": ("weapon_machinegun", 3),
    "chaingun": ("weapon_chaingun", 4),
    "handgrenade": ("weapon_handgrenade", 5),
    "plasmagun": ("weapon_plasmagun", 6),
    "rocketlauncher": ("weapon_rocketlauncher", 7),
    "bfg": ("weapon_bfg", 8),
    "soulcube": ("weapon_soulcube", 9),
    "chainsaw": ("weapon_chainsaw", 10),
    "flashlight": ("weapon_flashlight", 11),
}
WEAPON_ALIASES = {"sg": "shotgun", "mg": "machinegun", "cg": "chaingun", "grenade": "handgrenade",
                  "grenades": "handgrenade", "pg": "plasmagun", "plasma": "plasmagun",
                  "rl": "rocketlauncher", "rocket": "rocketlauncher", "bfg9000": "bfg",
                  "cube": "soulcube", "saw": "chainsaw", "light": "flashlight"}


def parse_args():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--map", help="map to load, e.g. game/mars_city1, game/mc_underground, game/alphalabs1")
    p.add_argument("--demo", help="run a timedemo instead (e.g. demo1) and report fps")
    p.add_argument("--shareware", action="store_true",
                   help="use id's free demo: ./doom3-demo and demo/demo00.pk4 (make demo, make demo-data); "
                        "maps game/demo_mars_city1, game/demo_mars_city2, game/demo_mc_underground")
    p.add_argument("--pos", nargs=3, type=float, metavar=("X", "Y", "Z"), help="player origin (feet)")
    p.add_argument("--angles", nargs=3, type=float, metavar=("PITCH", "YAW", "ROLL"), help="view angles")
    p.add_argument("--weapon", help=" ".join(WEAPONS) + " (or the slot number 0-11, or the entityDef name)")
    p.add_argument("--skill", type=int, default=1, help="g_skill 0-3 (default 1, the vanilla default)")
    p.add_argument("--no-god", action="store_true", help="don't enable god mode")
    p.add_argument("--no-notarget", action="store_true", help="don't enable notarget")
    p.add_argument("--cinematics", action="store_true",
                   help="let in-game cinematics play (default: end them when they start, like ESC)")
    p.add_argument("--pause", action="store_true", help="freeze the world before measuring/capturing (g_stopTime)")
    p.add_argument("--nohud", action="store_true", help="hide the HUD (g_showHud 0)")
    p.add_argument("--nogun", action="store_true", help="hide the view weapon (ui_showGun 0)")
    p.add_argument("--fov", type=float, help="g_fov (default 90)")
    p.add_argument("--spec", type=int, choices=range(0, 4),
                   help="com_machineSpec quality preset 0 low .. 3 ultra (default: detected, like a first start)")
    p.add_argument("--settle", type=int, default=150,
                   help="frames to wait after setup (default 150: the weapon switch)")
    p.add_argument("--bench", type=int, default=60, help="frames to measure (default 60)")
    p.add_argument("--width", type=int, default=640)
    p.add_argument("--height", type=int, help="default: width * 3/4")
    p.add_argument("--cmd", action="append", default=[], help="extra console command (repeatable), run after setup")
    p.add_argument("--show", action="store_true", help="show the window (default: hidden)")
    p.add_argument("--sound", action="store_true", help="enable sound/music (default: off)")
    p.add_argument("--timeout", type=float, default=120)
    p.add_argument("--out", required=True, help="output path without extension")
    a = p.parse_args()
    if not a.map and not a.demo:
        p.error("--map or --demo is required")
    if a.angles and not a.pos:
        p.error("--angles requires --pos")
    return a


def weapon_cmds(name):
    if name is None:
        return []
    key = name.lower().replace(" ", "").replace("-", "").replace("_", "")
    if key.startswith("weapon"):
        key = key[len("weapon"):]
    if key.isdigit():
        n = int(key)
        key = next((k for k, v in WEAPONS.items() if v[1] == n), key)
    key = WEAPON_ALIASES.get(key, key)
    if key not in WEAPONS:
        sys.exit(f"unknown weapon {name!r}; choose from {', '.join(WEAPONS)}")
    entity, slot = WEAPONS[key]
    cmds = [] if key == "fists" else [f"give {entity}"]
    return cmds + ["give ammo", f"agent_weapon {slot}"]


def q(path):
    # the console tokenizer splits unquoted paths at punctuation
    return '"' + path + '"'


def write_cfg(name, lines):
    with open(os.path.join(AGENT_DIR, name), "w") as f:
        f.write("\n".join(lines) + "\n")


def run(args):
    global ENGINE, GAME_DIR, AGENT_DIR
    if args.shareware:
        ENGINE = os.path.join(ROOT, "doom3-demo")
        GAME_DIR = os.path.join(ROOT, "demo")
        AGENT_DIR = os.path.join(GAME_DIR, "agent")
    if not os.path.exists(ENGINE):
        subprocess.run(["make", "-s", "-C", ROOT, "demo" if args.shareware else "all"], check=True)
    if args.shareware and not os.path.exists(os.path.join(GAME_DIR, "demo00.pk4")):
        sys.exit("demo/demo00.pk4 missing: run 'make demo-data'")
    if not args.shareware and not os.path.exists(os.path.join(GAME_DIR, "pak000.pk4")):
        sys.exit("base/pak000.pk4 missing: run 'make data'")
    os.makedirs(AGENT_DIR, exist_ok=True)
    out = os.path.abspath(args.out)
    os.makedirs(os.path.dirname(out), exist_ok=True)
    png, js, log = out + ".png", out + ".json", out + ".log"
    for f in (png, js):
        if os.path.exists(f):
            os.remove(f)
    tag = f"{os.getpid()}"
    height = args.height or args.width * 3 // 4

    # fs_savepath: a scratch dir, so your DoomConfig.cfg is neither read (vanilla defaults)
    # nor written, and savegames/screenshots don't land in base/
    home = os.path.join(AGENT_DIR, "home")
    os.makedirs(home, exist_ok=True)
    cmdline = [ENGINE, "+set", "fs_savepath", home, "+set", "in_tty", "0",
               "+set", "r_fullscreen", "0", "+set", "r_mode", "-1",
               "+set", "r_customWidth", str(args.width), "+set", "r_customHeight", str(height),
               "+set", "r_swapInterval", "0", "+set", "g_skill", str(args.skill)]
    if args.spec is not None:
        cmdline += ["+set", "com_machineSpec", str(args.spec)]
    if not args.show:
        cmdline += ["+set", "vid_hidden", "1"]
    if not args.cinematics:
        cmdline += ["+set", "agent_skipCinematics", "1"]

    if args.demo:
        # timedemo: the engine prints "N frames rendered in S seconds = F fps"; capture a frame on the way
        write_cfg(f"d{tag}.cfg", [f"agent_capture {q(png)}"])
        cmdline += ["+timeDemo", args.demo, "+agent_sleep", "200", f"exec agent/d{tag}.cfg"]
    else:
        setup = []
        if not args.no_god:
            setup.append("god")
        if not args.no_notarget:
            setup.append("notarget")
        setup += weapon_cmds(args.weapon)
        if args.fov:
            setup.append(f"g_fov {args.fov}")
        if args.nohud:
            setup.append("g_showHud 0")
        if args.nogun:
            setup.append("ui_showGun 0")
        setpos = ""
        if args.pos:
            ang = " ".join(str(v) for v in args.angles) if args.angles else ""
            setpos = f"setpos {' '.join(str(v) for v in args.pos)} {ang}".strip()
        if setpos:
            setup.append(setpos)
        setup += args.cmd
        setup.append(f"agent_sleep {args.settle} exec agent/b{tag}.cfg")
        write_cfg(f"a{tag}.cfg", setup)

        # re-apply the position right before freezing, so falling/sliding doesn't move it
        p2 = []
        if setpos:
            p2.append(setpos)
        if args.pause:
            p2.append(f"agent_sleep 3 exec agent/p{tag}.cfg")
            write_cfg(f"p{tag}.cfg", ["agent_pause 1", f"agent_sleep 5 exec agent/c{tag}.cfg"])
        else:
            p2.append(f"agent_sleep 5 exec agent/c{tag}.cfg")
        write_cfg(f"b{tag}.cfg", p2)

        write_cfg(f"c{tag}.cfg", [
            f"agent_bench {args.bench} {q(js)}",
            f"agent_sleep {args.bench + 2} exec agent/e{tag}.cfg",
        ])
        write_cfg(f"e{tag}.cfg", [f"agent_capture {q(png)}", "agent_sleep 3 agent_quit"])

        cmdline += ["+map", args.map, "+agent_when_ready", f"exec agent/a{tag}.cfg"]

    start = time.time()
    demo_re = re.compile(r"(\d+) frames rendered in ([\d.]+) seconds = ([\d.]+) fps")
    demo_result = None
    lines = []

    def reader(stream):
        for line in stream:
            lines.append(line)

    env = os.environ.copy()
    if sys.platform.startswith("linux") and not (env.get("DISPLAY") or env.get("WAYLAND_DISPLAY")):
        sys.exit("no display for OpenGL: run under xvfb-run -a")
    if not args.sound:
        # silence through SDL's dummy driver; the sound system still runs (s_noSound 1 would
        # crash demo playback: idSoundEmitterLocal::StopSound on a NULL sample, a vanilla bug)
        env["SDL_AUDIODRIVER"] = "dummy"

    with open(log, "w") as logf:
        proc = subprocess.Popen(cmdline, cwd=ROOT, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                stdin=subprocess.DEVNULL, text=True, errors="replace")
        t = threading.Thread(target=reader, args=(proc.stdout,), daemon=True)
        t.start()
        try:
            while proc.poll() is None:
                if args.demo:
                    m = demo_re.search("".join(lines[-5:]))
                    if m:
                        demo_result = {"frames": int(m.group(1)), "seconds": float(m.group(2)),
                                       "fps": float(m.group(3))}
                        time.sleep(0.5)     # let a pending capture finish
                        break
                # the engine drops to the console/menu on these and would just sit there
                fatal = next((l.strip() for l in lines[-30:]
                              if l.startswith(("ERROR:", "FATAL ERROR", "Sys_Error:", "signal caught",
                                               "double fault", "Unknown command 'agent_"))), None)
                if fatal:
                    print(f"engine error: {fatal}; see {log}", file=sys.stderr)
                    break
                if time.time() - start > args.timeout:
                    print(f"timeout after {args.timeout}s; see {log}", file=sys.stderr)
                    break
                time.sleep(0.05)
        finally:
            if proc.poll() is None:
                proc.kill()
            proc.wait()
            t.join(timeout=2)
            logf.write("".join(lines))

    for f in os.listdir(AGENT_DIR):
        if tag in f:
            os.remove(os.path.join(AGENT_DIR, f))

    if args.demo:
        if demo_result is None:
            return 1
        result = {"timedemo": dict(demo=args.demo, **demo_result),
                  "screenshot": png if os.path.exists(png) else None, "log": log}
        with open(js, "w") as f:
            json.dump(result, f, indent=2)
        print(json.dumps(result, indent=2))
        return 0

    if not os.path.exists(js):
        print(f"no stats written; see {log}", file=sys.stderr)
        return 1
    with open(js) as f:
        result = json.load(f)
    result["screenshot"] = png if os.path.exists(png) else None
    result["log"] = log
    with open(js, "w") as f:
        json.dump(result, f, indent=2)
    print(json.dumps(result, indent=2))
    return 0 if result["screenshot"] else 1


if __name__ == "__main__":
    sys.exit(run(parse_args()))
