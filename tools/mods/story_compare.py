"""Compare the fighters each story part's battle loads (the 'Fight:' lines of the kept logs) between two sweep folders.
    python work/adv/story_compare.py <dx folder> <mod folder>
"""
import glob, os, re, sys


def fights(folder):
    out = {}
    for path in glob.glob(f'work/adv/{folder}/e*.log'):
        key = re.match(r'e(\d+)-p(\d+)', os.path.basename(path)).groups()
        key = (int(key[0]), int(key[1]))
        out[key] = [re.sub(r' \(pack entry \d+\)', '', line.split('Fight: ')[1].strip()) for line in open(path, encoding='utf-8', errors='replace') if 'Fight: side' in line]
    return out


a, b = fights(sys.argv[1]), fights(sys.argv[2])
same = 0
for key in sorted(a):
    if a[key] == b.get(key):
        same += 1
    else:
        print(key, '\n  DX :', a[key][:6], '\n  mod:', b.get(key, [])[:6])
print('parts compared', len(a), 'same', same)
