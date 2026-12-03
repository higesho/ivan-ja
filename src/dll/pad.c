/*
 * XInput のゲームパッドをキー入力に変える。
 * - SDL_PollEvent / SDL_WaitEvent（IVAN.exe の import）を差し替え、パッドの状態の変化から
 *   作ったキーの出来事（SDL_KEYDOWN / SDL_KEYUP / SDL_TEXTINPUT）を先に渡す。
 * - 本体のコントローラー対応（メニューの A/B/X/Y と十字キーだけ）は、XInput のパッドが
 *   つながっている間は使わない（同じボタンで 2 回動かないように、SDL のコントローラーの出来事を捨てる）。
 * - 割り当ては 2 通り。コマンドを待っているとき（game::InGetCommand）はゲームのコマンド、
 *   それ以外（一覧・質問・方向の入力など）はメニューの操作。
 * - ゲームの窓が前面にあるときだけ読む。
 */
#include <windows.h>
#include <stdint.h>
#include <string.h>
#include "ivjp.h"

typedef struct { WORD wButtons; BYTE bLeftTrigger, bRightTrigger; SHORT sThumbLX, sThumbLY, sThumbRX, sThumbRY; } pad_t;
typedef struct { DWORD dwPacketNumber; pad_t Gamepad; } padstate_t;
typedef DWORD (WINAPI *XInputGetState_t)(DWORD, padstate_t *);
static XInputGetState_t g_xget;

enum { B_UP = 0x1, B_DOWN = 0x2, B_LEFT = 0x4, B_RIGHT = 0x8, B_START = 0x10, B_BACK = 0x20, B_L3 = 0x40, B_R3 = 0x80,
       B_LB = 0x100, B_RB = 0x200, B_A = 0x1000, B_B = 0x2000, B_X = 0x4000, B_Y = 0x8000 };

/* SDL のキーコード */
#define K_ENTER  13
#define K_ESC    27
#define K_PGUP   0x4000004b
#define K_PGDN   0x4000004e
#define K_KP(n)  (0x40000058 + (n))   /* KP_1 = 0x40000059 .. KP_9 = 0x40000061 */

typedef int (*PollEvent_t)(void *);
typedef int (*WaitEvent_t)(void *);
static PollEvent_t real_Poll;
static WaitEvent_t real_Wait;
static const volatile uint8_t *g_incmd;   /* game::InGetCommand */

/* 作った出来事の待ち行列（SDL_Event は 56 バイト） */
#define QN 64
static uint8_t g_q[QN][56];
static int g_qr, g_qw;

static void q_push(const uint8_t *e) { if (g_qw - g_qr < QN) memcpy(g_q[g_qw++ % QN], e, 56); }
static void q_key(int sym)
{
    uint8_t e[56];
    memset(e, 0, 56);
    *(uint32_t *)e = 0x300; *(uint32_t *)(e + 4) = GetTickCount(); *(uint32_t *)(e + 8) = 1;
    e[12] = 1; *(int32_t *)(e + 20) = sym;
    q_push(e);
    *(uint32_t *)e = 0x301; e[12] = 0;
    q_push(e);
}
static void q_char(char c)
{
    uint8_t e[56];
    memset(e, 0, 56);
    *(uint32_t *)e = 0x303; *(uint32_t *)(e + 4) = GetTickCount(); *(uint32_t *)(e + 8) = 1;
    e[12] = c;
    q_push(e);
    memset(e, 0, 56);
    *(uint32_t *)e = 0x301; *(uint32_t *)(e + 8) = 1; *(int32_t *)(e + 20) = (c >= 'A' && c <= 'Z') ? c + 32 : c;
    q_push(e);
}
/* 文字のキー（'a' など）は TEXTINPUT、ほかは KEYDOWN の sym */
static void send_key(int k) { if (k > 0 && k < 0x80 && k != K_ENTER && k != K_ESC) q_char((char)k); else if (k) q_key(k); }

