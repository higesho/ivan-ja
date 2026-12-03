/*
 * IVAN 日本語化（winmm.dll）
 *
 * - rawbitmap::Printf / PrintfUnshaded（とその複製 .constprop.N）を差し替え、
 *   文字列を訳してから描く。英字はゲームの関数で、日本語（EUC-JP 2 バイト）は
 *   美咲ゴシック 8x8 を自分で描く。日本語 1 字は 8 ドット（英字 1 字と同じ幅）。
 * - festring::SplitString（折り返し）: 訳してから、日本語の行分けで切る。
 * - msgsystem::AddMessage: 書式と引数から訳を作って控えておく（ゲームには英語の
 *   まま渡す。効果音が英語の文で決まるため）。表示の段階で控えから引く。
 */
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "ivjp.h"
#include "minhook/include/MinHook.h"
#include <intrin.h>

void proxy_init(void);
static HINSTANCE g_self;

/* ---- ゲームの関数 ---- */
typedef int (*vsnprintf_t)(char *, size_t, const char *, va_list);
static vsnprintf_t g_vsnprintf;
typedef void (*Printf_t)(void *self, void *bmp, uint64_t pos, uint32_t color, const char *fmt, ...);
typedef void (*Split3_t)(festring_t *src, festring_t *res, uint32_t len);
typedef int (*SplitV_t)(const festring_t *src, void *vec, uint32_t len, uint32_t marg);
typedef void (*AddMessage_t)(const char *fmt, ...);
typedef festring_t *(THISCALL *Append_t)(festring_t *s, THIS_EDX const char *p, uint32_t n);
typedef void (THISCALL *Erase_t)(festring_t *s, THIS_EDX uint32_t pos, uint32_t n);
static Append_t g_Append;
static Erase_t g_Erase;

/* ---- 字形 ---- */
static const uint8_t *g_font;   /* 94*94*8 */

static int euc_pair(const unsigned char *p)
{
    return p[0] >= 0xa1 && p[0] <= 0xfe && p[1] >= 0xa1 && p[1] <= 0xfe;
}

/* bitmap: Size(v2) @0, Image(packcol16**) は bitmap_head_t（ivjp.h） */
static void put_glyph(void *bmp, int x, int y, const uint8_t *g, uint16_t col)
{
    int sx = ((bitmap_head_t *)bmp)->SizeX, sy = ((bitmap_head_t *)bmp)->SizeY;
    uint16_t **img = ((bitmap_head_t *)bmp)->Image;
    int r, c;
    if (!img) return;
    for (r = 0; r < 8; r++) {
        int yy = y + r;
        uint8_t b = g[r];
        if (!b || yy < 0 || yy >= sy) continue;
        for (c = 0; c < 8; c++) {
            int xx = x + c;
            if ((b >> (7 - c)) & 1 && xx >= 0 && xx < sx) img[yy][xx] = col;
        }
    }
}
static uint16_t shade_of(uint16_t c)
{
    int r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31;
    return (uint16_t)(((r / 3) << 11) | ((g / 3) << 5) | (b / 3));
}

/* 文字列を描く。英字の続きはゲームの Printf（orig）に "%s" で渡す。
 * 日本語は 1 字 8 ドット。2 つ以上続く空白の後は、元の位置（1 バイト 8 ドット）にそろえる（表の桁）。
 * 短い文字列（横の欄の「腕力 10」など）は、空白 1 つでもそろえる。 */
