# 訳者の出力を確かめる: python tools/check_out.py b001 [b002 ...]
import json, re, sys, os
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
ok = True
for b in sys.argv[1:]:
    b = b.replace('.json', '')
    inp = json.load(open(os.path.join(ROOT, 'work', 'tr', 'in', b + '.json'), encoding='utf-8'))
    p = os.path.join(ROOT, 'work', 'tr', 'out', b + '.json')
    try: out = json.load(open(p, encoding='utf-8'))
    except Exception as e: print(b, 'JSON エラー:', e); ok = False; continue
    errs = []
    for u in inp:
        if u['id'] not in out: errs.append('ない: ' + u['id']); continue
        ja = out[u['id']]
        if not isinstance(ja, str): errs.append('文字列でない: ' + u['id']); continue
        need = set(re.findall(r'\{\d\}', u['en'])); have = set(re.findall(r'\{\d\}', ja))
        opt = set()
        for i, h in enumerate(u.get('slots', [])):
            if '代名詞' in h: opt.add('{%d}' % i)
        if u['kind'] == 'fmt':
            # %sself などの代名詞は省いてよい
            for m in re.finditer(r'\{(\d)\}self', u['en']): opt.add('{%s}' % m.group(1))
            for m in re.finditer(r'\{(\d)\}(?= (?:head|body|arm|arms|leg|legs|hand|hands|eyes|own|way|mind|teeth|weapon|clothes|equipment)\b)', u['en']): opt.add('{%s}' % m.group(1))
        miss = need - have - opt
        if miss: errs.append('穴が足りない %s: %s' % (u['id'], ' '.join(sorted(miss))))
        if have - need: errs.append('余分な穴 %s: %s' % (u['id'], ' '.join(sorted(have - need))))
        for ch in ja:
            try: ch.encode('euc_jp')
            except UnicodeEncodeError:
                if ch not in '〜－―∥': errs.append('使えない字 %s: %r' % (u['id'], ch))
    extra = set(out) - set(u['id'] for u in inp)
    if extra: errs.append('余分な id: ' + ' '.join(sorted(extra)[:5]))
    if errs: ok = False; print(b, 'エラー', len(errs)); print('\n'.join(errs[:40]))
    else: print(b, 'OK', len(out))
sys.exit(0 if ok else 1)