#ifdef IVJP_TEST
/* 試験版: 共有メモリ "IVJP_PAD" に書かれた状態をパッドとして読む */
static padstate_t *g_fake;
#endif

static int g_conn = -1;           /* つながっているパッドの番号 */
static DWORD g_rescan;
static WORD g_prev;
static int g_prevlt, g_prevrt, g_prevrs;
static int g_dir;                 /* 押している方向 1..9（5 は無し）、0 は無し */
static DWORD g_dir_next;
static DWORD g_last;

/* XInput の DLL は最初に使うときに読む（DllMain の中では読まない） */
static void load_xinput(void)
{
    static int done;
    static const char *dlls[] = { "xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll" };
    int i;
    if (done) return;
    done = 1;
    for (i = 0; i < 3 && !g_xget; i++) {
        HMODULE x = LoadLibraryA(dlls[i]);
        if (x) g_xget = (XInputGetState_t)GetProcAddress(x, "XInputGetState");
    }
    dbg("pad: xinput=%p", (void *)g_xget);
}

static int read_pad(pad_t *p)
{
#ifdef IVJP_TEST
    if (g_fake) { *p = g_fake->Gamepad; return 1; }
#endif
    load_xinput();
    if (!g_xget) return 0;
    if (g_conn < 0) {
        DWORD now = GetTickCount(), i;
        if (now - g_rescan < 1000) return 0;
        g_rescan = now;
        for (i = 0; i < 4; i++) { padstate_t s; if (g_xget(i, &s) == 0) { g_conn = (int)i; break; } }
        if (g_conn < 0) return 0;
    }
    {
        padstate_t s;
        if (g_xget((DWORD)g_conn, &s) != 0) { g_conn = -1; return 0; }
        *p = s.Gamepad;
    }
    return 1;
}

static int foreground(void)
{
#ifdef IVJP_TEST
    return 1;
#else
    DWORD pid = 0;
    HWND w = GetForegroundWindow();
    if (!w) return 0;
    GetWindowThreadProcessId(w, &pid);
    return pid == GetCurrentProcessId();
#endif
}

/* スティックを 8 方向（テンキーの数字）に */
static int stick_dir(int x, int y, int dead)
{
    long long m = (long long)x * x + (long long)y * y;
    int ax = x < 0 ? -x : x, ay = y < 0 ? -y : y;
    int dx = 0, dy = 0;
    if (m < (long long)dead * dead) return 0;
    /* 22.5 度ごと: tan(22.5) ≒ 0.414 */
    if (ax * 1000 > ay * 414) dx = x > 0 ? 1 : -1;
    if (ay * 1000 > ax * 414) dy = y > 0 ? 1 : -1;
    return 5 + dx + dy * 3;
}

static int dpad_dir(WORD b)
{
    int dx = ((b & B_RIGHT) ? 1 : 0) - ((b & B_LEFT) ? 1 : 0);
    int dy = ((b & B_UP) ? 1 : 0) - ((b & B_DOWN) ? 1 : 0);
    if (!dx && !dy) return 0;
    return 5 + dx + dy * 3;
}

