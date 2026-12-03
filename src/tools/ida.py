# 関数を逆アセンブルする: dis.py 名前の一部 [命令数]  または  dis.py 0xRVA [命令数]
import sys, os, capstone, pefile
sys.path.insert(0, os.path.dirname(__file__))
import syms
EXE = os.path.join(os.path.dirname(__file__), '..', '..', 'IVAN.exe')
pe = pefile.PE(EXE, fast_load=True)
img = pe.get_memory_mapped_image()
S = syms.load(EXE)
R = {}
for n, v in S.items():
    if not n.startswith('.'): R.setdefault(v, n)
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
a = sys.argv[1]; cnt = int(sys.argv[2]) if len(sys.argv) > 2 else 120
if a.startswith('0x'): rva = int(a, 16)
else:
    c = [(v, n) for n, v in S.items() if n == a] or [(v, n) for n, v in S.items() if a in n and not n.startswith('.')]
    rva = c[0][0]; print(c[0][1])
base = 0x140000000
for i in md.disasm(img[rva:rva + cnt * 15], base + rva):
    t = ''
    if i.mnemonic in ('call', 'jmp') and i.op_str.startswith('0x'):
        t = '  ; ' + R.get(int(i.op_str, 16) - base, '')
    print(f'{i.address - base:x}: {i.mnemonic} {i.op_str}{t}')
    cnt -= 1
    if cnt <= 0 or i.mnemonic == 'int3': break
