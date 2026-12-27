"""App icons from HTC's own launcher icon (the steel ball, 96 and 72 px). Android gets it as it is; iOS and the round
Android masks need a filled square, so there the ball lies on HTC's own board picture. usage: icons.py <android res> <ios folder>"""
import os, sys
from PIL import Image, ImageFilter
SRC = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
A = os.path.join(SRC, 'assets')
big = Image.open(os.path.join(A, 'hd', 'icon_launcher_teeter.png')).convert('RGBA')
mid = Image.open(os.path.join(A, 'wvga', 'icon.png')).convert('RGBA')
metal = Image.open(os.path.join(A, 'hd', 'maze.png')).convert('RGB').crop((180, 0, 900, 720))
body = big.crop(big.getbbox())


def scaled(im, w, h):
    """premultiplied, so that the edge stays clean"""
    r, g, b, a = im.split()
    from PIL import ImageChops
    p = Image.merge('RGBA', [ImageChops.multiply(c, a) for c in (r, g, b)] + [a]).resize((w, h), Image.LANCZOS)
    out = Image.new('RGBA', (w, h))
    out.putdata([(min(255, r * 255 // a), min(255, g * 255 // a), min(255, b * 255 // a), a) if a else (0, 0, 0, 0) for r, g, b, a in p.getdata()])
    return out


def ball(size, part):
    k = size * part / max(body.size)
    return scaled(body, max(1, round(body.width * k)), max(1, round(body.height * k)))


def square(size, part=.74):
    im = metal.resize((size, size), Image.LANCZOS).convert('RGBA')
    b = ball(size, part)
    x, y = (size - b.width) // 2, (size - b.height) // 2
    sh = Image.new('L', (size, size), 0)
    sh.paste(b.getchannel('A').point(lambda v: v * 6 // 10), (x + round(size * .05), y + round(size * .06)))
    im.paste((0, 0, 0, 255), (0, 0), sh.filter(ImageFilter.GaussianBlur(size * .04)))
    im.alpha_composite(b, (x, y))
    return im.convert('RGB')


def main(res, ios):
    for d, n in (('mdpi', 48), ('hdpi', 72), ('xhdpi', 96), ('xxhdpi', 144), ('xxxhdpi', 192)):
        p = os.path.join(res, 'mipmap-' + d)
        os.makedirs(p, exist_ok=True)
        (mid if n == 72 else big if n == 96 else scaled(big, n, n)).save(os.path.join(p, 'icon.png'), optimize=True)
    p = os.path.join(res, 'drawable-nodpi')
    os.makedirs(p, exist_ok=True)
    metal.resize((432, 432), Image.LANCZOS).save(os.path.join(p, 'icon_back.png'), optimize=True)
    f = Image.new('RGBA', (432, 432))
    b = ball(432, .5)
    f.alpha_composite(b, ((432 - b.width) // 2, (432 - b.height) // 2))
    f.save(os.path.join(p, 'icon_ball.png'), optimize=True)
    p = os.path.join(res, 'mipmap-anydpi-v26')
    os.makedirs(p, exist_ok=True)
    open(os.path.join(p, 'icon.xml'), 'w', newline='\n').write('<?xml version="1.0" encoding="utf-8"?>\n<adaptive-icon xmlns:android="http://schemas.android.com/apk/res/android">\n'
        '  <background android:drawable="@drawable/icon_back"/>\n  <foreground android:drawable="@drawable/icon_ball"/>\n</adaptive-icon>\n')
    os.makedirs(ios, exist_ok=True)
    for name, n in (('Icon', 57), ('Icon@2x', 114), ('Icon-72', 72), ('Icon-72@2x', 144), ('Icon-60@2x', 120), ('Icon-60@3x', 180), ('Icon-76', 76), ('Icon-76@2x', 152),
                    ('Icon-83.5@2x', 167), ('Icon-Small', 29), ('Icon-Small@2x', 58), ('Icon-Small@3x', 87), ('Icon-Small-40', 40), ('Icon-Small-40@2x', 80),
                    ('Icon-Small-40@3x', 120), ('Icon-Small-50', 50), ('Icon-Small-50@2x', 100)):
        square(n).save(os.path.join(ios, name + '.png'), optimize=True)


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
