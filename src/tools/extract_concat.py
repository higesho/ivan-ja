# ソースの中で文字列をつないで作る文（CONST_S("A") + x + "B"、S << "A" << x << "B"）を型にする → work/concat.json
#   型は英文の穴を {0} {1} … にしたもの。1 つの文（; まで）の中のつなぎだけを見る。
import os, re, json
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
SRC = os.path.join(ROOT, '..', 'src')
DIRS = [os.path.join(SRC, 'Main', 'Source'), os.path.join(SRC, 'FeLib', 'Source')]
ESC = {'n': '\n', 't': '\t', '\\': '\\', '"': '"', "'": "'", 'r': '\r'}

def strip_comments(t):
    out = []; i = 0; n = len(t)
    while i < n:
        if t.startswith('//', i):
            j = t.find('\n', i); i = n if j < 0 else j; continue
        if t.startswith('/*', i):
            j = t.find('*/', i + 2); s = t[i:(n if j < 0 else j + 2)]
            out.append('\n' * s.count('\n')); i = n if j < 0 else j + 2; continue
        if t[i] == '"':
            j = i + 1
            while j < n and t[j] != '"':
                j += 2 if t[j] == '\\' else 1
            out.append(t[i:j + 1]); i = j + 1; continue
        if t[i] == "'":
            j = i + 1
            while j < n and t[j] != "'":
                j += 2 if t[j] == '\\' else 1
            out.append(t[i:j + 1]); i = j + 1; continue
        out.append(t[i]); i += 1
    return ''.join(out)

def unq(lit):
    s = lit[1:-1]; r = []; i = 0
    while i < len(s):
        if s[i] == '\\' and i + 1 < len(s): r.append(ESC.get(s[i + 1], s[i + 1])); i += 2
        else: r.append(s[i]); i += 1
    return ''.join(r)

LIT = re.compile(r'^\s*(?:CONST_S\s*\(\s*)?((?:"(?:[^"\\]|\\.)*"\s*)+)\)?\s*$', re.S)
def as_lit(seg):
    m = LIT.match(seg)
    if not m: return None
    # CONST_S( の括弧の数を合わせる
    if 'CONST_S' in seg and seg.count('(') != seg.count(')'): return None
    return ''.join(unq(x) for x in re.findall(r'"(?:[^"\\]|\\.)*"', m.group(1)))

def split_top(expr):
    """深さ 0 の + と << で分ける。戻り値: [(seg, start)]"""
    segs = []; d = 0; i = 0; st = 0; n = len(expr)
    while i < n:
        c = expr[i]
        if c == '"':
            j = i + 1
            while j < n and expr[j] != '"': j += 2 if expr[j] == '\\' else 1
            i = j + 1; continue
        if c == "'":
            j = i + 1
            while j < n and expr[j] != "'": j += 2 if expr[j] == '\\' else 1
            i = j + 1; continue
        if c in '([{': d += 1
        elif c in ')]}': d -= 1
        elif d == 0 and expr.startswith('<<', i):
            segs.append(expr[st:i]); i += 2; st = i; continue
        elif d == 0 and c == '+' and not expr.startswith('++', i) and not expr[i - 1:i] == '+' and not expr.startswith('+=', i):
            segs.append(expr[st:i]); i += 1; st = i; continue
        i += 1
    segs.append(expr[st:])
    return segs

def strip_ctl(s):
    """先頭の if(...) else case X: return などを外す"""
    while True:
        s = s.lstrip()
        m = re.match(r'(else|return|default\s*:|case\s+[^:]+:(?!:))', s)
        if m: s = s[m.end():]; continue
        m = re.match(r'(if|for|while|switch)\s*\(', s)
        if m:
            d = 0
            for i in range(m.end() - 1, len(s)):
                if s[i] == '(': d += 1
                elif s[i] == ')':
                    d -= 1
                    if d == 0: break
            s = s[i + 1:]; continue
        return s

