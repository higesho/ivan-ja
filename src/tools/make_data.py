# 訳表 build/text.bin を作る（src/text.c の形式）。入力は work/data/*.json（{英: 日}）
import json, os, struct, sys
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
DATA = os.path.join(ROOT, 'work', 'data')
FIX = {'—': '―', '～': '〜', '－': '−', '∥': '‖', '￠': '¢', '￡': '£', '￢': '¬'}
def euc(s):
    s = ''.join(FIX.get(c, c) for c in s)
    out = bytearray()
    for ch in s:
        try: out += ch.encode('euc_jp')
        except UnicodeEncodeError:
            out += '？'.encode('euc_jp'); print('no EUC:', repr(ch), file=sys.stderr)
    return bytes(out)
def load(name):
    p = os.path.join(DATA, name + '.json')
    return json.load(open(p, encoding='utf-8')) if os.path.exists(p) else {}
def tmpl_key(k):
    # 文字どおりの部分が長い型を先に試す
    import re
    lit = re.sub(r'\{\d\}', '', k.lstrip('?!'))
    return (-len(lit), k)
secs = [load('disp'), load('fmt'), load('tmpl'), load('names'), load('words'), load('np')]
tm = secs[2]
secs[2] = dict(sorted(tm.items(), key=lambda kv: tmpl_key(kv[0])))
pool = bytearray(); offs = {}
def put(b):
    if b in offs: return offs[b]
    o = len(pool); pool.extend(b + b'\0'); offs[b] = o; return o
hdr_size = 8 + 8 * len(secs)
tables = []
for d in secs:
    tables.append([(put(k.encode('ascii', 'replace') if all(ord(c) < 128 for c in k) else euc(k)), put(euc(v))) for k, v in d.items()])
blob = bytearray()
hdr = bytearray(b'IVJ1' + struct.pack('<I', len(secs)))
cur = hdr_size
tabbytes = bytearray()
for t in tables:
    hdr += struct.pack('<II', len(t), cur + len(tabbytes))
    for a, b in t: tabbytes += struct.pack('<II', a, b)
base = hdr_size + len(tabbytes)
# 表のオフセットは文字列の位置に base を足す
fixed = bytearray()
for i in range(0, len(tabbytes), 4):
    fixed += struct.pack('<I', struct.unpack_from('<I', tabbytes, i)[0] + base)
out = hdr + fixed + pool
os.makedirs(os.path.join(ROOT, 'build'), exist_ok=True)
open(os.path.join(ROOT, 'build', 'text.bin'), 'wb').write(out)
print('text.bin', len(out), [len(t) for t in tables])
