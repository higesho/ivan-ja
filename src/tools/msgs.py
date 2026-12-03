# 試験版のメッセージ記録（%TEMP%\IVAN_JP\msg.txt）を UTF-8 で出す: python tools/msgs.py [bad]  bad: 英字が残るものだけ
import os, re, sys
p = os.path.join(os.environ['TEMP'], 'IVAN_JP', 'msg.txt')
seen = set()
for l in open(p, 'rb').read().split(b'\n'):
    if not l.strip(): continue
    s = l.decode('euc_jp', 'replace')
    e, _, j = s.partition('\t')
    if (e, j) in seen: continue
    seen.add((e, j))
    if 'bad' in sys.argv and not re.search(r'[A-Za-z]{3,}', j): continue
    print(e[:150]); print('   →', j[:150])
