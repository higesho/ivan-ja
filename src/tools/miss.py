# 試験版の未訳ログ（%TEMP%\IVAN_JP\miss.txt）を UTF-8 で数えて出す: python tools/miss.py [all]
import os, re, sys
from collections import Counter
p = os.path.join(os.environ['TEMP'], 'IVAN_JP', 'miss.txt')
c = Counter()
for l in open(p, 'rb').read().split(b'\n'):
    if not l.strip(): continue
    s = l.decode('euc_jp', 'replace')
    kind, _, t = s.partition('\t')
    if kind == 'ARG' and 'all' not in sys.argv: continue
    t = re.sub(r'^\d+:\d+(-\d+:\d+)? (\(\d+x\) )?', '', t)
    c[(kind, t)] += 1
for (k, t), n in c.most_common():
    print(n, k, repr(t)[1:-1][:200])
