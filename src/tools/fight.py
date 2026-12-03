# ウィザードモードで怪物を呼んで、自動プレイ（'.'）で戦わせる: python tools/fight.py "goblin,kobold" N [shotprefix]
import sys, os, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import tio
mons = sys.argv[1].split(',')
n = int(sys.argv[2]); pre = sys.argv[3] if len(sys.argv) > 3 else None
for m in mons:
    tio.key('&', 1); time.sleep(0.3)
    for i in range(40): tio.key('backspace')
    for ch in m: tio.key(ch, 1 if ch.isupper() else 0)
    tio.key('enter'); time.sleep(0.3)
for i in range(n):
    tio.key('.')
    if pre and i % 25 == 24: tio.shot('%s%03d.png' % (pre, i // 25))
