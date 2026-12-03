# データを作り直す（make_core → merge → make_data）、訳の試験道具も作り直す
import subprocess, sys, os
T = os.path.dirname(os.path.abspath(__file__))
for s in ('make_core.py', 'merge.py', 'make_data.py'):
    subprocess.run([sys.executable, os.path.join(T, s)], check=True)
subprocess.run(['cmd', '/c', os.path.join(T, 'trtest', 'mk.bat')], check=True)