static void draw_mixed(Printf_t orig, void *self, void *bmp, int x0, int y0, uint16_t col, const char *s, int shaded)
{
    const unsigned char *p = (const unsigned char *)s;
    char run[1024];
    int rn = 0, rx = x0;
    int dx = x0;          /* 描く位置 */
    int lx = x0;          /* 元の位置 */
    int spaces = 0;
    int shortl = strlen(s) <= 14;
    uint16_t sh = shade_of(col);
#define FLUSH() do { if (rn) { run[rn] = 0; orig(self, bmp, ((uint64_t)(uint32_t)y0 << 32) | (uint32_t)rx, col, "%s", run); rn = 0; } } while (0)
    while (*p) {
        if (p[1] && euc_pair(p)) {
            const uint8_t *g = g_font + (((p[0] - 0xa1) * 94) + (p[1] - 0xa1)) * 8;
            FLUSH();
            if (shaded) put_glyph(bmp, dx + 1, y0 + 1, g, sh);
            put_glyph(bmp, dx, y0, g, col);
            dx += 8; lx += 16; p += 2; spaces = 0;
            continue;
        }
        if (*p == ' ') {
            spaces++;
            if ((spaces >= 2 || shortl) && dx < lx) {
                /* 表の桁: 元の位置まで進める */
                FLUSH();
                dx = lx;
            }
        } else spaces = 0;
        if (!rn) rx = dx;
        if (rn < (int)sizeof(run) - 1) run[rn++] = (char)*p;
        dx += 8; lx += 8; p++;
    }
    FLUSH();
#undef FLUSH
}

/* 書式と引数から、訳した文字列を作る */
#define MAXARG 16
typedef struct { char spec[32]; char conv; int len; } fspec_t;

/* 書式の % を 1 つ読み、spec に写す。p は % の次。戻り値は読んだ後 */
static const char *read_spec(const char *p, fspec_t *f)
{
    int n = 0;
    f->spec[n++] = '%';
    f->len = 0;
    while (*p && strchr("-+ #0", *p) && n < 20) f->spec[n++] = *p++;
    while (*p && (*p >= '0' && *p <= '9' || *p == '.' || *p == '*') && n < 20) f->spec[n++] = *p++;
    while (*p && strchr("hlLqjzt", *p) && n < 24) {
        if (*p == 'l') f->len++;
        if (*p == 'z' || *p == 'j' || *p == 't' || *p == 'q') f->len = 2;
        f->spec[n++] = *p++;
    }
    if (*p == 'I' && p[1] == '6' && p[2] == '4') { memcpy(f->spec + n, "I64", 3); n += 3; p += 3; f->len = 2; }
    f->conv = *p;
    if (*p) f->spec[n++] = *p++;
    f->spec[n] = 0;
    return p;
}

/* 引数を 1 つずつ文字列にする。文字列の引数は sarg に元のポインタを入れる。戻り値は引数の数（だめなら -1） */
static int split_args(const char *fmt, va_list ap, char args[][256], const char **sarg)
{
    int na = 0;
    const char *p = fmt;
    while (*p) {
        fspec_t f;
        if (*p != '%') { p++; continue; }
        if (p[1] == '%') { p += 2; continue; }
        p = read_spec(p + 1, &f);
        if (strchr(f.spec, '*') || na >= MAXARG) return -1;
        sarg[na] = NULL;
        switch (f.conv) {
        case 's': {
            const char *s = va_arg(ap, const char *);
            if (!s) s = "(null)";
            sarg[na] = s;
            _snprintf(args[na], 255, f.spec, s);
            break;
        }
        case 'd': case 'i': case 'u': case 'x': case 'X': case 'o': case 'c': {
            /* x86 では int は 4 バイト、long long は 8 バイトの枠（x64 はどちらも 8 バイト） */
            if (f.len >= 2) { long long v = va_arg(ap, long long); _snprintf(args[na], 255, f.spec, v); }
            else { int v = va_arg(ap, int); _snprintf(args[na], 255, f.spec, v); }
            break;
        }
        case 'f': case 'F': case 'g': case 'G': case 'e': case 'E': {
            double v = va_arg(ap, double);
            _snprintf(args[na], 255, f.spec, v);
            break;
        }
        case 'p': {
            void *v = va_arg(ap, void *);
            _snprintf(args[na], 255, "%p", v);
            break;
        }
        default: return -1;
        }
        args[na][255] = 0;
        na++;
    }
    return na;
}

/* 書式に、引数（文字列は訳したもの）を入れる */
static void build_with(const char *fmt, char args[][256], const char **sarg, int na, int translate_args, char *out, size_t outsz)
{
    size_t o = 0;
    int ai = 0;
    const char *p = fmt;
    while (*p && o + 1 < outsz) {
        if (*p == '%') {
            fspec_t f;
            if (p[1] == '%') { out[o++] = '%'; p += 2; continue; }
            p = read_spec(p + 1, &f);
            if (ai < na) {
                const char *a = args[ai];
                if (translate_args && sarg[ai]) a = tr_arg(sarg[ai]);
                while (*a && o + 1 < outsz) out[o++] = *a++;
                ai++;
            }
            continue;
        }
        out[o++] = *p++;
    }
    out[o] = 0;
}