/* ボタンの割り当て。戻り値はキー（文字か SDL のキーコード）、0 は何もしない */
static int map_game(WORD b, int lt, int rt)
{
    if (lt) {
        if (b == B_A) return 'a';   /* 使う */
        if (b == B_B) return 'e';   /* 食べる */
        if (b == B_X) return 'D';   /* 液体を飲む */
        if (b == B_Y) return 'd';   /* 置く */
        if (b == B_LB) return 't';  /* 投げる */
        if (b == B_RB) return 'r';  /* 読む */
        if (b == B_START) return 'S';  /* 保存して終了 */
        if (b == B_BACK) return 'M';   /* メッセージの履歴 */
        return 0;
    }
    if (rt) {
        if (b == B_A) return 'o';   /* 開ける */
        if (b == B_B) return 'c';   /* 閉じる */
        if (b == B_X) return 'C';   /* 話す */
        if (b == B_Y) return 'k';   /* 蹴る */
        if (b == B_LB) return 'z';  /* 杖を振る */
        if (b == B_RB) return 'p';  /* 祈る */
        if (b == B_START) return 'O';  /* 神に捧げる */
        if (b == B_BACK) return '@';   /* 武器の技能 */
        return 0;
    }
    switch (b) {
    case B_A: return ',';       /* 拾う */
    case B_B: return '.';       /* 1 ターン待つ */
    case B_X: return 'i';       /* 持ち物 */
    case B_Y: return 'E';       /* 装備 */
    case B_LB: return '<';      /* 上る */
    case B_RB: return '>';      /* 下りる・区域に入る */
    case B_L3: return 's';      /* 探す */
    case B_R3: return 'h';      /* 休む */
    case B_START: return '\\';  /* 設定 */
    case B_BACK: return '?';    /* キー配置 */
    }
    return 0;
}
static int map_game_rs(int d)
{
    switch (d) {
    case 8: return 'l';   /* 見回す */
    case 2: return 'm';   /* 地図 */
    case 4: return 'M';   /* メッセージの履歴 */
    case 6: return 'g';   /* 進む・早歩き */
    }
    return 0;
}
static int map_menu(WORD b)
{
    switch (b) {
    case B_A: return K_ENTER;
    case B_B: return K_ESC;
    case B_X: return ' ';
    case B_Y: return 'y';
    case B_LB: return K_PGUP;
    case B_RB: return K_PGDN;
    case B_START: return K_ESC;
    case B_BACK: return K_ENTER;
    }
    return 0;
}

static void pad_poll(void)
{
    pad_t p;
    DWORD now = GetTickCount();
    int incmd, lt, rt, d, rs, i;
    WORD press;
    if (now - g_last < 8) return;
    g_last = now;
    if (!read_pad(&p)) { g_prev = 0; g_dir = 0; g_prevlt = g_prevrt = g_prevrs = 0; return; }
    if (!foreground()) {
        /* 前面にないときは押しっぱなしの扱いにして、戻ったときに急に動かないようにする */
        g_prev = p.wButtons; g_prevlt = p.bLeftTrigger > 100; g_prevrt = p.bRightTrigger > 100;
        g_prevrs = stick_dir(p.sThumbRX, p.sThumbRY, 20000); g_dir = -1;
        return;
    }
    incmd = g_incmd ? *g_incmd != 0 : 0;
    lt = p.bLeftTrigger > 100; rt = p.bRightTrigger > 100;
    /* 方向（十字キー優先、なければ左スティック）。押し続けると繰り返す */
    d = dpad_dir(p.wButtons);
    if (!d) d = stick_dir(p.sThumbLX, p.sThumbLY, 16000);
    if (g_dir == -1) { if (!d) g_dir = 0; }
    else if (d != g_dir) {
        g_dir = d;
        if (d) { send_key(K_KP(d)); g_dir_next = now + 300; }
    } else if (d && (int)(now - g_dir_next) >= 0) {
        send_key(K_KP(d)); g_dir_next = now + 110;
    }
    /* ボタン（押した瞬間だけ） */
    press = (WORD)(p.wButtons & ~g_prev & ~(B_UP | B_DOWN | B_LEFT | B_RIGHT));
    for (i = 0; i < 16; i++) {
        WORD b = (WORD)(1u << i);
        if (!(press & b)) continue;
        if (incmd) send_key(map_game(b, lt, rt));
        else send_key(map_menu(b));
    }
    /* トリガー: メニューでは前・次のページ。ゲームでは他のボタンと組み合わせる */
    if (!incmd) {
        if (lt && !g_prevlt) send_key(K_PGUP);
        if (rt && !g_prevrt) send_key(K_PGDN);
    }
    /* 右スティック（倒した瞬間だけ） */
    rs = stick_dir(p.sThumbRX, p.sThumbRY, 20000);
    if (rs != g_prevrs && rs) {
        if (incmd) send_key(map_game_rs(rs));
        else if (rs == 8) send_key(K_PGUP);
        else if (rs == 2) send_key(K_PGDN);
    }
    g_prevrs = rs;
    g_prev = p.wButtons; g_prevlt = lt; g_prevrt = rt;
}

