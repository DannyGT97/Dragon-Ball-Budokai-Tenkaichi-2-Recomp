"""Runs the game's probe on a scripted scenario and brings back pictures (PNG), so a change can be seen without playing.

    python tools/dx/lab.py --lab <lab folder> --name pause --scenario battle \
        --pad "3000:start,3006:-" --shot 3300:pause --seconds 80

The lab folder is a copy of the programs (bt2-entry-probe.exe and the DLLs next to it) with `data\\<disc>.iso` inside; the run
never touches the player's own folder or settings. Pictures are the game's own scanout (not the port's menus, which the window
draws): the game's screens, the HUD, the pause menu.

  --scenario  battle (a fight starts by itself), episode (the first story episode), title (the title screen, with quick start off)
  --pad       the pad script: FIELD:buttons,...  (IOP fields, 60 a second; '-' releases; see runtime/services/devices/pad_script.h)
  --shot      FIELD:name, a picture at that field of the pad hook (several allowed); written to <out>/<name>.png
  --ram       FIELD:name, main RAM at that field, written to <out>/<name>.bin
  --calls     lists the functions the game calls for the first time (<out>/calls.log): run twice, with and without an action, and
              compare to find the code of that action
  --env       KEY=VALUE: another environment variable of the run (the port's BT2_ switches)
  --skip-intro  taps buttons at the start so the fight's opening cinematic is skipped (the fight is on from about field 1300)
  --stop-on   TEXT: stop the run a few seconds after TEXT shows in run.log (a run need not last longer than what it tests)
  --set       settings of the run: key=value (super_sampling, frame_rate_target 30/60/90/120, hd_textures, widescreen, ...)
  --disc      the disc image (default: the one in <lab>\\data)

The programs of the lab run in their own folder; they are stopped when every picture has been written (or at --seconds).
"""
import argparse
import os
import subprocess
import sys
import time
from pathlib import Path