/* 型（{0} {1} …）に引数を入れる */
static void fill_tmpl(const char *t, char args[][256], const char **sarg, int na, char *out, size_t outsz)
{
    size_t o = 0;
    while (*t && o + 1 < outsz) {
        if (t[0] == '{' && t[1] >= '0' && t[1] <= '9' && t[2] == '}') {
            int i = t[1] - '0';
            if (i < na) {
                const char *a = sarg[i] ? tr_arg(sarg[i]) : args[i];
                while (*a && o + 1 < outsz) out[o++] = *a++;
            }
            t += 3;
            continue;
        }
        out[o++] = *t++;
    }
    out[o] = 0;
}

/* fmt と ap から表示用の文字列を作る（訳つき） */
static void format_jp(const char *fmt, va_list ap, char *out, size_t outsz, char *eng, size_t engsz)
{
    char args[MAXARG][256];
    const char *sarg[MAXARG];
    va_list a2;
    int na;
    const char *t;
    va_copy(a2, ap);
    g_vsnprintf(eng, engsz, fmt, a2);
    va_end(a2);
    eng[engsz - 1] = 0;
    va_copy(a2, ap);
    na = split_args(fmt, a2, args, sarg);
    va_end(a2);
    if (na < 0) { lstrcpynA(out, tr_text(eng), (int)outsz); return; }
    t = tr_fmt(fmt);
    if (t) { fill_tmpl(t, args, sarg, na, out, outsz); return; }
    t = tr_text(eng);
    if (t != eng && strcmp(t, eng)) { lstrcpynA(out, t, (int)outsz); return; }
    if (!strcmp(fmt, "%s")) { lstrcpynA(out, eng, (int)outsz); return; }
    /* 書式は訳せない: 文字列の引数だけ訳す */
    build_with(fmt, args, sarg, na, 1, out, outsz);
}

/* ---- Printf ---- */
#define NPF 5
static Printf_t g_pf_orig[NPF];
static int g_pf_color[NPF];     /* -1: 引数の色。それ以外: 複製で固定された色 */
static const int g_pf_shaded[NPF] = { 1, 1, 1, 0, 0 };

/* iosystem::Menu（タイトルなどのメニュー）は英語の長さで中央・右に揃える。そこから呼ばれたときは位置を直す */
static uint8_t *g_menu_lo, *g_menu_hi;

/* 描いたときの幅（日本語 1 字 8 ドット、英字 8 ドット） */
static int drawn_width(const char *s)
{
    int w = 0;
    while (*s) {
        if (s[1] && euc_pair((const unsigned char *)s)) s += 2; else s++;
        w += 8;
    }
    return w;
}

/* iosystem::StringQuestion（英字を打つ欄）の入力中の文字列。これを描くときは訳さない */
static festring_t *volatile g_sq_input;

static void pf_common(int k, void *ret, void *self, void *bmp, uint64_t pos, uint32_t color, const char *fmt, va_list ap)
{
    char out[2048], eng[1024];
    uint16_t col = (uint16_t)(g_pf_color[k] >= 0 ? g_pf_color[k] : color);
    int x = (int)(uint32_t)pos;
    if (g_sq_input && fmt[0] == '%' && fmt[1] == 's' && !fmt[2]) {
        va_list a2;
        const char *s0;
        va_copy(a2, ap);
        s0 = va_arg(a2, const char *);
        va_end(a2);
        if (s0 && s0 == g_sq_input->Data) {   /* 打っている英字（「3 bananas」を「バナナ3個」にしない） */
            draw_mixed(g_pf_orig[k], self, bmp, x, (int)(pos >> 32), col, s0, g_pf_shaded[k]);
            return;
        }
    }
    format_jp(fmt, ap, out, sizeof out, eng, sizeof eng);
    if ((uint8_t *)ret >= g_menu_lo && (uint8_t *)ret < g_menu_hi && strcmp(out, eng)) {
        int ew = (int)strlen(eng) * 8, dw = drawn_width(out), sx = ((bitmap_head_t *)bmp)->SizeX;
        if (x + ew == sx - 2) x += ew - dw;          /* 右揃え */
        else if (x > 3) x += (ew - dw) / 2;          /* 中央揃え */
    }
    draw_mixed(g_pf_orig[k], self, bmp, x, (int)(pos >> 32), col, out, g_pf_shaded[k]);
}
#define PF_HOOK(k) static void hk_pf##k(void *self, void *bmp, uint64_t pos, uint32_t color, const char *fmt, ...) \
    { va_list ap; va_start(ap, fmt); pf_common(k, _ReturnAddress(), self, bmp, pos, color, fmt, ap); va_end(ap); }
