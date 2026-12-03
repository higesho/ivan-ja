# 自動プレイ（ウィザードモードの AutoPlay 1 段目）で '.' を押し続ける: python tools/autoplay.py N [shotprefix]
import sys, os, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import tio
n = int(sys.argv[1]); pre = sys.argv[2] if len(sys.argv) > 2 else None
for i in range(n):
    tio.key('.')
    if pre and i % 50 == 49: tio.shot('%s%03d.png' % (pre, i // 50))
