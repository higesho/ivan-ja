# 美咲ゴシック第2（BDF, Unicode）から EUC-JP の順の 8x8 グリフ表を作る → build/font.bin
# 1 文字 8 バイト（行ごと、上位ビットが左）。区点 (0xA1..0xFE)^2 の 94*94 字。
import os, sys
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
def load_bdf(path):
    g = {}
    cur = None; bits = None; bbx = None
    for line in open(path, encoding='latin1'):
        w = line.split()
        if not w: continue
        if w[0] == 'ENCODING': cur = int(w[1])
        elif w[0] == 'BBX': bbx = list(map(int, w[1:5]))
        elif w[0] == 'BITMAP': bits = []
        elif w[0] == 'ENDCHAR':
            rows = [0] * 8
            bw, bh, bx, by = bbx
            top = 8 - 1 - (by + bh - 1) - 1   # 上端（ascent 7, descent 1）
            for i, b in enumerate(bits):
                y = 7 - (by + 1) - (bh - 1) + i
                v = int(b, 16) >> (len(b) * 4 - 8) if len(b) * 4 >= 8 else int(b, 16) << (8 - len(b) * 4)
                v = (v >> bx) & 0xff
                if 0 <= y < 8: rows[y] = v
            g[cur] = bytes(rows); bits = None
        elif bits is not None: bits.append(w[0])
    return g
g = load_bdf(os.path.join(ROOT, 'work', 'fonts', 'misaki_gothic_2nd.bdf'))
out = bytearray(94 * 94 * 8)
miss = 0
for r in range(94):
    for c in range(94):
        try: ch = bytes([0xa1 + r, 0xa1 + c]).decode('euc_jp')
        except UnicodeDecodeError: continue
        gl = g.get(ord(ch))
        if gl is None: miss += 1; continue
        out[(r * 94 + c) * 8:(r * 94 + c + 1) * 8] = gl
os.makedirs(os.path.join(ROOT, 'build'), exist_ok=True)
open(os.path.join(ROOT, 'build', 'font.bin'), 'wb').write(out)
print('font.bin', len(out), 'missing', miss)
if len(sys.argv) > 1:   # 確かめる: 文字列を表示
    for ch in sys.argv[1]:
        e = ch.encode('euc_jp'); i = ((e[0] - 0xa1) * 94 + e[1] - 0xa1) * 8
        for y in range(8): print(''.join('#' if out[i + y] >> (7 - x) & 1 else '.' for x in range(8)))
        print()