PF_HOOK(0) PF_HOOK(1) PF_HOOK(2) PF_HOOK(3) PF_HOOK(4)
static void *g_pf_hooks[NPF] = { (void *)hk_pf0, (void *)hk_pf1, (void *)hk_pf2, (void *)hk_pf3, (void *)hk_pf4 };
static const char *g_pf_names[NPF] = {
    "_ZNK9rawbitmap6PrintfEP6bitmap2v2tPKcz",
    "_ZNK9rawbitmap6PrintfEP6bitmap2v2tPKcz.constprop.0",
    "_ZNK9rawbitmap6PrintfEP6bitmap2v2tPKcz.constprop.1",
    "_ZNK9rawbitmap14PrintfUnshadedEP6bitmap2v2tPKcz",
    "_ZNK9rawbitmap14PrintfUnshadedEP6bitmap2v2tPKcz.constprop.0",
};

/* 複製で固定された色を、関数の先頭の命令から読む（最初の mov r32, imm32 で 0x100 でないもの） */
#include "minhook/src/hde/hde64.h"
static int clone_color(const uint8_t *f)
{
    int off = 0, i;
    for (i = 0; i < 24; i++) {
        hde64s h;
        unsigned n = hde64_disasm(f + off, &h);
        if (!n || (h.flags & F_ERROR)) break;
        if (h.opcode >= 0xb8 && h.opcode <= 0xbf && !(h.rex_w) && h.imm.imm32 != 0x100) return (int)(h.imm.imm32 & 0xffff);
        if (h.opcode == 0xe8) break;   /* call（vsnprintf）より前にあるはず */
        off += n;
    }
    return -2;
}

/* ---- 折り返し ---- */
static Split3_t g_split3_orig;
static SplitV_t g_splitv_orig;

static int has_high(const char *s, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++) if ((unsigned char)s[i] >= 0xa1) return 1;
    return 0;
}

/* 行頭に来てはいけない字（EUC の 2 バイト目までで見る） */
static int no_start_euc(const unsigned char *p)
{
    static const char *L = "、。，．・：；？！ーヽヾゝゞ々ぁぃぅぇぉっゃゅょゎァィゥェォッャュョヮヵヶ…‥」』）】〕〉》”’～";
    /* L は UTF-8 のソースなので、EUC に直したものを初回に作る */
    static unsigned char euc[256]; static int n = -1;
    int i;
    if (n < 0) {
        WCHAR w[128]; int wl = MultiByteToWideChar(CP_UTF8, 0, L, -1, w, 128);
        n = WideCharToMultiByte(20932, 0, w, wl - 1, (char *)euc, sizeof euc, NULL, NULL);
        if (n <= 0) n = 0;
    }
    if (p[0] < 0x80) return p[0] == '.' || p[0] == ',' || p[0] == '!' || p[0] == '?' || p[0] == ')' || p[0] == ']' || p[0] == ':' || p[0] == ';' || p[0] == '"' || p[0] == '%';
    for (i = 0; i + 1 < n; i += 2) if (euc[i] == p[0] && euc[i + 1] == p[1]) return 1;
    return 0;
}
static int no_end_euc(const unsigned char *p)
{
    /* 「『（【〔〈《“ */
    static const unsigned char E[] = { 0xa1,0xd6, 0xa1,0xd8, 0xa1,0xca, 0xa1,0xda, 0xa1,0xcc, 0xa1,0xd2, 0xa1,0xd4, 0xa1,0xc8, 0 };
    int i;
    if (p[0] < 0x80) return p[0] == '(' || p[0] == '[';
    for (i = 0; E[i]; i += 2) if (E[i] == p[0] && E[i + 1] == p[1]) return 1;
    return 0;
}

