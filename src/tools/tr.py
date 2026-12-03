# 訳の表を試す: python tools/tr.py "the goblin" "@a rusted iron long sword" ...  （@ で始まる行は名前として）
#   または python tools/tr.py -f file.txt
import sys, os, subprocess, tempfile
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
lines = open(sys.argv[2], encoding='utf-8').read().splitlines() if sys.argv[1:2] == ['-f'] else sys.argv[1:]
tmp = tempfile.mkdtemp()
i = os.path.join(tmp, 'in.txt'); o = os.path.join(tmp, 'out.txt')
open(i, 'wb').write(('\n'.join(lines) + '\n').encode('euc_jp', 'replace'))
subprocess.run([os.path.join(ROOT, 'tools', 'trtest', 'trtest.exe'), os.path.join(ROOT, 'build', 'text.bin'), i, o], check=True)
for l in open(o, 'rb').read().decode('euc_jp', 'replace').splitlines():
    a, _, b = l.partition('\t')
    print(('= ' if a.lstrip('@') == b else '  ') + a + '  →  ' + b)