static int pad_active(void)
{
#ifdef IVJP_TEST
    if (g_fake) return 1;
#endif
    return g_conn >= 0;
}
static int drop_event(const void *ev)
{
    uint32_t t = *(const uint32_t *)ev;
    /* SDL_CONTROLLERAXISMOTION 0x650 / BUTTONDOWN 0x651 / BUTTONUP 0x652 */
    return pad_active() && t >= 0x650 && t <= 0x652;
}

static int take(void *ev)
{
    if (g_qr == g_qw) return 0;
    if (ev) memcpy(ev, g_q[g_qr % QN], 56);
    g_qr++;
    return 1;
}

static int hook_Poll(void *ev)
{
    pad_poll();
    if (take(ev)) return 1;
    for (;;) {
        uint8_t tmp[56];
        void *e = ev ? ev : tmp;
        int r = real_Poll(e);
        if (!r) return 0;
        if (drop_event(e)) continue;
        return r;
    }
}
static int hook_Wait(void *ev)
{
    for (;;) {
        uint8_t tmp[56];
        void *e = ev ? ev : tmp;
        pad_poll();
        if (take(ev)) return 1;
        if (real_Poll(e)) {
            if (drop_event(e)) continue;
            return 1;
        }
        Sleep(10);
    }
}

static int patch_iat(HMODULE m, const char *dll, const char *fn, void *hook, void **orig)
{
    uint8_t *b = (uint8_t *)m;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew);
    IMAGE_DATA_DIRECTORY *dd = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    IMAGE_IMPORT_DESCRIPTOR *imp = (IMAGE_IMPORT_DESCRIPTOR *)(b + dd->VirtualAddress);
    for (; imp->Name; imp++) {
        IMAGE_THUNK_DATA *ot, *ft;
        if (_stricmp((char *)(b + imp->Name), dll)) continue;
        ot = (IMAGE_THUNK_DATA *)(b + imp->OriginalFirstThunk);
        ft = (IMAGE_THUNK_DATA *)(b + imp->FirstThunk);
        for (; ot->u1.AddressOfData; ot++, ft++) {
            IMAGE_IMPORT_BY_NAME *n;
            DWORD old;
            if (IMAGE_SNAP_BY_ORDINAL(ot->u1.Ordinal)) continue;
            n = (IMAGE_IMPORT_BY_NAME *)(b + ot->u1.AddressOfData);
            if (strcmp((char *)n->Name, fn)) continue;
            VirtualProtect(&ft->u1.Function, 8, PAGE_READWRITE, &old);
            *orig = (void *)ft->u1.Function;
            ft->u1.Function = (ULONG_PTR)hook;
            VirtualProtect(&ft->u1.Function, 8, old, &old);
            return 1;
        }
    }
    return 0;
}

void pad_init(void)
{
    HMODULE exe = GetModuleHandleA(NULL);
#ifdef IVJP_TEST
    {
        HANDLE h = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, sizeof(padstate_t), "IVJP_PAD");
        if (h) g_fake = (padstate_t *)MapViewOfFile(h, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(padstate_t));
    }
#endif
    g_incmd = (const volatile uint8_t *)sym_find("_ZN4game12InGetCommandE");
    g_dir = -1;
    patch_iat(exe, "SDL2.dll", "SDL_PollEvent", (void *)hook_Poll, (void **)&real_Poll);
    patch_iat(exe, "SDL2.dll", "SDL_WaitEvent", (void *)hook_Wait, (void **)&real_Wait);
    dbg("pad: incmd=%p", (void *)g_incmd);
}