/* 何バイト目で切るか（len 桁に収まる所）。skip: 切った所の空白を捨てるか */
static uint32_t jp_break(const char *s, uint32_t n, uint32_t len, int *skip)
{
    const unsigned char *p = (const unsigned char *)s;
    uint32_t i = 0, col = 0, best = 0, lastsp = 0;
    *skip = 0;
    while (i < n) {
        int w = (i + 1 < n && euc_pair(p + i)) ? 2 : 1;
        if (col + 1 > len) break;
        if (p[i] == ' ') lastsp = i;
        i += w; col++;
        /* i の前で切れるか */
        if (i < n) {
            int prevjp = i >= 2 && euc_pair(p + i - 2) && (w == 2);
            int curjp = i + 1 < n && euc_pair(p + i);
            if ((prevjp || curjp) && p[i] != ' ' && p[i - 1] != ' ') {
                if (!no_start_euc(p + i) && !no_end_euc(p + i - w)) best = i;
            }
        }
    }
    if (i >= n) return n;
    if (lastsp > 0 && lastsp >= best) { *skip = 1; return lastsp; }
    if (best > 0) return best;
    if (lastsp > 0) { *skip = 1; return lastsp; }
    return i ? i : 1;
}

static void hk_split3(festring_t *src, festring_t *res, uint32_t len)
{
    uint32_t pos; int skip;
    if (!src->Size || !has_high(src->Data, src->Size)) { g_split3_orig(src, res, len); return; }
    pos = jp_break(src->Data, src->Size, len, &skip);
    if (pos >= src->Size) {
        g_Append(res, EDX_ARG src->Data, src->Size);
        g_Erase(src, EDX_ARG 0, src->Size);
        return;
    }
    g_Append(res, EDX_ARG src->Data, pos);
    g_Erase(src, EDX_ARG 0, pos + (skip ? 1 : 0));
}

static int hk_splitv(const festring_t *src, void *vec, uint32_t len, uint32_t marg)
{
    char *tmp;
    const char *t;
    festring_t f;
    int r;
    if (!src->Size) return g_splitv_orig(src, vec, len, marg);
    tmp = (char *)malloc(src->Size + 1);
    memcpy(tmp, src->Data, src->Size); tmp[src->Size] = 0;
    t = tmp;
    if (marg > 0 && marg < src->Size) {
        /* 頭（時刻など）を除いて訳す */
        const char *t2 = tr_text(tmp + marg);
        if (t2 != tmp + marg) {
            size_t l = strlen(t2);
            char *c = (char *)malloc(marg + l + 1);
            memcpy(c, tmp, marg); memcpy(c + marg, t2, l + 1);
            free(tmp); tmp = c; t = tmp;
        }
    }
    if (t == tmp && !is_jp_text(tmp)) t = tr_text(tmp);
    if (t == src->Data || (t == tmp && !strcmp(tmp, src->Data))) { free(tmp); return g_splitv_orig(src, vec, len, marg); }
    /* 持ち主のない festring（中身は訳の表かここの tmp）。中で写しを作ってから変えるので安全 */
    f.Data = (char *)t; f.Size = (uint32_t)strlen(t); f.Flags = 0;
    r = g_splitv_orig(&f, vec, len, marg);
    free(tmp);
    return r;
}

/* ---- TextScreen（物語などの全画面の文。行ごとに中央に描く） ---- */
typedef void (*TextScreen_t)(const festring_t *text, uint64_t disp, uint32_t color, uint32_t gkey, uint32_t fade, void *ed);
static TextScreen_t g_ts_orig;

