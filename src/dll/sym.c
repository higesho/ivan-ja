/*
 * IVAN.exe（MinGW でビルド）は COFF のシンボル表を持っている。
 * 起動時にファイルから読んで、関数の名前（C++ の mangled name）から場所を引く。
 * 版が変わっても、名前が同じなら同じフックが使える。
 * 公式配布版（attnam.com、32 ビット）も同じ名前で引ける（頭の _ を外して並べる）。
 */
#include <windows.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "ivjp.h"

typedef struct { const char *name; uint32_t rva; } sym_t;
static sym_t *g_syms;
static int g_nsyms;
static uint8_t *g_file;
static uint8_t *g_base;

static int cmp_sym(const void *a, const void *b)
{
    return strcmp(((const sym_t *)a)->name, ((const sym_t *)b)->name);
}

int sym_load(void)
{
    char path[MAX_PATH];
    HANDLE f;
    DWORD size, rd;
    uint32_t pe, symptr, nsym, i, secva[96];
    uint16_t nsec, opt;
    const uint8_t *d, *strtab;

    g_base = (uint8_t *)GetModuleHandleA(NULL);
    GetModuleFileNameA(NULL, path, MAX_PATH);
    f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    size = GetFileSize(f, NULL);
    g_file = (uint8_t *)malloc(size);
    if (!g_file || !ReadFile(f, g_file, size, &rd, NULL) || rd != size) { CloseHandle(f); return 0; }
    CloseHandle(f);
    d = g_file;
    pe = *(uint32_t *)(d + 0x3c);
    if (pe + 24 > size || memcmp(d + pe, "PE\0\0", 4)) return 0;
    nsec = *(uint16_t *)(d + pe + 6);
    symptr = *(uint32_t *)(d + pe + 12);
    nsym = *(uint32_t *)(d + pe + 16);
    opt = *(uint16_t *)(d + pe + 20);
    if (!symptr || !nsym || nsec > 96 || symptr + nsym * 18 > size) return 0;
    for (i = 0; i < nsec; i++) secva[i] = *(uint32_t *)(d + pe + 24 + opt + i * 40 + 12);
    strtab = d + symptr + nsym * 18;
    g_syms = (sym_t *)malloc(sizeof(sym_t) * nsym);
    for (i = 0; i < nsym; i++) {
        const uint8_t *s = d + symptr + i * 18;
        int16_t sec = *(int16_t *)(s + 12);
        uint8_t cls = s[16], naux = s[17];
        if (sec > 0 && sec <= nsec && (cls == 2 || cls == 3)) {
            const char *name;
            static char shortname[64][9];
            if (*(uint32_t *)s == 0) name = (const char *)strtab + *(uint32_t *)(s + 4);
            else {
                /* 8 文字以下の名前は使わない関数ばかりなので、終端だけ作って入れる */
                char *t = (char *)malloc(9);
                memcpy(t, s, 8); t[8] = 0; name = t;
                (void)shortname;
            }
#ifdef _M_IX86
            /* 32 ビット版の MinGW は名前の頭に _ を付ける（_ZN… → __ZN…）。x64 と同じ名前で引けるよう外す */
            if (name[0] == '_') name++;
#endif
            g_syms[g_nsyms].name = name;
            g_syms[g_nsyms].rva = secva[sec - 1] + *(uint32_t *)(s + 8);
            g_nsyms++;
        }
        i += naux;
    }
    qsort(g_syms, g_nsyms, sizeof(sym_t), cmp_sym);
    dbg("symbols: %d", g_nsyms);
    return g_nsyms > 0;
}

void *sym_find(const char *name)
{
    int lo = 0, hi = g_nsyms - 1;
    while (lo <= hi) {
        int m = (lo + hi) / 2, c = strcmp(g_syms[m].name, name);
        if (!c) return g_base + g_syms[m].rva;
        if (c < 0) lo = m + 1; else hi = m - 1;
    }
    dbg("symbol not found: %s", name);
    return NULL;
}

/* addr の次の関数の場所（関数の終わりの目安） */
void *sym_next(void *addr)
{
    uint32_t rva = (uint32_t)((uint8_t *)addr - g_base), best = 0xffffffffu;
    int i;
    for (i = 0; i < g_nsyms; i++)
        if (g_syms[i].rva > rva && g_syms[i].rva < best) best = g_syms[i].rva;
    return best == 0xffffffffu ? addr : g_base + best;
}
