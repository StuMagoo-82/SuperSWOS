#!/usr/bin/env python3
"""make_icon.py -- SuperSWOS's icon (SWOS.ico): a pitch player of its own, drawn here pixel by pixel.
    python3 packaging/superswos/icon/make_icon.py <out.ico> [preview.png]"""
import sys
from PIL import Image, ImageDraw
P = {'H': (214, 104, 40), 'S': (236, 172, 120), 'E': (30, 20, 20), 'C': (245, 232, 205), 'G': (214, 164, 52),
     'D': (20, 104, 52), 'B': (232, 180, 60), 'W': (250, 250, 250), 'x': (44, 44, 50)}
PLAYER = '''
.....HHH......
....HHHHH.....
....HSSSH.....
....SESES.....
.....SSS......
...DCCGCCD....
..DDCCGCCDD...
..S.CCGCC.S...
....DDDDD.....
....DD.DDS....
....SS..CC....
....CC...BB...
....BB...WWW..
........WWWxW.
........WxWWW.
........WWWxW.
.........WWW..'''.strip('\n').split('\n')

def icon(n):
    """Drawn for its size: every pixel of the player a whole number of the icon's."""
    rows = PLAYER if n not in (40, 32, 16) else [l for i, l in enumerate(PLAYER) if i not in (1, 4, 9)]   # (a shorter one)
    k = max(1, int(n * .88 / len(rows) if rows is not PLAYER else n * .81 / len(rows)))
    K = 8
    o = Image.new('RGBA', (n * K, n * K)); d = ImageDraw.Draw(o)
    rim = max(1, round(n * .045)); r = n * K * .17
    d.rounded_rectangle((0, 0, n * K - 1, n * K - 1), r, fill=(200, 150, 48, 255))
    d.rounded_rectangle((rim * K, rim * K, (n - rim) * K - 1, (n - rim) * K - 1), r * .78, fill=(16, 16, 19, 255))
    o = o.resize((n, n), Image.LANCZOS)
    xs = [x for l in rows for x, c in enumerate(l) if c in P]
    w, h = max(xs) - min(xs) + 1, len(rows)
    x0, y0 = (n - w * k) // 2 - min(xs) * k, (n - h * k) // 2
    for y, l in enumerate(rows):
        for x, c in enumerate(l):
            if c in P:
                o.paste(P[c] + (255,), (x0 + x * k, y0 + y * k, x0 + x * k + k, y0 + y * k + k))
    return o

SIZES = (256, 128, 96, 64, 48, 40, 32, 24, 20, 16)
if __name__ == '__main__':
    ims = [icon(n) for n in SIZES]
    ims[0].save(sys.argv[1], sizes=[(n, n) for n in SIZES], append_images=ims[1:])
    if len(sys.argv) > 2:
        c = Image.new('RGB', (900, 300), (58, 62, 74)); x = 10
        for i in ims: c.paste(i, (x, 20), i); x += i.width + 14
        c.save(sys.argv[2])