/* 日本語の段落を cols 桁で折り返し、行ごとに中央揃えの補正の空白（日本語の字数ぶん）を頭に付ける */
static char *layout_textscreen(const char *t, uint32_t cols)
{
    size_t n = strlen(t), o = 0, i = 0;
    char *para = (char *)malloc(n + 1);
    char *out = (char *)malloc(n * 3 + 64);
    while (i <= n) {
        /* 段落（空行まで）を集める。段落の中の改行は詰める */
        size_t pn = 0;
        while (i < n && !(t[i] == '\n' && i + 1 < n && t[i + 1] == '\n')) {
            if (t[i] == '\n') {
                int prevjp = pn >= 2 && (unsigned char)para[pn - 1] >= 0xa1;
                int nextjp = i + 1 < n && (unsigned char)t[i + 1] >= 0xa1;
                if (!(prevjp || nextjp) && pn && para[pn - 1] != ' ') para[pn++] = ' ';
            } else para[pn++] = t[i];
            i++;
        }
        /* 折り返す */
        {
            size_t p = 0;
            while (p < pn) {
                int skip; uint32_t b, k, jp = 0;
                b = jp_break(para + p, (uint32_t)(pn - p), cols, &skip);
                for (k = 0; k < b; ) {
                    if (k + 1 < b && euc_pair((const unsigned char *)para + p + k)) { jp++; k += 2; } else k++;
                }
                if (o && out[o - 1] != '\n') out[o++] = '\n';
                memset(out + o, ' ', jp); o += jp;
                memcpy(out + o, para + p, b); o += b;
                p += b + (skip ? 1 : 0);
                while (p < pn && para[p] == ' ') p++;
            }
        }
        if (i >= n) break;
        /* 空行（\n\n...）をそのまま */
        while (i < n && t[i] == '\n') { out[o++] = '\n'; i++; }
        if (o >= 2 && out[o - 1] == '\n' && out[o - 2] != '\n') ;
    }
    out[o] = 0;
    free(para);
    return out;
}

static void hk_textscreen(const festring_t *text, uint64_t disp, uint32_t color, uint32_t gkey, uint32_t fade, void *ed)
{
    char *tmp, *lay;
    const char *t;
    festring_t f;
    if (!text->Size) { g_ts_orig(text, disp, color, gkey, fade, ed); return; }
    tmp = (char *)malloc(text->Size + 1);
    memcpy(tmp, text->Data, text->Size); tmp[text->Size] = 0;
    t = tr_text(tmp);
    if (!is_jp_text(t)) { free(tmp); g_ts_orig(text, disp, color, gkey, fade, ed); return; }
    lay = layout_textscreen(t, 56);
    f.Data = lay; f.Size = (uint32_t)strlen(lay); f.Flags = 0;
    g_ts_orig(&f, disp, color, gkey, fade, ed);
    free(lay); free(tmp);
}

/* ---- メッセージ ---- */
static AddMessage_t g_addmsg_orig;
void tr_stash(const char *eng, const char *jp);

static void hk_addmsg(const char *fmt, ...)
{
    char out[2048], eng[1024];
    va_list ap;
    va_start(ap, fmt);
    format_jp(fmt, ap, out, sizeof out, eng, sizeof eng);
    va_end(ap);
#ifdef IVJP_TEST
    {
        /* 試験版: メッセージの英文と訳を書き出す */
        static FILE *f;
        if (!f) { char p[MAX_PATH]; sprintf(p, "%s\\msg.txt", g_tmpdir); f = fopen(p, "a"); }
        if (f) { fprintf(f, "%s\t%s\n", eng, out); fflush(f); }
    }
#endif
    if (strcmp(out, eng)) {
        /* ゲームは先頭を大文字にし、英字で終わる文には . を足す */
        char e2[1100];
        size_t l;
        tr_stash(eng, out);
        lstrcpynA(e2, eng, 1000);
        if (e2[0] >= 'a' && e2[0] <= 'z') e2[0] -= 32;
        l = strlen(e2);
        if (l && ((e2[l - 1] >= 'a' && e2[l - 1] <= 'z') || (e2[l - 1] >= 'A' && e2[l - 1] <= 'Z'))) { e2[l] = '.'; e2[l + 1] = 0; }
        tr_stash(e2, out);
    }
    g_addmsg_orig("%s", eng);
}