def ppm_to_png(source, target):
    from PIL import Image
    with open(source, 'rb') as f:
        data = f.read()
    # Binary PPM: P6, width height, maxval, then the bytes.
    parts, at = [], 0
    while len(parts) < 4:
        while data[at:at + 1].isspace():
            at += 1
        if data[at:at + 1] == b'#':
            while data[at:at + 1] != b'\n':
                at += 1
            continue
        start = at
        while not data[at:at + 1].isspace():
            at += 1
        parts.append(data[start:at])
    at += 1
    width, height = int(parts[1]), int(parts[2])
    Image.frombytes('RGB', (width, height), data[at:at + width * height * 3]).save(target)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--lab', type=Path, required=True)
    parser.add_argument('--name', default='run')
    parser.add_argument('--scenario', default='battle', choices=['battle', 'episode', 'title'])
    parser.add_argument('--pad', default='')
    parser.add_argument('--shot', action='append', default=[])
    parser.add_argument('--ram', action='append', default=[])
    parser.add_argument('--calls', action='store_true')
    parser.add_argument('--env', action='append', default=[])
    parser.add_argument('--stop-on', default='')
    parser.add_argument('--skip-intro', action='store_true')
    parser.add_argument('--set', action='append', default=[])
    parser.add_argument('--seconds', type=int, default=90)
    parser.add_argument('--disc', type=Path)
    parser.add_argument('--out', type=Path)
    args = parser.parse_args()

    lab = args.lab.resolve()
    probe = lab / 'bt2-entry-probe.exe'
    disc = args.disc or next(iter(sorted((lab / 'data').glob('*.iso'))), None)
    if not probe.exists() or not disc:
        sys.exit('The lab folder needs bt2-entry-probe.exe and data\\<disc>.iso')
    out = (args.out or lab / 'results' / args.name).resolve()
    out.mkdir(parents=True, exist_ok=True)
    for old in out.glob('*'):
        if old.is_file():
            old.unlink()

    settings = {'super_sampling': '2', 'frame_rate_target': '30', 'hd_textures': '0', 'widescreen': '1', 'fast_loading': '1', 'low_input_lag': '1'}
    for item in args.set:
        key, value = item.split('=', 1)
        settings[key] = value

    env = dict(os.environ)
    for name in ('BT2_START_BATTLE', 'BT2_START_EPISODE', 'BT2_PAD_SCRIPT', 'BT2_QUICK_START', 'BT2_HD_TEXTURES', 'BT2_GAME_PATCHES',
                 'BT2_SIXTY_FPS', 'BT2_FAST_LOADING', 'BT2_LOW_INPUT_LAG', 'BT2_SHOT', 'BT2_RAM_DUMP', 'BT2_PLAYER_SETTINGS', 'BT2_DEBUG_CALLS', 'BT2_CALLS_LOG'):
        env.pop(name, None)
    env.update({'BT2_VIEWER_STATS': '1', 'BT2_VIEWER': '1', 'BT2_GPU_GS': 'on', 'BT2_VIEWER_CLOSE': '1', 'BT2_SUPER_SAMPLING': settings['super_sampling'],
                'BT2_VIEWER_FULLSCREEN': '1'})
    if settings['hd_textures'] == '1':
        env['BT2_HD_TEXTURES'] = str(lab / 'data' / 'textures' / 'SLUS-21441')
    if settings['widescreen'] == '1':
        env['BT2_GAME_PATCHES'] = 'widescreen'
    if int(settings['frame_rate_target']) >= 60:
        env['BT2_SIXTY_FPS'] = '1'
        env['BT2_FRAME_PICTURES'] = str(int(settings['frame_rate_target']) // 30 - 1)
        env['BT2_AUTO_RESOLUTION'] = '1'  # The internal resolution lowers itself when the card cannot keep up, as in the player's game.
    env.setdefault('BT2_PIPELINE_CACHE', str(lab / 'results' / 'pipeline-cache.bin'))  # Compiled pipelines kept between runs, as in the player's game.
    if settings['fast_loading'] == '1':
        env['BT2_FAST_LOADING'] = '1'
    if settings['low_input_lag'] == '1':
        env['BT2_LOW_INPUT_LAG'] = '1'
    if args.scenario == 'battle':
        env['BT2_START_BATTLE'] = '0,1,0'
    elif args.scenario == 'episode':
        env['BT2_START_EPISODE'] = '0,0'
    for item in args.env:
        key, value = item.split('=', 1)
        env[key] = value
    if args.calls:
        env['BT2_DEBUG_CALLS'] = '1'
        env['BT2_CALLS_LOG'] = str(out / 'calls.log')
    SKIP = '700:cross,706:-,740:circle,746:-,780:start,786:-,820:cross,826:-,860:circle,866:-,900:triangle,906:-,960:cross,966:-'
    pad = args.pad
    if args.skip_intro:
        steps = {}
        for text in (SKIP, pad):
            for step in filter(None, text.split(',')):
                steps[int(step.split(':', 1)[0])] = step
        pad = ','.join(steps[k] for k in sorted(steps))
    if env.get('BT2_STRUGGLE_BUTTONS') == '1' and 'BT2_TEXTURE_OVERRIDES' not in env:
        # The prompt art of the struggle (as the game program gives it): a button instead of the stick.
        env['BT2_TEXTURE_OVERRIDES'] = str(Path(__file__).resolve().parents[2] / 'assets' / 'struggle-buttons' / 'playstation')
    if pad:
        env['BT2_PAD_SCRIPT'] = pad
    shots = {}
    for item in args.shot:
        field, name = item.split(':', 1)
        shots[name] = out / (name + '.ppm')
    if shots:
        env['BT2_SHOT'] = ';'.join(f'{item.split(":", 1)[0]}:{shots[item.split(":", 1)[1]]}' for item in args.shot)
    rams = {}
    for item in args.ram:
        field, name = item.split(':', 1)
        rams[name] = out / (name + '.bin')
    if rams:
        env['BT2_RAM_DUMP'] = ';'.join(f'{item.split(":", 1)[0]}:{rams[item.split(":", 1)[1]]}' for item in args.ram)

    log = open(out / 'run.log', 'wb')
    process = subprocess.Popen([str(probe), str(out / 'stop.json'), str(disc)], cwd=lab, env=env, stdout=log, stderr=log)
    wanted = list(shots.values()) + list(rams.values())
    deadline = time.time() + args.seconds
    try:
        while time.time() < deadline and process.poll() is None:
            time.sleep(1)
            if wanted and all(f.exists() and f.stat().st_size > 0 for f in wanted):
                time.sleep(2)  # The file is complete.
                break
            if args.stop_on:
                try:
                    if args.stop_on in (out / 'run.log').read_text(errors='ignore'):
                        time.sleep(6)
                        break
                except OSError:
                    pass
    finally:
        if process.poll() is None:
            process.terminate()  # This lab's own run only.
            try:
                process.wait(10)
            except subprocess.TimeoutExpired:
                process.kill()
        log.close()
    for name, ppm in shots.items():
        if ppm.exists():
            png = out / (name + '.png')
            ppm_to_png(ppm, png)
            ppm.unlink()
            print(png)
        else:
            print('no picture for', name, '(the run ended before that field)')
    for name, path in rams.items():
        print(path if path.exists() else f'no dump for {name}')
    print('log:', out / 'run.log')


if __name__ == '__main__':
    main()
