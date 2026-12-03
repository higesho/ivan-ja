# Script/*.dat の文字列を、ブロック（種類・クラス・Config）とキーつきで取り出す → work/dat_strings.json
import os, re, json, sys
from collections import Counter
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
SCRIPT = os.path.join(ROOT, '..', 'Script')
ESC = {'n': '\n', 't': '\t', '\\': '\\', '"': '"'}

def tokens(text):
    i = 0; n = len(text); line = 1
    while i < n:
        c = text[i]
        if c == '\n': line += 1; i += 1; continue
        if text.startswith('//', i):
            j = text.find('\n', i); i = n if j < 0 else j; continue
        if text.startswith('/*', i):
            j = text.find('*/', i + 2); j = n if j < 0 else j + 2
            line += text.count('\n', i, j); i = j; continue
        if c == '"':
            j = i + 1; s = []
            while j < n and text[j] != '"':
                if text[j] == '\\':
                    s.append(ESC.get(text[j + 1], text[j + 1])); j += 2; continue
                s.append(text[j]); j += 1
            yield ('str', ''.join(s), line); i = j + 1; continue
        if c.isalnum() or c == '_':
            j = i
            while j < n and (text[j].isalnum() or text[j] == '_'): j += 1
            yield ('id', text[i:j], line); i = j; continue
        if c.isspace(): i += 1; continue
        if text.startswith('==', i): yield ('op', '==', line); i += 2; continue
        yield ('op', c, line); i += 1

SKIPKEYS = {'AudioPlayList', 'EnterImage', 'Sound', 'SoundFile'}
def extract(path):
    text = open(path, encoding='latin1').read()
    toks = list(tokens(text))
    out = []
    blocks = []      # 開いているブロックの名前
    pending = []     # 直前の識別子の並び（ブロック名の候補）
    key = None
    k = 0
    while k < len(toks):
        t = toks[k]
        if t[0] == 'op' and t[1] == '{':
            # ブロック名: "Config X;" の後、または直前の識別子
            name = ' '.join(pending[-2:]) if pending else ''
            blocks.append(name if key is None else '=' + key)
            pending = []
        elif t[0] == 'op' and t[1] == '}':
            if blocks: blocks.pop()
            pending = []; key = None
        elif t[0] == 'op' and t[1] in ('=', '=='):
            key = pending[-1] if pending else None
            pending = []
        elif t[0] == 'op' and t[1] == ';':
            if not (blocks and blocks[-1].startswith('=')): key = None
            if pending and pending[0] == 'Config': pass
            else: pending = []
        elif t[0] == 'id':
            pending.append(t[1])
        elif t[0] == 'str':
            kk = key
            for b in reversed(blocks):
                if b.startswith('='): kk = b[1:]; break
            if kk not in SKIPKEYS:
                ctx = [b for b in blocks if not b.startswith('=')]
                out.append({'s': t[1], 'file': os.path.relpath(path, SCRIPT).replace('\\', '/'), 'line': t[2], 'key': kk, 'ctx': ' / '.join(ctx)})
        k += 1
    return out

allx = []
for dp, dn, fn in os.walk(SCRIPT):
    for f in sorted(fn):
        if f.endswith('.dat'): allx += extract(os.path.join(dp, f))
json.dump(allx, open(os.path.join(ROOT, 'work', 'dat_strings.json'), 'w', encoding='utf-8'), ensure_ascii=False, indent=0)
print(len(allx), len(set(x['s'] for x in allx)))
for k, v in Counter(x['key'] for x in allx).most_common(80): print(v, k)
