# 訳す単位を作る → work/units.json
#   ソースの文字列（work/src_strings.json）とスクリプトの文字列（work/dat_strings.json）から、
#   画面に出るものだけを選び、同じ英文は 1 つにまとめる。
#   printf の書式（%s %d …）と .dat の @Dd などは {0} {1} … の穴に直す（訳者には穴で見せる）。
import os, re, json
from collections import OrderedDict
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
SRC = os.path.join(ROOT, '..', 'src')
W = os.path.join(ROOT, 'work')

SPEC = re.compile(r'%(?:%|[-+ #0]*(?:\d+|\*)?(?:\.(?:\d+|\*))?(?:hh|h|ll|l|L|z|j|t|I64)?[sdiufFgGeExXocp])')
ATCODE = re.compile(r'@(?:nu|ni|nd|du|di|dd|pp|sp|op|Nu|Ni|Nd|Du|Di|Dd|Pp|Sp|Op|Gd|ws)')
AT_HINT = {'nu': '名前', 'ni': '名前（不定）', 'nd': '名前', 'du': '名前', 'di': '名前（不定）', 'dd': '名前', 'pp': '人称代名詞 he/she/it',
           'sp': '所有代名詞 his/her/its', 'op': '目的格代名詞 him/her/it', 'gd': '神の名', 'ws': '世界の形'}

EXF = ('definesvalidator', 'dbgmsg', 'devcons', 'bugworkaround', 'audio/', 'sfx.cpp', 'specialkeys')
EXC = re.compile(r'^(DBG|ABORT|DEVCMD|fopen|fprintf|printf|std::|strcmp|include|ADDCMD|devcons|ScriptFile|SaveFile|audio::|graphics::Add|'
                 r'DefinesValidator|SEARCH_N_REPLACE|festring::IgnoreCaseFind|fileName|ListFiles|bitmap|snprintf|getenv|soundeffects|'
                 r'LoadMIDIFile|ivanconfig::DefaultName|ivanconfig::FantasyNamePattern|ivanconfig::SelectedBkgColor|ivanconfig::AutoPickUpMatching|'
                 r'dbgmsg|DBGEXEC|DBGSRI|DBGCHAR|DBGABORT|ListDir|mkdir|remove|rename|access|system|popen|_wfopen|Find|FindLast|SetConfigFileName)')
FILEISH = re.compile(r'(\.(dat|png|txt|mid|wav|bmp|cfg|conf|sav|ttf|h|cpp)\b)|(^\w+/)|(/$)')

def placeholders(en):
    """書式の穴を {0}.. に。戻り値 (表示用の英文, 穴の数)"""
    k = [0]
    def rep(m):
        if m.group() == '%%': return '%'
        r = '{%d}' % k[0]; k[0] += 1; return r
    return SPEC.sub(rep, en), k[0]

def atcodes(en):
    k = [0]; hints = []
    def rep(m):
        r = '{%d}' % k[0]; k[0] += 1; hints.append(AT_HINT[m.group()[1:].lower()] if m.group()[1:].lower() in AT_HINT else '?'); return r
    return ATCODE.sub(rep, en), hints

lines_cache = {}
def code_line(f, ln):
    if f not in lines_cache:
        lines_cache[f] = open(os.path.join(SRC, f), encoding='latin1').read().split('\n')
    L = lines_cache[f]
    a = max(0, ln - 2); b = min(len(L), ln + 1)
    return ' | '.join(x.strip() for x in L[a:b])[:300]

units = OrderedDict()
def add(en, kind, ctx, **kw):
    key = (kind, en)
    if key in units:
        u = units[key]
        if len(u['ctx']) < 3 and ctx not in u['ctx']: u['ctx'].append(ctx)
        return
    units[key] = dict(en=en, kind=kind, ctx=[ctx], **kw)

# ---- ソース ----
src = json.load(open(os.path.join(W, 'src_strings.json'), encoding='utf-8'))
for x in src:
    s = x['s']
    if any(e in x['file'] for e in EXF): continue
    if x['prev'] == 'include' or EXC.match(x['call']): continue
    if not re.search('[A-Za-z]{2}', s): continue
    if FILEISH.search(s) and ' ' not in s.strip(): continue
    ctx = '%s:%d %s :: %s' % (x['file'], x['line'], x['call'], code_line(x['file'], x['line']))
    frag = x['prev'] == '<<' or x['next'] == '<<' or x['prev'] == '+' or x['next'] == '+'
    if SPEC.search(s):
        disp, n = placeholders(s)
        add(s, 'fmt', ctx, disp=disp, nslot=n)
    elif frag and (s != s.strip() or not re.match(r'^[A-Z"]', s.strip()) or not re.search(r'[.!?"]$', s.strip())):
        add(s, 'frag', ctx, disp=s)
    else:
        add(s, 'ui', ctx, disp=s)

# ---- スクリプト ----
dat = json.load(open(os.path.join(W, 'dat_strings.json'), encoding='utf-8'))
NAMEKEYS = {'NameSingular': 'name', 'NamePlural': 'name', 'FlexibleNameSingular': 'name', 'DefaultName': 'pname',
            'NameStem': 'mat', 'AdjectiveStem': 'matadj', 'Adjective': 'adj', 'PostFix': 'postfix',
            'Description': 'place', 'ShortDescription': 'place'}
SKIPKEYS = {'Alias', None, 'S', 's', 'z', 'Z', '1', '2', '3', '4', 'None'}
for x in dat:
    s = x['s']; k = x['key']
    if k in SKIPKEYS or not s.strip() or not re.search('[A-Za-z]', s): continue
    ctx = '%s:%d %s [%s]' % (x['file'], x['line'], k, x['ctx'])
    if k in NAMEKEYS:
        add(s, NAMEKEYS[k], ctx, disp=s)
    elif k.startswith('ScienceTalk'):
        add(s, 'science', ctx, disp=s, sub=k)
    else:
        disp, hints = atcodes(s)
        kind = 'dialog' if k in ('FriendlyReplies', 'HostileReplies') else ('desc' if k == 'DescriptiveInfo' else 'msg')
        add(s, kind, ctx, disp=disp, slots=hints)

out = []
for i, ((kind, en), u) in enumerate(units.items()):
    u['id'] = '%s%04d' % (kind[:2], i)
    out.append(u)
json.dump(out, open(os.path.join(W, 'units.json'), 'w', encoding='utf-8'), ensure_ascii=False, indent=1)
from collections import Counter
print(len(out), Counter(u['kind'] for u in out))
