/*
 * 試験用（IVJP_TEST でビルドしたときだけ入る。配布版には入らない）
 * - ウインドウ名を "IVJP TEST" にする（ほかのウインドウと取り違えないため）
 * - 共有メモリ "IVJP_TESTIO" に書かれた入力（キー・文字）を SDL_PollEvent / SDL_WaitEvent から渡す。
 *   本物のキーボード・マウスの入力は捨てる。窓が前面になくても動くよう、フォーカスがあることにする。
 * - 撮影の要求があれば、SDL_RenderPresent のときに graphics::DoubleBuffer（800x600 RGB565）を BMP に書く。
 */
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "ivjp.h"

typedef struct { uint32_t due; uint32_t type; int32_t key; int32_t mod; char text[16]; } tev_t;
typedef struct {
    uint32_t magic; volatile uint32_t wr, rd;
    volatile uint32_t shot_req, shot_done;
    char shot_path[260];
    tev_t ev[256];
} shm_t;
static shm_t *g_shm;

typedef int (*PollEvent_t)(void *);
typedef int (*WaitEvent_t)(void *);
typedef uint32_t (*GetWindowFlags_t)(void *);
typedef void *(*CreateWindow_t)(const char *, int, int, int, int, uint32_t);
typedef void (*RenderPresent_t)(void *);
static PollEvent_t real_Poll;
static WaitEvent_t real_Wait;
static GetWindowFlags_t real_Flags;
static CreateWindow_t real_Create;
static RenderPresent_t real_Present;
static void **g_dbuf;   /* graphics::DoubleBuffer */

static int take_event(void *ev)
{
    uint8_t *e = (uint8_t *)ev;
    tev_t *t;
    if (!g_shm || g_shm->rd == g_shm->wr) return 0;
    t = &g_shm->ev[g_shm->rd & 255];
    if ((int32_t)(GetTickCount() - t->due) < 0) return 0;
    memset(e, 0, 56);
    if (t->type == 1) {                       /* SDL_KEYDOWN 0x300 */
        *(uint32_t *)e = 0x300;
        *(uint32_t *)(e + 4) = GetTickCount();
        *(uint32_t *)(e + 8) = 1;             /* windowID */
        e[12] = 1;                            /* pressed */
        *(int32_t *)(e + 16) = 0;             /* scancode */
        *(int32_t *)(e + 20) = t->key;        /* sym */
        *(uint16_t *)(e + 24) = (uint16_t)t->mod;
    } else if (t->type == 2) {                /* SDL_KEYUP 0x301 */
        *(uint32_t *)e = 0x301;
        *(uint32_t *)(e + 8) = 1;
        *(int32_t *)(e + 20) = t->key;
        *(uint16_t *)(e + 24) = (uint16_t)t->mod;
    } else if (t->type == 3) {                /* SDL_TEXTINPUT 0x303 */
        *(uint32_t *)e = 0x303;
        *(uint32_t *)(e + 8) = 1;
        memcpy(e + 12, t->text, 16);
    }
    g_shm->rd++;
    return 1;
}

static int is_input(uint32_t type)
{
    return (type >= 0x300 && type < 0x500) || (type >= 0x600 && type < 0x700);   /* キー・マウス・パッド */
}

static void dump_bmp(const char *path);
static void check_shot(void)
{
    if (g_shm && g_shm->shot_req != g_shm->shot_done) {
        dump_bmp(g_shm->shot_path);
        g_shm->shot_done = g_shm->shot_req;
    }
}
static int hook_Poll(void *ev)
{
    check_shot();
    for (;;) {
        int r;
        if (ev && take_event(ev)) return 1;
        r = real_Poll(ev);
        if (!r) return 0;
        if (ev && is_input(*(uint32_t *)ev)) continue;
        return r;
    }
}
static int hook_Wait(void *ev)
{
    for (;;) {
        check_shot();
        if (ev && take_event(ev)) return 1;
        if (real_Poll(ev)) {
            if (ev && is_input(*(uint32_t *)ev)) continue;
            return 1;
        }
        Sleep(10);
    }
}
static uint32_t hook_Flags(void *w) { return real_Flags(w) | 0x200 | 0x400; }
static void *hook_Create(const char *t, int x, int y, int w, int h, uint32_t f)
{
    (void)t;
    return real_Create("IVJP TEST", x, y, w, h, f);
}

static void dump_bmp(const char *path)
{
    uint8_t *bmp = g_dbuf ? (uint8_t *)*g_dbuf : NULL;
    int sx, sy, x, y;
    uint16_t **img;
    FILE *f;
    BITMAPFILEHEADER fh; BITMAPINFOHEADER ih;
    if (!bmp) return;
    sx = ((bitmap_head_t *)bmp)->SizeX; sy = ((bitmap_head_t *)bmp)->SizeY;
    img = ((bitmap_head_t *)bmp)->Image;
    f = fopen(path, "wb");
    if (!f) return;
    memset(&fh, 0, sizeof fh); memset(&ih, 0, sizeof ih);
    fh.bfType = 0x4d42; fh.bfOffBits = sizeof fh + sizeof ih; fh.bfSize = fh.bfOffBits + sx * sy * 3;
    ih.biSize = sizeof ih; ih.biWidth = sx; ih.biHeight = -sy; ih.biPlanes = 1; ih.biBitCount = 24;
    fwrite(&fh, sizeof fh, 1, f); fwrite(&ih, sizeof ih, 1, f);
    for (y = 0; y < sy; y++) {
        for (x = 0; x < sx; x++) {
            uint16_t c = img[y][x];
            uint8_t px[3] = { (uint8_t)((c & 31) << 3), (uint8_t)(((c >> 5) & 63) << 2), (uint8_t)(((c >> 11) & 31) << 3) };
            fwrite(px, 3, 1, f);
        }
    }
    fclose(f);
}
static void hook_Present(void *r)
{
    check_shot();
    real_Present(r);
}

/* IAT の差し替え */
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

void testio_init(void)
{
    HANDLE h = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, sizeof(shm_t), "IVJP_TESTIO");
    HMODULE exe = GetModuleHandleA(NULL);
    if (h) g_shm = (shm_t *)MapViewOfFile(h, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(shm_t));
    if (g_shm) { g_shm->magic = 0x4a564949; g_shm->rd = g_shm->wr; g_shm->shot_done = g_shm->shot_req; }
    g_dbuf = (void **)sym_find("_ZN8graphics12DoubleBufferE");
    patch_iat(exe, "SDL2.dll", "SDL_PollEvent", (void *)hook_Poll, (void **)&real_Poll);
    patch_iat(exe, "SDL2.dll", "SDL_WaitEvent", (void *)hook_Wait, (void **)&real_Wait);
    patch_iat(exe, "SDL2.dll", "SDL_GetWindowFlags", (void *)hook_Flags, (void **)&real_Flags);
    patch_iat(exe, "SDL2.dll", "SDL_CreateWindow", (void *)hook_Create, (void **)&real_Create);
    patch_iat(exe, "SDL2.dll", "SDL_RenderPresent", (void *)hook_Present, (void **)&real_Present);
    dbg("testio: shm=%p dbuf=%p", (void *)g_shm, (void *)g_dbuf);
}
