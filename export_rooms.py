"""Write the collision around walk-in rooms for test_ceilings.exe.   python export_rooms.py <file> [place ...]

With --installed, the rooms come from the installed Mod Loader folder, and otherwise from walk-in-rooms/out. Every place in `out` is
written when none is given. The file has the following parts for each place, with numbers in little endian:
    its name (32 bytes), the space of the room (7 floats, see Place.space), the number of models
    for each model: its name (24 bytes), 1 for a building or 4 for an object, the matrix of the game (16 floats), the bounds (min, max, centre, radius: 10 floats), the number of
    spheres, boxes, points and triangles, and then these, as in a collision file (20, 28, 6 and 8 bytes each)"""
import glob
import json
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'walk-in-rooms', 'kit'))
import numpy as np

import assets
import col
import doors
import scene

OUT = os.path.join(HERE, '..', 'walk-in-rooms', 'out')
INSTALLED = assets.GAME + 'modloader/App Recipes Walk-in Rooms/'
RADIUS = 45
OBJECTS = {line.split(',')[0].strip().lower() for path in [assets.GAME + 'data/object.dat'] + glob.glob(assets.GAME + 'modloader/**/object.dat', recursive=True)
           for line in open(path, encoding='latin1') if ',' in line and line[0] not in ';*'} | {name.lower() for name in doors.NAMES.values()}


def model_bytes(name, position, rows, c):
    v, index = np.unique(np.round(np.asarray(c.v) * 128).astype(int), axis=0, return_inverse=True) if len(c.v) else (np.zeros((0, 3), int), np.zeros(0, int))
    t = index.reshape(-1)[c.t] if len(c.t) else np.zeros((0, 3), int)
    faces = np.zeros(len(t), np.dtype([('t', '<u2', 3), ('m', 'u1'), ('l', 'u1')]))
    faces['t'], faces['m'] = t, c.mat
    points = [v / 128] + [np.array([b[:3], b[3:6]]) for b in c.boxes] + [np.array([np.subtract(s[:3], s[3]), np.add(s[:3], s[3])]) for s in c.spheres]
    points = np.vstack(points)
    low, high = points.min(0), points.max(0)
    matrix = np.zeros((4, 4), '<f4')
    matrix[:3, :3], matrix[3, :3] = rows, position
    return (name.encode()[:23].ljust(24, b'\0') + struct.pack('<I', 4 if name.lower() in OBJECTS else 1) + matrix.tobytes() + struct.pack('<10f', *low, *high, *(low + high) / 2, np.linalg.norm(high - low) / 2)
            + struct.pack('<4I', len(c.spheres), len(c.boxes), len(v), len(t)) + b''.join(struct.pack('<4f4B', *s) for s in c.spheres)
            + b''.join(struct.pack('<6f4B', *b) for b in c.boxes) + v.astype('<i2').tobytes() + faces.tobytes())


def placed(lines):
    for line in lines:
        q = [x.strip() for x in line.split(',')]
        yield int(q[0]), q[1].lower(), np.array(q[3:6], float), assets.matrix([float(x) for x in q[6:10]])


def swaps(data):
    """The models that Open San Andreas puts in the place of others on the map: (old number, name of the new model, position)."""
    names = {int(line.split(',')[0]): line.split(',')[1].strip().lower() for line in data['ide']}
    names.update({number: doors.NAMES[style] for style, number in doors.NUMBERS.items() if style in doors.NAMES})
    for line in data['enex']:
        if line.startswith('Swap='):
            old, new, *position = line[5:].split(',')
            yield int(old), names[int(new)], np.array(position, float)


def installed_files():
    """The collision and the placements in the installed folder."""
    found = {}
    for path in glob.glob(INSTALLED + 'models/**/*.col', recursive=True):
        found.update(col.read(open(path, 'rb').read()))
    lines = open(INSTALLED + 'data/maps/ar_rooms.ipl', encoding='latin1').read().split('inst\n')[1].split('\nend')[0].splitlines()
    return found, lines


def place_bytes(name, installed):
    data = json.load(open('%s/%s/place.json' % (OUT, name)))
    space = data['space']
    x, y = space[:2]
    if installed:
        own, lines = installed_files()
        door_models = {}
    else:
        own = {}
        for path in glob.glob('%s/%s/*.col' % (OUT, name)):
            own.update(col.read(open(path, 'rb').read()))
        door_models, lines = installed_files()[0], data['ipl']
    models, swapped = [], [] if installed else list(swaps(data))
    for t in scene.around(x, y, RADIUS):
        name_now = next((new for old, new, at in swapped if old == t.number and np.linalg.norm(at - t.position) < 1), t.name.lower())
        c = own.get(name_now) or door_models.get(name_now) or t.collision
        if c is not None and (len(c.t) or c.boxes or c.spheres):
            models.append(model_bytes(name_now, t.position, t.rows, c))
    for number, model, position, rows in placed(lines):
        c = own.get(model) or door_models.get(model) or col.find(model)
        if c is not None and (len(c.t) or c.boxes or c.spheres) and np.hypot(position[0] - x, position[1] - y) < RADIUS:
            models.append(model_bytes(model, position, rows, c))
    return name.encode()[:31].ljust(32, b'\0') + struct.pack('<7fI', *space, len(models)) + b''.join(models)


if __name__ == '__main__':
    arguments = [a for a in sys.argv[1:] if a != '--installed']
    names = arguments[1:] or sorted(os.path.basename(os.path.dirname(p)) for p in glob.glob(OUT + '/*/place.json'))
    with open(arguments[0], 'wb') as f:
        for name in names:
            try:
                f.write(place_bytes(name, '--installed' in sys.argv))
            except (OSError, ValueError, KeyError) as problem:
                print('%s is left out: %r' % (name, problem))
