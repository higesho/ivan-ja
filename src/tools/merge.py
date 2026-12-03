# 訳者の出力（work/tr/out/*.json）と units.json、手で作った core を合わせて、
# make_data.py が読む work/data/{disp,fmt,tmpl,names,words,np}.json を作る。
import json, os, re, glob
from collections import Counter
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
W = os.path.join(ROOT, 'work')
D = os.path.join(W, 'data')

units = {u['id']: u for u in json.load(open(os.path.join(W, 'units.json'), encoding='utf-8'))}
_cp = os.path.join(W, 'concat_units.json')
if os.path.exists(_cp):
    for u in json.load(open(_cp, encoding='utf-8')): units[u['id']] = u
tr = {}
for p in sorted(glob.glob(os.path.join(W, 'tr', 'out', '[bcf]*.json'))):
    tr.update(json.load(open(p, encoding='utf-8')))
# 手直し（あとから足す・直す訳）: work/tr/fix.json {id or 英文: 訳}
fixp = os.path.join(W, 'tr', 'fix.json')
fix = json.load(open(fixp, encoding='utf-8')) if os.path.exists(fixp) else {}

def load(n):
    p = os.path.join(D, n + '.json')
    return json.load(open(p, encoding='utf-8')) if os.path.exists(p) else {}

disp, fmt, tmpl, names, words, np = {}, {}, {}, {}, {}, {}
SLOT = re.compile(r'\{\d\}')

def lit_len(k):
    return len(re.sub(r'[^A-Za-z]', '', SLOT.sub('', k)))

def add_tmpl(en, ja):
    if not SLOT.search(en): return
    if re.search(r'\}\{', en): return          # 穴が並ぶ型は当てはめられない
    if re.fullmatch(r'\s*\{\d\}\s*', en): return
    if lit_len(en) < 3: return
    key = en if lit_len(en) >= 8 else '?' + en  # 短い型は穴が全部訳せたときだけ
    if en not in tmpl and '?' + en not in tmpl: tmpl[key] = ja

def jp_ok(en, ja):
    return isinstance(ja, str) and ja.strip() and ja != en and re.search(r'[　-鿿＀-￯]', ja)

stats = Counter()
sci = []
for uid, u in units.items():
    if uid not in tr and uid not in fix: continue
    ja = fix.get(uid, tr.get(uid))
    en, kind, dsp = u['en'], u['kind'], u.get('disp', u['en'])
    if not jp_ok(en, ja): stats['skip'] += 1; continue
    stats[kind] += 1
    ctx = ' '.join(u['ctx'])
    if re.search(r'@b?kp?', en):
        # 死因: @k → "by 名前"、@bk → "by 名前"、@bkp → "by 名前's"（char.cpp CheckDeath）
        k = len(SLOT.findall(dsp))
        et = re.sub(r'@bkp', "by {%d}'s" % k, dsp)
        et = re.sub(r'@bk|@k', 'by {%d}' % k, et)
        if re.search(r'@b?kp?', ja):
            jt = re.sub(r'\s*@bkp\s*', '{%d}の' % k, ja)
            jt = re.sub(r'\s*@bk\s*|\s*@k\s*', '{%d}' % k, jt)
        else:
            jt = ('{%d}の' if '@bkp' in en else '{%d}に') % k + ja
        tmpl.pop('?' + et, None); tmpl[et.strip()] = jt.strip()
        stats['death'] += 1
        continue
    if kind in ('ui', 'frag'):
        disp.setdefault(en, ja) if kind == 'frag' else disp.__setitem__(en, ja)
    elif kind == 'concat':
        add_tmpl(en, ja)
    elif kind == 'fmt':
        fmt[en] = ja
        add_tmpl(dsp, ja)
    elif kind in ('dialog', 'desc', 'msg'):
        if SLOT.search(dsp): add_tmpl(dsp, ja)
        else: disp[dsp] = ja
    elif kind == 'name':
        names[en] = ja
        np[en] = 'C' if 'char.dat' in ctx else 'N'
        if not en.endswith('s'):
            pl = en + ('es' if re.search(r'(s|x|ch|sh)$', en) else 's')
            names.setdefault(pl, ja); np.setdefault(pl, np[en])
    elif kind == 'pname':
        names[en] = ja; np[en] = 'C'
    elif kind == 'place':
        names[en] = ja
    elif kind == 'mat':
        names[en] = ja; np[en] = 'M'
    elif kind == 'matadj':
        words[en] = ja; np[en] = 'M'
    elif kind == 'adj':
        words[en] = ja; np[en] = 'A'
    elif kind == 'postfix':
        words[en] = ja; np[en] = 'P'
    elif kind == 'science':
        sub = u.get('sub', '')
        if 'Prefix' in sub: continue
        e2 = en.lstrip('!')
        if e2.startswith('the '): e2 = e2[4:]
        sci.append((e2, ja.lstrip('!'), 'N' if sub == 'ScienceTalkName' else 'A'))

# 学問の話の部品は、ほかの名前を上書きしない
for e2, ja, k in sci:
    if e2 not in names: words.setdefault(e2, ja); np.setdefault(e2, k)

# 英文そのままの手直し（{英: 日}）
for k, v in fix.items():
    if k in units: continue
    if k.startswith('fmt:'): fmt[k[4:]] = v; continue
    if k.startswith('word:'): words[k[5:]] = v; continue
    if SLOT.search(k): tmpl.pop(k, None); tmpl.pop('?' + k, None); add_tmpl(k, v)
    elif re.fullmatch(r'[A-Z][A-Za-z]{1,4}', k) and k not in ('End', 'Will'): names[k] = v  # End/Will は英語の語でもあるので、欄まるごとのときだけ   # 能力値の略号など（文の中でも置き換える）
    else: disp[k] = v

# 手で作った部品
for k, v in load('core_tmpl').items():
    tmpl.pop('?' + k, None); tmpl[k] = v
for k, v in load('hand_tmpl').items():
    tmpl.pop(k.lstrip('?'), None); tmpl.pop('?' + k.lstrip('?'), None); tmpl[k] = v
for k, v in load('core_words').items(): words[k] = v
for k, v in load('core_np').items(): np[k] = v
for k, v in load('core_disp').items(): disp[k] = v

# "named Pica" などの後置は、つなぎ（#named）と固有名の表で組み立てる（表記を本文とそろえる）
for k in [k for k in words if k.startswith('named ')]:
    words.pop(k); np.pop(k, None)

# 表記の統一（訳し分けで揺れた固有名）
UNIFY = {'テュロックス': 'トゥロックス', 'エヌマ・サ・アム': 'エヌマ・サーム', 'Asamarum と E-numa sa-am': 'アサマルムとエヌマ・サーム', 'Asamarum': 'アサマルム'}
for d in (disp, tmpl, fmt):
    for k in d:
        if isinstance(d[k], str):
            for a, b in UNIFY.items(): d[k] = d[k].replace(a, b)
# 問いの後ろの "？  [方向キー…]" は、表の欄とみなされて桁が開くので空白 1 つに
for d in (disp, tmpl):
    for k in d:
        if isinstance(d[k], str): d[k] = re.sub(r'([？。！])  +\[', r'\1 [', d[k])
for n, d in (('disp', disp), ('fmt', fmt), ('tmpl', tmpl), ('names', names), ('words', words), ('np', np)):
    json.dump(d, open(os.path.join(D, n + '.json'), 'w', encoding='utf-8'), ensure_ascii=False, indent=0)
print(dict(stats))
print('disp', len(disp), 'fmt', len(fmt), 'tmpl', len(tmpl), 'names', len(names), 'words', len(words), 'np', len(np))
