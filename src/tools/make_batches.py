# work/units.json から訳者に渡す束を作る → work/tr/in/bNNN.json
import os, json, sys
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
W = os.path.join(ROOT, 'work')
units = json.load(open(os.path.join(W, 'units.json'), encoding='utf-8'))
os.makedirs(os.path.join(W, 'tr', 'in'), exist_ok=True)
os.makedirs(os.path.join(W, 'tr', 'out'), exist_ok=True)
ORDER = ['ui', 'fmt', 'msg', 'dialog', 'desc', 'place', 'pname', 'name', 'adj', 'postfix', 'mat', 'matadj', 'science']
SIZE = {'ui': 110, 'fmt': 100, 'msg': 100, 'dialog': 70, 'desc': 50, 'science': 150, 'mat': 150}
skip = set(sys.argv[1:]) or {'frag'}
n = 0
for kind in ORDER:
    xs = [u for u in units if u['kind'] == kind]
    xs.sort(key=lambda u: u['ctx'][0])
    size = SIZE.get(kind, 120)
    # 名前系は少ないので 1 つにまとめる
    if kind in ('place', 'pname', 'adj', 'postfix', 'matadj', 'name'):
        size = 400
    for i in range(0, len(xs), size):
        n += 1
        part = []
        for u in xs[i:i + size]:
            e = {'id': u['id'], 'kind': kind, 'en': u['disp'], 'ctx': u['ctx'][:2]}
            if u.get('slots'): e['slots'] = u['slots']
            if u.get('sub'): e['sub'] = u['sub']
            part.append(e)
        json.dump(part, open(os.path.join(W, 'tr', 'in', 'b%03d.json' % n), 'w', encoding='utf-8'), ensure_ascii=False, indent=0)
print(n, 'batches')