/* ---- 英字を打つ欄（iosystem::StringQuestion）: 入力の festring を控える ---- */
typedef int (*SQ_t)(festring_t *in, const festring_t *topic, uint64_t pos, int color, uint32_t mn, uint32_t mx, int fade, int allowexit, void *handler);
static SQ_t g_sq_orig;
static int hk_sq(festring_t *in, const festring_t *topic, uint64_t pos, int color, uint32_t mn, uint32_t mx, int fade, int allowexit, void *handler)
{
    festring_t *prev = g_sq_input;
    int r;
    g_sq_input = in;
    r = g_sq_orig(in, topic, pos, color, mn, mx, fade, allowexit, handler);
    g_sq_input = prev;
    return r;
}

/* ---- 組み込み ---- */
static int hook(const char *name, void *fn, void **orig)
{
    void *t = sym_find(name);
    if (!t) return 0;
    if (MH_CreateHook(t, fn, orig) != MH_OK) { dbg("hook failed %s", name); return 0; }
    return 1;
}

static const void *res_data(int id, DWORD *len)
{
    HRSRC r = FindResourceA(g_self, MAKEINTRESOURCEA(id), (LPCSTR)RT_RCDATA);
    HGLOBAL h;
    if (!r) return NULL;
    h = LoadResource(g_self, r);
    *len = SizeofResource(g_self, r);
    return h ? LockResource(h) : NULL;
}

/* ---- 一覧の F1 ヘルプ（specialkeys::ConsumeEvent）。中の折り返しは本体に埋め込まれていてフックが効かない。
 *      ここで行ごとに訳し、日本語の行は 78 バイト以内に折り返して渡す ---- */
typedef int (*Consume_t)(int ev, festring_t *fs);
static Consume_t g_consume_orig;

static int kinsoku_head(const unsigned char *p)
{
    static const char *ng[] = { "\xa1\xa3", "\xa1\xa2", "\xa1\xd7", "\xa1\xd9", "\xa1\xcb", "\xa1\xaa", "\xa1\xa9", "\xa1\xbc", NULL }; /* 。、」』）！？ー */
    int i;
    for (i = 0; ng[i]; i++) if (p[0] == (unsigned char)ng[i][0] && p[1] == (unsigned char)ng[i][1]) return 1;
    return 0;
}

static int hk_consume(int ev, festring_t *fs)
{
    if (ev == 4 && fs && fs->Size) {
        char *src = (char *)malloc(fs->Size + 1), *out;
        size_t i = 0, o = 0, n = fs->Size, cap;
        int changed = 0;
        memcpy(src, fs->Data, n); src[n] = 0;
        cap = n * 4 + 256;
        out = (char *)malloc(cap);
        while (i <= n) {
            const char *nl = strchr(src + i, '\n');
            size_t e = nl ? (size_t)(nl - src) : n;
            char save = src[e];
            const char *t;
            src[e] = 0;
            t = tr_text(src + i);
            if (t != src + i) changed = 1;
            if (o + strlen(t) * 2 + 8 > cap) { cap = (o + strlen(t) * 2 + 8) * 2; out = (char *)realloc(out, cap); }
            if (is_jp_text(t)) {
                const unsigned char *p = (const unsigned char *)t;
                size_t col = 0;
                while (*p) {
                    int w = *p >= 0xa1 ? 2 : 1;
                    if (col + w > 78 && !(w == 2 && kinsoku_head(p))) { out[o++] = '\n'; col = 0; }
                    memcpy(out + o, p, w); o += w; p += w; col += w;
                }
            } else { size_t l = strlen(t); memcpy(out + o, t, l); o += l; }
            src[e] = save;
            if (!nl) break;
            out[o++] = '\n';
            i = e + 1;
        }
        if (changed) { g_Erase(fs, EDX_ARG 0, fs->Size); g_Append(fs, EDX_ARG out, (uint32_t)o); }
        free(src); free(out);
    }
    return g_consume_orig(ev, fs);
}