def inner_groups(expr):
    """括弧の中も含めて、つなぎの候補になる式をすべて返す"""
    yield expr
    d = 0; st = None
    for i, c in enumerate(expr):
        if c == '"':
            continue
        if c == '(':
            if d == 0: st = i + 1
            d += 1
        elif c == ')':
            d -= 1
            if d == 0 and st is not None:
                inner = expr[st:i]
                # 引数の並び（, ）で分ける
                parts = []; dd = 0; s0 = 0; q = False
                for k, ch in enumerate(inner):
                    if ch == '"' and (k == 0 or inner[k - 1] != '\\'): q = not q
                    if q: continue
                    if ch in '([{': dd += 1
                    elif ch in ')]}': dd -= 1
                    elif ch == ',' and dd == 0: parts.append(inner[s0:k]); s0 = k + 1
                parts.append(inner[s0:])
                for p in parts:
                    yield from inner_groups(p)

out = {}
for base in DIRS:
    for fn in sorted(os.listdir(base)):
        if not fn.endswith('.cpp'): continue
        if any(x in fn for x in ('dbg', 'devcons', 'definesvalidator', 'bugworkaround', 'specialkeys')): continue
        t = strip_comments(open(os.path.join(base, fn), encoding='latin1').read())
        # 文に分ける（; { } で）
        pos = 0
        for m in re.finditer(r'[;{}]', t):
            stmt = t[pos:m.start()]; line = t.count('\n', 0, pos) + 1 + (len(stmt) - len(stmt.lstrip('\n')) and 0)
            pos = m.end()
            if '"' not in stmt: continue
            if re.search(r'\b(DBG\w*|ABORT|fprintf|printf|std::cout|std::cerr|SaveFile|ScriptFile)\b', stmt): continue
            for g in inner_groups(strip_ctl(stmt.strip())):
                # 代入の右側だけ
                g2 = g
                mm = re.match(r'^[\w:.\->\[\]\s*&]*?(?<![=!<>])=(?!=)', g2)
                if mm and '"' in g2[mm.end():]: g2 = g2[mm.end():]
                segs = split_top(g2)
                if len(segs) < 2: continue
                parts = [as_lit(s) for s in segs]
                if all(p is None for p in parts) or all(p is not None for p in parts): continue
                # 先頭が左辺（String << ...）なら外す
                if parts[0] is None and g2.lstrip().startswith(segs[0].lstrip()) and g2.lstrip()[len(segs[0].strip()):].lstrip().startswith('<<'):
                    segs = segs[1:]; parts = parts[1:]
                if all(p is None for p in parts): continue
                tmpl = []; k = 0; exprs = []
                for s, p in zip(segs, parts):
                    if p is not None: tmpl.append(p.replace('{', '(').replace('}', ')'))
                    else:
                        e = s.strip()
                        # 文字 1 つ（' ' や '\n'）
                        cm = re.fullmatch(r"'(\\?.)'", e)
                        if cm: tmpl.append(ESC.get(cm.group(1)[1:], cm.group(1)[1:]) if cm.group(1).startswith('\\') else cm.group(1)); continue
                        tmpl.append('{%d}' % k); k += 1; exprs.append(e[:80])
                en = ''.join(tmpl)
                if k == 0 or k > 9: continue
                if not re.search(r'[A-Za-z]{2}', re.sub(r'\{\d\}', '', en)): continue
                if re.search(r'\}\{', en): continue
                lines = t.count('\n', 0, m.start()) + 1
                if en not in out:
                    out[en] = {'en': en, 'ctx': '%s:%d :: %s' % (fn, lines, ' '.join(stmt.split())[:300]), 'exprs': exprs}
res = list(out.values())
json.dump(res, open(os.path.join(ROOT, 'work', 'concat.json'), 'w', encoding='utf-8'), ensure_ascii=False, indent=1)
print(len(res))
