"""Unpack HTC's two Teeter packages (data only, nothing is run) into source/assets.

usage: python -I extract.py
v100 = 1.00 (signed by HTC, 800x480), v110 = 1.1.222 (HTC One X, 1280x720).
Writes: assets/<board>/*.png, assets/snd/*, engine/levels_data.h, assets/strings.json
"""
import io, json, os, re, shutil, struct, subprocess, sys, zipfile
from PIL import Image
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
APK = os.path.join(ROOT, 'original (HTC, private)', 'apk')
OUT = os.path.join(ROOT, 'source', 'assets')
AAPT = r'E:\Android Studio SDK\build-tools\36.0.0\aapt.exe'
PK = {'wvga': 'ia_b.apk', 'hd': 'gh.apk'}
DR = {'wvga': 'res/drawable-hdpi/', 'hd': 'res/drawable-xhdpi/'}
XM = {'wvga': 'res/xml-hdpi/', 'hd': 'res/xml-xhdpi/'}


def htc_jpeg(data):
    """HTC's JPEG with a GIF alpha mask in its APP1 segments."""
    im = Image.open(io.BytesIO(data)).convert('RGB')
    pos, parts, total = 2, [], None
    while pos + 4 <= len(data) and data[pos] == 0xFF:
        m, n = data[pos + 1], struct.unpack_from('>H', data, pos + 2)[0]
        seg = data[pos + 4:pos + 2 + n]
        if m == 0xDA:
            break
        if m == 0xE1 and seg[:3] == b'GIF':
            if total is None:
                total = struct.unpack_from('<I', seg, 3)[0]
                parts.append(seg[7:])
            else:
                parts.append(seg[3:])
        pos += 2 + n
    if total is None:
        return im
    im.putalpha(Image.open(io.BytesIO(b''.join(parts)[:total])).convert('L'))
    return im


def picture(z, names, stem):
    for n in names:
        b = os.path.basename(n)
        if b.split('.')[0] == stem and not b.endswith('.9.png'):
            d = z.read(n)
            return htc_jpeg(d) if b.endswith('.jpg') else Image.open(io.BytesIO(d)).convert('RGBA')
    return None


def xmltree(apk, name):
    """[(depth, element, {attr: value})]"""
    t = subprocess.run([AAPT, 'dump', 'xmltree', apk, name], capture_output=True, text=True, check=True).stdout
    out = []
    for line in t.splitlines():
        m = re.match(r'( *)E: (\S+)', line)
        if m:
            out.append((len(m[1]), m[2], {}))
        m = re.match(r' *A: ([\w:]+)(?:\(\w+\))?=(?:\(type 0x(\w+)\)0x(\w+)|"([^"]*)")', line)
        if m:
            v = m[4]
            if m[2]:
                n = int(m[3], 16)
                v = struct.unpack('<f', struct.pack('<I', n))[0] if m[2] == '4' else n - (1 << 32) if n >> 31 else n
            out[-1][2][m[1]] = v
    return out


def level(apk, name):
    r = dict(begin=None, end=None, walls=[], holes=[], facet=0)
    for _d, e, a in xmltree(apk, name):
        a = {k: int(v) if not isinstance(v, float) else v for k, v in a.items()} if e != 'level' else a
        if e in ('begin', 'end'):
            r[e] = (a['x'], a['y'])
        elif e == 'wall':
            r['walls'].append((a['left'], a['top'], a['right'], a['bottom']))
        elif e == 'hole':
            r['holes'].append((a['x'], a['y']))
        elif e == 'background':
            r['facet'] = int(list(a.values())[0] == 0)
        elif e in ('walls', 'holes'):
            r['n' + e] = a['count']
    assert len(r['walls']) == r.get('nwalls', 0) and len(r['holes']) == r.get('nholes', 0), name
    return r


def main():
    data = {}
    for board, pk in PK.items():
        apk = os.path.join(APK, pk)
        z = zipfile.ZipFile(apk)
        d = os.path.join(OUT, board)
        os.makedirs(d, exist_ok=True)
        names = [n for n in z.namelist() if n.startswith(DR[board])]
        print(board, 'other pictures:', [os.path.basename(n) for n in names if not re.search('splash_|hole_anim', n)])
        for stem in ['ball', 'end', 'end_anim', 'facet', 'hole', 'maze', 'splash_bg', 'shadow', 'icon', 'icon_launcher_teeter', 'wall'] + \
                ['hole_anim_%03d' % i for i in range(1, 21)] + ['splash_%04d' % i for i in range(1, 61)] + ['splash__hvga_bg'] + ['splash_hvga_%04d' % i for i in range(1, 61)]:
            im = picture(z, names, stem)
            if im is None:
                if 'anim_0' not in stem and 'splash_0' not in stem and 'hvga_0' not in stem: print('  no', stem)
                continue
            im.save(os.path.join(d, stem + '.png'))
            if 'anim_0' not in stem and 'splash_0' not in stem and 'hvga_0' not in stem: print('  ', stem, im.size, im.mode)
        for n in names:
            if n.endswith('.9.png'):
                open(os.path.join(d, os.path.basename(n)), 'wb').write(z.read(n))
        data[board] = [level(apk, XM[board] + 'level%03d.xml' % i) for i in range(1, 33)]
        s = os.path.join(OUT, 'snd')
        os.makedirs(s, exist_ok=True)
        for n in ('hole', 'level_complete', 'game_complete'):
            b = z.read('res/raw/%s.ogg' % n)
            p = os.path.join(s, n + '.ogg')
            if os.path.exists(p):
                print('  sound', n, 'same in both' if open(p, 'rb').read() == b else 'DIFFERENT')
            else:
                open(p, 'wb').write(b)
    json.dump(data, open(os.path.join(OUT, 'levels.json'), 'w'))
    for i, (a, b) in enumerate(zip(data['wvga'], data['hd'])):
        same = (len(a['walls']), len(a['holes']), a['facet']) == (len(b['walls']), len(b['holes']), b['facet'])
        dev = max([abs(x * 1.6 - y) for k in ('walls', 'holes') for p, q in zip(sorted(a[k]), sorted(b[k])) for x, y in zip(p, q)] or [0])
        if not same or dev > 8:
            print('level', i + 1, 'counts same' if same else 'COUNTS DIFFER', len(a['walls']), len(b['walls']), len(a['holes']), len(b['holes']), a['facet'], b['facet'], 'max dev %.0f' % dev)


main()