/* ---- 一覧の項目（felist::AddEntry）: 品物・怪物の名前に英語名を添える（text.c の tr_entry_hint） ---- */
typedef void (THISCALL *AddEntry_t)(void *self, THIS_EDX const festring_t *str, int color, uint32_t marg, uint32_t key, int sel);
static AddEntry_t g_addentry_orig;
static void THISCALL hk_addentry(void *self, THIS_EDX const festring_t *str, int color, uint32_t marg, uint32_t key, int sel)
{
    if (key != 0xffff && str && str->Size && str->Size < 512) {   /* 絵の付く項目（品物・怪物）だけ */
        char tmp[512];
        const char *h;
        memcpy(tmp, str->Data, str->Size); tmp[str->Size] = 0;
        h = tr_entry_hint(tmp);
        dbg("ENTRY	%u	%s	%s", key, tmp, h ? h : "-");
        if (h) {
            /* 持ち主のない festring（中身は捨てない h）。一覧はこれを指すか写すかする */
            festring_t f;
            f.Data = (char *)h; f.Size = (uint32_t)strlen(h); f.Flags = 0;
            g_addentry_orig(self, EDX_ARG &f, color, marg, key, sel);
            return;
        }
    }
    g_addentry_orig(self, EDX_ARG str, color, marg, key, sel);
}

static void install(void)
{
    DWORD len;
    int i;
    dbg_init();
    if (!sym_load()) { dbg("no symbols"); return; }
    g_font = (const uint8_t *)res_data(101, &len);
    if (!g_font || len < 94 * 94 * 8) { dbg("no font"); return; }
    {
        const void *d = res_data(102, &len);
        if (!d || !tr_init(d, len)) dbg("no text data");
    }
    g_vsnprintf = (vsnprintf_t)sym_find("__mingw_vsnprintf");
    g_Append = (Append_t)sym_find("_ZN8festring6AppendEPKcm");
    g_Erase = (Erase_t)sym_find("_ZN8festring5EraseEmm");
    if (!g_vsnprintf || !g_Append || !g_Erase) return;
    if (MH_Initialize() != MH_OK) return;
    for (i = 0; i < NPF; i++) {
        void *t = sym_find(g_pf_names[i]);
        g_pf_color[i] = -1;
        if (!t) continue;
        if (strstr(g_pf_names[i], "constprop")) {
            g_pf_color[i] = clone_color((const uint8_t *)t);
            dbg("%s color %x", g_pf_names[i], g_pf_color[i]);
            if (g_pf_color[i] < 0) continue;
        }
        MH_CreateHook(t, g_pf_hooks[i], (void **)&g_pf_orig[i]);
    }
    g_menu_lo = (uint8_t *)sym_find("_ZN8iosystem4MenuESt6vectorIP6bitmapSaIS2_EE2v2RK8festringS8_iS8_S8_b");
    if (g_menu_lo) g_menu_hi = (uint8_t *)sym_next(g_menu_lo);
    hook("_ZN8festring11SplitStringERS_S0_m", (void *)hk_split3, (void **)&g_split3_orig);
    hook("_ZN8festring11SplitStringERKS_RSt6vectorIS_SaIS_EEmm", (void *)hk_splitv, (void **)&g_splitv_orig);
    hook("_ZN9msgsystem10AddMessageEPKcz", (void *)hk_addmsg, (void **)&g_addmsg_orig);
    hook("_ZN8iosystem10TextScreenERK8festring2v2ibbPFvP6bitmapbE", (void *)hk_textscreen, (void **)&g_ts_orig);
    hook("_ZN11specialkeys12ConsumeEventENS_7SKEventER8festring", (void *)hk_consume, (void **)&g_consume_orig);
    hook("_ZN6felist8AddEntryERK8festringijjb", (void *)hk_addentry, (void **)&g_addentry_orig);
    hook("_ZN8iosystem14StringQuestionER8festringRKS0_2v2immbbPFbiS1_E", (void *)hk_sq, (void **)&g_sq_orig);
#ifdef IVJP_TEST
    testio_init();
#endif
    pad_init();     /* testio の後（試験版ではその差し替えの上にかぶせる） */
    MH_EnableHook(MH_ALL_HOOKS);
    dbg("installed");
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID r)
{
    (void)r;
    if (why == DLL_PROCESS_ATTACH) {
        g_self = h;
        DisableThreadLibraryCalls(h);
        proxy_init();
        install();
    }
    return TRUE;
}
