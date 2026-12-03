# C++ ソースの文字列リテラルを、隣り合う連結をまとめて、文脈つきで取り出す → work/src_strings.json
import os, re, json, sys
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
SRC = os.path.join(ROOT, '..', 'src')
ESC = {'n': '\n', 't': '\t', 'r': '\r', '\\': '\\', '"': '"', "'": "'", '0': '\0', 'a': '\a', '?': '?'}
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
                    e = text[j + 1]
                    if e == 'x':
                        m = re.match(r'[0-9a-fA-F]+', text[j + 2:]); s.append(chr(int(m.group(), 16))); j += 2 + len(m.group()); continue
                    if e in '01234567' and e != '0' or (e == '0' and text[j+2:j+3].isdigit()):
                        m = re.match(r'[0-7]{1,3}', text[j + 1:]); s.append(chr(int(m.group(), 8))); j += 1 + len(m.group()); continue
                    s.append(ESC.get(e, e)); j += 2; continue
                if text[j] == '\n': line += 1
                s.append(text[j]); j += 1
            yield ('str', ''.join(s), line); i = j + 1; continue
        if c == "'":
            j = i + 1
            while j < n and text[j] != "'":
                j += 2 if text[j] == '\\' else 1
            yield ('chr', text[i:j + 1], line); i = j + 1; continue
        if c.isalnum() or c == '_':
            j = i
            while j < n and (text[j].isalnum() or text[j] == '_'): j += 1
            yield ('id', text[i:j], line); i = j; continue
        if c.isspace(): i += 1; continue
        if text.startswith('<<', i): yield ('op', '<<', line); i += 2; continue
        if text.startswith('::', i): yield ('op', '::', line); i += 2; continue
        if text.startswith('->', i): yield ('op', '->', line); i += 2; continue
        yield ('op', c, line); i += 1
def extract(path):
    text = open(path, encoding='latin1').read()
    toks = list(tokens(text))
    out = []
    stack = []   # 開いた括弧の前の識別子
    k = 0
    func = ''
    while k < len(toks):
        t = toks[k]
        if t[0] == 'op' and t[1] == '(':
            prev = toks[k - 1] if k else ('', '', 0)
            name = prev[1] if prev[0] == 'id' else ''
            if name and k >= 3 and toks[k - 2][1] in ('::', '->', '.'):
                name = toks[k - 3][1] + toks[k - 2][1] + name
            stack.append(name)
        elif t[0] == 'op' and t[1] == ')':
            if stack: stack.pop()
        elif t[0] == 'op' and t[1] == '{' and not stack:
            # 関数の名前（ざっと）
            pass
        if t[0] == 'str':
            s = t[1]; j = k + 1
            while j < len(toks) and toks[j][0] == 'str': s += toks[j][1]; j += 1
            prevop = toks[k - 1][1] if k else ''
            nextop = toks[j][1] if j < len(toks) else ''
            call = stack[-1] if stack else ''
            # 呼び出しの中の何番目の引数か
            out.append({'s': s, 'file': os.path.relpath(path, SRC).replace('\\', '/'), 'line': t[2], 'call': call,
                        'prev': prevop, 'next': nextop})
            k = j; continue
        k += 1
    return out
allx = []
for d in ['Main/Source', 'FeLib/Source', 'Main/Include', 'FeLib/Include']:
    for f in sorted(os.listdir(os.path.join(SRC, d))):
        if f.endswith(('.cpp', '.h')):
            allx += extract(os.path.join(SRC, d, f))
json.dump(allx, open(os.path.join(ROOT, 'work', 'src_strings.json'), 'w', encoding='utf-8'), ensure_ascii=False, indent=0)
print(len(allx))
from collections import Counter
c = Counter(x['call'] for x in allx)
for k, v in c.most_common(60): print(v, k)
