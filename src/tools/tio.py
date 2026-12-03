# 試験版 DLL（IVJP_TEST）でゲームを動かす: 起動・入力・撮影。ウインドウは "IVJP TEST" という名前で探す
#   tio.py start | stop | key NAME | text STR | shot FILE.png | wait SEC | keys a,b,c
import ctypes, ctypes.wintypes as W, sys, time, struct, os, subprocess, shutil
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import wshot
JP = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
GAME = os.path.dirname(JP)
RUN = os.path.join(JP, 'run')
TITLE = 'IVJP TEST'
k32 = ctypes.windll.kernel32
k32.OpenFileMappingA.restype = W.HANDLE; k32.MapViewOfFile.restype = ctypes.c_void_p
EV = 4 * 4 + 16
SZ = 4 * 5 + 260 + 256 * EV
OFF_EV = 4 * 5 + 260
def shm():
    h = k32.OpenFileMappingA(0xF001F, False, b'IVJP_TESTIO')
    if not h: raise SystemExit('no shm')
    p = k32.MapViewOfFile(h, 0xF001F, 0, 0, SZ)
    return (ctypes.c_char * SZ).from_address(p)
def push(evs):
    m = shm()
    wr = struct.unpack_from('<I', m, 4)[0]
    now = k32.GetTickCount(); t = now
    for e in evs:
        t += e.get('delay', 40)
        struct.pack_into('<IIii16s', m, OFF_EV + (wr & 255) * EV, t & 0xffffffff, e['type'], e.get('key', 0), e.get('mod', 0), e.get('text', b''))
        wr += 1
    struct.pack_into('<I', m, 4, wr)
    time.sleep((t - now) / 1000 + 0.15)
SDLK = {'enter': 13, 'esc': 27, 'space': 32, 'tab': 9, 'backspace': 8, 'up': 0x40000052, 'down': 0x40000051,
        'right': 0x4000004f, 'left': 0x40000050, 'pgup': 0x4000004b, 'pgdn': 0x4000004e, 'home': 0x4000004a, 'end': 0x4000004d,
        'f1': 0x4000003a, 'f2': 0x4000003b, 'f5': 0x4000003e, 'kp1': 0x40000059, 'kp2': 0x4000005a, 'kp3': 0x4000005b,
        'kp4': 0x4000005c, 'kp5': 0x4000005d, 'kp6': 0x4000005e, 'kp7': 0x4000005f, 'kp8': 0x40000060, 'kp9': 0x40000061}
def key(name, mod=0):
    # 特別なキーは KEYDOWN、文字は KEYDOWN + TEXTINPUT（SDL2 と同じ）
    if name.lower() in SDLK:
        k = SDLK[name.lower()]
        push([{'type': 1, 'key': k, 'mod': mod}, {'type': 2, 'key': k, 'mod': mod, 'delay': 50}])
    else:
        ch = name[0]
        evs = [{'type': 1, 'key': ord(ch.lower()), 'mod': mod}]
        if not (mod & 0xc0):  # Ctrl なし
            evs.append({'type': 3, 'text': ch.encode(), 'delay': 5})
        evs.append({'type': 2, 'key': ord(ch.lower()), 'mod': mod, 'delay': 50})
        push(evs)
# 試験版のパッド（共有メモリ "IVJP_PAD"）: pad NAMES[@ms]  例 pad a / pad lt+a / pad lx=-32000 / pad up@600
PADB = {'up': 0x1, 'down': 0x2, 'left': 0x4, 'right': 0x8, 'start': 0x10, 'back': 0x20, 'l3': 0x40, 'r3': 0x80,
        'lb': 0x100, 'rb': 0x200, 'a': 0x1000, 'b': 0x2000, 'x': 0x4000, 'y': 0x8000}
def pad(spec):
    ms = 150
    if '@' in spec:
        spec, ms = spec.rsplit('@', 1); ms = int(ms)
    btn = 0; lt = rt = 0; ax = {'lx': 0, 'ly': 0, 'rx': 0, 'ry': 0}
    for part in spec.split('+'):
        if part in PADB: btn |= PADB[part]
        elif part == 'lt': lt = 255
        elif part == 'rt': rt = 255
        elif part[:2] in ax: ax[part[:2]] = int(part.split('=')[1])
        else: raise SystemExit('pad? ' + part)
    h = k32.OpenFileMappingA(0xF001F, False, b'IVJP_PAD')
    if not h: raise SystemExit('no pad shm')
    m = (ctypes.c_char * 16).from_address(k32.MapViewOfFile(h, 0xF001F, 0, 0, 16))
    def put(b, l, r, a):
        struct.pack_into('<IHBBhhhh', m, 0, 0, b, l, r, a['lx'], a['ly'], a['rx'], a['ry'])
    # 修飾（lt/rt）を先に押してからボタン
    if lt or rt: put(0, lt, rt, {'lx': 0, 'ly': 0, 'rx': 0, 'ry': 0}); time.sleep(0.05)
    put(btn, lt, rt, ax); time.sleep(ms / 1000)
    put(0, 0, 0, {'lx': 0, 'ly': 0, 'rx': 0, 'ry': 0}); time.sleep(0.15)
def shot(path):
    m = shm()
    p = os.path.abspath(path)
    bmp = p[:-4] + '.bmp'
    if os.path.exists(bmp): os.remove(bmp)
    struct.pack_into('260s', m, 20, bmp.encode('mbcs') + b'\0')
    req = struct.unpack_from('<I', m, 12)[0] + 1
    struct.pack_into('<I', m, 12, req)
    for i in range(100):
        time.sleep(0.05)
        if struct.unpack_from('<I', m, 16)[0] == req and os.path.exists(bmp): break
    time.sleep(0.1)
    from PIL import Image
    im = Image.open(bmp); im.load(); im.save(p); os.remove(bmp)
    print(p)
# 公式配布版（attnam.com、32 ビット）: start32 で L:/Games/IVAN-v060-win を run32 から動かす
GAME32 = os.environ.get('IVJP_GAME32', r'L:/Games/IVAN-v060-win')
RUN32 = os.path.join(JP, 'run32')
def start(dll='test', game=None, run=None):
    game = game or GAME; run = run or RUN
    src = os.path.join(JP, 'build', dll, 'winmm.dll')
    shutil.copy(src, os.path.join(game, 'winmm.dll'))
    subprocess.Popen([os.path.join(game, 'IVAN.exe')], cwd=run)
    for i in range(60):
        time.sleep(0.5)
        if wshot.find(TITLE): break
    time.sleep(1.5)
    print('started', bool(wshot.find(TITLE)))
def stop():
    h = wshot.find(TITLE)
    if h:
        pid = W.DWORD(); ctypes.windll.user32.GetWindowThreadProcessId(h, ctypes.byref(pid))
        os.system(f'taskkill /F /PID {pid.value} >nul 2>&1')
        time.sleep(0.5)
if __name__ == '__main__':
    a = sys.argv[1:]
    while a:
        c = a.pop(0)
        if c == 'start': start()
        elif c == 'start32': start('test32', GAME32, RUN32)
        elif c == 'stop': stop()
        elif c == 'shot': shot(a.pop(0))
        elif c == 'key': key(a.pop(0))
        elif c == 'ckey': key(a.pop(0), 0x40)
        elif c == 'skey': key(a.pop(0), 0x1)
        elif c == 'keys':
            for k in a.pop(0).split(','): key(k)
        elif c == 'text':
            for ch in a.pop(0): key(ch)
        elif c == 'wait': time.sleep(float(a.pop(0)))
        elif c == 'pad': pad(a.pop(0))
