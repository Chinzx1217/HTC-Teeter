"""assets/ (from extract.py) -> engine/levels_data.h and assets/teeter.pak (the 1280x720 pictures, premultiplied alpha).

pak: 'TTPK' count, then per picture: name[24] w h channels packed_size offset; the pixels are row-delta coded and deflated."""
import json, os, re, struct, subprocess, sys, zlib
from PIL import Image, ImageChops
SRC = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
A = os.path.join(SRC, 'assets')


def nine():
    d = open(os.path.join(A, 'hd', 'teeter_bar_shadow.9.png'), 'rb').read()
    p = 8
    while p < len(d):
        n, t = struct.unpack_from('>I4s', d, p)
        if t == b'npTc':
            c = d[p + 8:p + 8 + n]
            nx, ny = c[1], c[2]
            return struct.unpack_from('>%di' % (nx + ny), c, 32)
        p += 12 + n


def header():
    lv = json.load(open(os.path.join(A, 'levels.json')))
    res = open(sys.argv[1], encoding='utf-8').read() if len(sys.argv) > 1 else None
    o = ['/* made by tools/pack.py from HTC\'s packages: 1.00 (800x480) and 1.1.222 (1280x720) */']
    # corner points of the facet board: array/a .. array/k of resources.arsc
    aapt = r'E:\Android Studio SDK\build-tools\36.0.0\aapt.exe'
    apk = os.path.join(os.path.dirname(SRC), 'original (HTC, private)', 'apk')
    for b, f, dens in (('wvga', 'ia_b.apk', 'hdpi'), ('hd', 'gh.apk', 'xhdpi')):
        t = subprocess.run([aapt, 'dump', '--values', 'resources', os.path.join(apk, f)], capture_output=True).stdout.decode('utf-8', 'replace')
        pts, cfg, key = {}, '', ''
        for l in t.splitlines():
            m = re.match(r'\s+config (\S+):', l)
            if m: cfg = m[1]
            m = re.match(r'\s+resource 0x\w+ \S+?:(\w+/\w+):', l)
            if m: key = m[1]
            m = re.search(r'#\d.* or (-?\d+)', l)
            if m and key.startswith('array/') and cfg.startswith(dens): pts.setdefault(key[6:], []).append(int(m[1]))
        assert sorted(pts) == list('abcdefghijk') and all(len(v) == 3 for v in pts.values()), pts
        o.append('static const int %s_facet[11][3]={%s};' % (b, ','.join('{%d,%d,%d}' % tuple(pts[k]) for k in sorted(pts))))
        walls, holes, rows = [], [], []
        for L in lv[b]:
            rows.append('{{%d,%d},{%d,%d},%d,%d,%d,%d,%d}' % (*L['begin'], *L['end'], len(walls), len(L['walls']), len(holes), len(L['holes']), L['facet']))
            walls += L['walls']; holes += L['holes']
        o.append('static const TtRect %s_walls[]={%s};' % (b, ','.join('{%d,%d,%d,%d}' % tuple(w) for w in walls)))
        o.append('static const TtPoint %s_holes[]={%s};' % (b, ','.join('{%d,%d}' % tuple(h) for h in holes)))
        o.append('static const TtLevel %s_levels[32]={%s};' % (b, ',\n'.join(rows)))
    open(os.path.join(SRC, 'engine', 'levels_data.h'), 'w', newline='\n').write('\n'.join(o) + '\n')


def grid(frames, cols):
    w, h = frames[0].size
    im = Image.new('RGBA', (w * cols, h * ((len(frames) + cols - 1) // cols)))
    for i, f in enumerate(frames): im.paste(f, (i % cols * w, i // cols * h))
    return im


def main():
    os.makedirs(os.path.join(SRC, 'engine'), exist_ok=True)
    header()
    hd = lambda n: Image.open(os.path.join(A, 'hd', n + '.png'))
    strip = hd('end_anim').convert('RGBA')
    pics = {'maze': hd('maze'), 'facet': hd('facet'), 'cover': hd('splash_bg'), 'ball': hd('ball'), 'end': hd('end'), 'hole': hd('hole'),
            'shadow': hd('teeter_bar_shadow.9'),
            'endanim': grid([strip.crop((i * 100, 0, i * 100 + 100, 100)) for i in range(32)], 8),
            'holeanim': grid([hd('hole_anim_%03d' % i).convert('RGBA') for i in range(1, 21)], 5)}
    for i in range(1, 61): pics['s%02d' % i] = hd('splash_%04d' % i).convert('RGBA')
    print('shadow stretch', nine(), {k: v.size for k, v in pics.items() if k in ('endanim', 'holeanim', 's01', 's30', 's60')})
    body, head = b'', b''
    base = 8 + 44 * len(pics)
    for n, im in pics.items():
        if im.mode != 'RGB':
            im = im.convert('RGBA')
            r, g, b, a = im.split()
            im = Image.merge('RGBA', [ImageChops.multiply(c, a) for c in (r, g, b)] + [a])
        w, h = im.size
        ch = len(im.getbands())
        raw = im.tobytes()
        out = bytearray(raw)
        row = w * ch
        for y in range(h):   # each byte minus the byte of the pixel to the left
            r = raw[y * row:(y + 1) * row]
            out[y * row + ch:(y + 1) * row] = bytes((x - p) & 255 for x, p in zip(r[ch:], r))
        z = zlib.compress(bytes(out), 9)
        head += struct.pack('<24s5I', n.encode(), w, h, ch, len(z), base + len(body))
        body += z
    open(os.path.join(A, 'teeter.pak'), 'wb').write(struct.pack('<4sI', b'TTPK', len(pics)) + head + body)
    print('teeter.pak', base + len(body))


main()
