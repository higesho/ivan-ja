/*
 * 訳表を引く。
 *
 * 訳表（リソース 102、tools/make_data.py が作る）:
 *   "IVJ1" u32 nsec, {u32 n, u32 off} * nsec
 *   0 disp  完全一致              {u32 英, u32 日} * n
 *   1 fmt   printf の書式 → 型     {u32 英, u32 日} * n   日は {0} {1} … が穴
 *   2 tmpl  型（英も {0} が穴）    {u32 英, u32 日} * n   "?" で始まる型は穴が全部訳せたときだけ
 *   3 names 名前（文の中でも置き換える）
 *   4 words 名前の部品（型の穴の中、名詞句の中だけ）
 *   5 np    名詞句の部品の種類     {u32 英, u32 種類（"A" 形容詞 "M" 材質 …）}
 *   文字列は NUL 終わり。日本語は EUC-JP。オフセットはデータの先頭から。
 */
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "ivjp.h"

static const uint8_t *D;
static CRITICAL_SECTION g_tcs;

/* ---- ログ（試験版だけ） ---- */
char g_tmpdir[MAX_PATH];
#ifdef IVJP_TEST
static FILE *g_log, *g_miss;
void dbg(const char *fmt, ...)
{
    va_list ap;
    if (!g_log) return;
    va_start(ap, fmt); vfprintf(g_log, fmt, ap); va_end(ap);
    fputc('\n', g_log); fflush(g_log);
}
#endif
void dbg_init(void)
{
    DWORD n = GetTempPathA(MAX_PATH - 32, g_tmpdir);
    if (!n) lstrcpyA(g_tmpdir, ".\\");
    lstrcatA(g_tmpdir, "IVAN_JP");
    CreateDirectoryA(g_tmpdir, NULL);
#ifdef IVJP_TEST
    {
        char p[MAX_PATH];
        sprintf(p, "%s\\ivjp.log", g_tmpdir);
        g_log = fopen(p, "w");
        sprintf(p, "%s\\miss.txt", g_tmpdir);
        g_miss = fopen(p, "a");
    }
#endif
}

/* ---- ハッシュ表 ---- */
static uint32_t fnvn(const char *s, size_t n)
{
    uint32_t h = 2166136261u;
    for (; n; n--, s++) h = (h ^ (uint8_t)*s) * 16777619u;
    return h;
}
static uint32_t fnv(const char *s) { return fnvn(s, strlen(s)); }

typedef struct { const char *k, *v; } kv_t;
typedef struct { kv_t *t; uint32_t mask, n; } dict_t;

static void dict_put(dict_t *d, const char *k, const char *v)
{
    uint32_t h;
    if (!d->t || (d->n + 1) * 2 > d->mask) {
        dict_t o = *d; uint32_t i;
        d->mask = d->t ? d->mask * 2 + 1 : 255;
        d->t = (kv_t *)calloc(d->mask + 1, sizeof(kv_t)); d->n = 0;
        if (o.t) {
            for (i = 0; i <= o.mask; i++) if (o.t[i].k) dict_put(d, o.t[i].k, o.t[i].v);
            free(o.t);
        }
    }
    h = fnv(k) & d->mask;
    while (d->t[h].k) {
        if (!strcmp(d->t[h].k, k)) { d->t[h].v = v; return; }
        h = (h + 1) & d->mask;
    }
    d->t[h].k = k; d->t[h].v = v; d->n++;
}
static const char *dict_getn(const dict_t *d, const char *k, size_t n)
{
    uint32_t h;
    if (!d->t) return NULL;
    h = fnvn(k, n) & d->mask;
    while (d->t[h].k) {
        if (!strncmp(d->t[h].k, k, n) && d->t[h].k[n] == 0) return d->t[h].v;
        h = (h + 1) & d->mask;
    }
    return NULL;
}
static const char *dict_get(const dict_t *d, const char *k) { return dict_getn(d, k, strlen(k)); }

static void dict_load(dict_t *d, uint32_t n, uint32_t off)
{
    const uint32_t *e = (const uint32_t *)(D + off);
    uint32_t i;
    for (i = 0; i < n; i++) dict_put(d, (const char *)D + e[i * 2], (const char *)D + e[i * 2 + 1]);
}

static dict_t g_disp, g_fmt, g_names, g_words, g_np, g_stash;
static uint32_t g_ntmpl; static const uint32_t *g_tmpl;

int tr_init(const void *data, DWORD len)
{
    const uint32_t *h = (const uint32_t *)data;
    D = (const uint8_t *)data;
    if (len < 8 || memcmp(D, "IVJ1", 4) || h[1] < 6) { D = NULL; return 0; }
    InitializeCriticalSection(&g_tcs);
    dict_load(&g_disp, h[2], h[3]);
    dict_load(&g_fmt, h[4], h[5]);
    g_ntmpl = h[6]; g_tmpl = (const uint32_t *)(D + h[7]);
    dict_load(&g_names, h[8], h[9]);
    dict_load(&g_words, h[10], h[11]);
    dict_load(&g_np, h[12], h[13]);
    dbg("data: disp=%u fmt=%u tmpl=%u names=%u words=%u np=%u", h[2], h[4], h[6], h[8], h[10], h[12]);
    return 1;
}

/* ---- 伸びる文字列 ---- */
typedef struct { char *p; size_t n, cap; } sb_t;
static void sb_put(sb_t *b, const char *s, size_t n)
{
    if (b->n + n + 1 > b->cap) {
        b->cap = (b->n + n + 1) * 2 + 64;
        b->p = (char *)realloc(b->p, b->cap);
    }
    memcpy(b->p + b->n, s, n); b->n += n; b->p[b->n] = 0;
}
static void sb_puts(sb_t *b, const char *s) { sb_put(b, s, strlen(s)); }

/* ---- 判定 ---- */
static int is_word(unsigned char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '\'' || c == '-'; }
static int is_alpha(unsigned char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }
int is_jp_text(const char *s) { for (; *s; s++) if ((uint8_t)*s >= 0xa1) return 1; return 0; }
static int has_jpn(const char *s, size_t n) { size_t i; for (i = 0; i < n; i++) if ((uint8_t)s[i] >= 0xa1) return 1; return 0; }
static int has_english(const char *s)
{
    int run = 0;
    for (; *s; s++) {
        if (is_alpha((unsigned char)*s)) { if (++run >= 2) return 1; }
        else run = 0;
    }
    return 0;
}
/* 全角の（…）の中を除いて英語があるか（一覧で名前に添えた英語名は訳さない） */
static int has_english_out(const char *s)
{
    int run = 0, in = 0;
    for (; *s; s++) {
        const unsigned char *u = (const unsigned char *)s;
        if (u[0] == 0xa1 && u[1] == 0xca) { in++; s++; run = 0; continue; }
        if (u[0] == 0xa1 && u[1] == 0xcb) { if (in) in--; s++; run = 0; continue; }
        if (u[0] >= 0xa1 && u[1]) { s++; run = 0; continue; }
        if (in) continue;
        if (is_alpha(u[0])) { if (++run >= 2) return 1; }
        else run = 0;
    }
    return 0;
}

static char *tr_core(const char *s, size_t n, int depth, int words);
char *np_translate(const char *s, size_t n, int depth);

static char *dupn(const char *s, size_t n) { char *r = (char *)malloc(n + 1); memcpy(r, s, n); r[n] = 0; return r; }
/* s[0..n) に "  " があるか */
static int has_2sp(const char *s, size_t n) { size_t i; for (i = 0; i + 1 < n; i++) if (s[i] == ' ' && s[i + 1] == ' ') return 1; return 0; }

/* 型を当てはめる */
/* 型と文を突き合わせる。途中の文字どおりの部分は、先に見つかった所から順に試す（後戻りあり） */
typedef struct {
    const char *v, *se;
    const char *cap_s[10]; size_t cap_n[10]; int ncap;
    int strict, depth;
} tm_t;

static char *tm_build(tm_t *t)
{
    int c2;
    sb_t b = {0};
    const char *vp = t->v;
    int bad = 0;
    /* 穴の中に文の切れ目があれば、この型ではない（文ごとに訳し直す） */
    for (c2 = 0; c2 < t->ncap; c2++) {
        size_t q;
        for (q = 0; q + 2 < t->cap_n[c2]; q++) {
            const char *z = t->cap_s[c2] + q;
            if ((z[0] == '.' || z[0] == '!' || z[0] == '?') && z[1] == ' ' && ((z[2] >= 'A' && z[2] <= 'Z') || z[2] == '"')) return NULL;
        }
    }
    while (*vp) {
        /* {=N}: 穴の中身を訳さずにそのまま（一覧の絞り込みの文字列など、打った英字） */
        if (vp[0] == '{' && vp[1] == '=' && vp[2] >= '0' && vp[2] <= '9' && vp[3] == '}' && vp[2] - '0' < t->ncap) {
            sb_put(&b, t->cap_s[vp[2] - '0'], t->cap_n[vp[2] - '0']);
            vp += 4;
            continue;
        }
        if (vp[0] == '{' && vp[1] >= '0' && vp[1] <= '9' && vp[2] == '}' && vp[1] - '0' < t->ncap) {
            int idx = vp[1] - '0';
            char *c = np_translate(t->cap_s[idx], t->cap_n[idx], t->depth + 1);
            if (!c) c = tr_core(t->cap_s[idx], t->cap_n[idx], t->depth + 1, 1);
            /* strict 1（"?"）: どの穴にも英語を残さない。2（"!"）: {0}（人の名前）以外は残さない */
            if (t->strict == 1 || (t->strict == 2 && idx > 0)) {
                if (c) { if (has_english(c)) bad = 1; }
                else { char *raw = dupn(t->cap_s[idx], t->cap_n[idx]); if (has_english(raw)) bad = 1; free(raw); }
            }
            if (c) { sb_puts(&b, c); free(c); } else sb_put(&b, t->cap_s[idx], t->cap_n[idx]);
            if (bad) break;
            vp += 3;
        } else sb_put(&b, vp++, 1);
    }
    if (bad) { free(b.p); return NULL; }
    if (!b.p) sb_put(&b, "", 0);
    return b.p;
}

static char *tm_match(tm_t *t, const char *kp, const char *sp, int *tries)
{
    while (*kp) {
        if (kp[0] == '{' && kp[1] >= '0' && kp[1] <= '9' && kp[2] == '}') {
            const char *lit = kp + 3, *q;
            size_t ll = 0;
            int idx = kp[1] - '0';
            while (lit[ll] && !(lit[ll] == '{' && lit[ll + 1] >= '0' && lit[ll + 1] <= '9' && lit[ll + 2] == '}')) ll++;
            if (ll == 0) {
                if (lit[0] || t->se == sp) return NULL;
                t->cap_s[idx] = sp; t->cap_n[idx] = t->se - sp; if (idx + 1 > t->ncap) t->ncap = idx + 1;
                return tm_build(t);
            }
            if (!lit[ll]) {
                if ((size_t)(t->se - sp) < ll || memcmp(t->se - ll, lit, ll)) return NULL;
                q = t->se - ll;
                if (q == sp) return NULL;
                t->cap_s[idx] = sp; t->cap_n[idx] = q - sp; if (idx + 1 > t->ncap) t->ncap = idx + 1;
                return tm_build(t);
            }
            for (q = sp + 1; q + ll <= t->se && *tries > 0; q++) {
                char *r;
                if (memcmp(q, lit, ll)) continue;
                (*tries)--;
                t->cap_s[idx] = sp; t->cap_n[idx] = q - sp; if (idx + 1 > t->ncap) t->ncap = idx + 1;
                r = tm_match(t, lit + ll, q + ll, tries);
                if (r) return r;
            }
            return NULL;
        }
        if (sp >= t->se || *sp != *kp) return NULL;
        sp++; kp++;
    }
    return sp == t->se ? tm_build(t) : NULL;
}

static char *try_tmpl(const char *s, size_t n, int depth)
{
    uint32_t i;
    for (i = 0; i < g_ntmpl; i++) {
        const char *k = (const char *)D + g_tmpl[i * 2], *v = (const char *)D + g_tmpl[i * 2 + 1];
        tm_t t;
        char *r;
        int tries = 6;
        t.strict = 0;
        if (*k == '?') { t.strict = 1; k++; }
        else if (*k == '!') { t.strict = 2; k++; }
        /* 先頭の文字どおりの部分で早めに外す */
        if (k[0] != '{' && (*s != *k)) continue;
        t.v = v; t.se = s + n; t.ncap = 0; t.depth = depth;
        r = tm_match(&t, k, s, &tries);
        if (r) return r;
    }
    return NULL;
}

/* 文の中の名前を置き換える（語の切れ目で、長い名前から） */
static char *subst_names(const char *s, size_t n, int words)
{
    sb_t b = {0};
    size_t i = 0;
    int changed = 0;
    while (i < n) {
        /* 全角の（…）の中（一覧で添えた英語名）はそのまま */
        if (i + 1 < n && (uint8_t)s[i] == 0xa1 && (uint8_t)s[i + 1] == 0xca) {
            size_t j = i + 2;
            while (j + 1 < n && !((uint8_t)s[j] == 0xa1 && (uint8_t)s[j + 1] == 0xcb)) j += ((uint8_t)s[j] >= 0xa1) ? 2 : 1;
            j = j + 1 < n ? j + 2 : n;
            sb_put(&b, s + i, j - i); i = j;
            continue;
        }
        if ((uint8_t)s[i] >= 0xa1 && i + 1 < n) { sb_put(&b, s + i, 2); i += 2; continue; }
        if (is_word((unsigned char)s[i]) && (i == 0 || !is_word((unsigned char)s[i - 1]))) {
            size_t ends[6]; int ne = 0, w;
            size_t j = i;
            while (ne < 6 && j < n) {
                while (j < n && is_word((unsigned char)s[j])) j++;
                ends[ne++] = j;
                if (j >= n || s[j] != ' ') break;
                j++;
                if (j >= n || !is_word((unsigned char)s[j])) break;
            }
            for (w = ne - 1; w >= 0; w--) {
                size_t L = ends[w] - i;
                const char *v = dict_getn(&g_names, s + i, L);
                if (!v && words) v = dict_getn(&g_words, s + i, L);
                if (v) { sb_puts(&b, v); i = ends[w]; changed = 1; break; }
            }
            if (w >= 0) continue;
            sb_put(&b, s + i, ends[0] - i); i = ends[0];
            continue;
        }
        sb_put(&b, s + i, 1); i++;
    }
    if (!changed) { free(b.p); return NULL; }
    return b.p;
}

static const char *lookup(const char *s, size_t n, int words)
{
    const char *v = dict_getn(&g_stash, s, n);
    if (!v) v = dict_getn(&g_disp, s, n);
    if (!v) v = dict_getn(&g_names, s, n);
    if (!v && words) v = dict_getn(&g_words, s, n);
    return v;
}

/* s[0..n) を訳す。訳せなければ NULL */
static char *tr_core(const char *s, size_t n, int depth, int words)
{
    const char *v;
    char *r;
    if (n == 0) return NULL;
    v = lookup(s, n, words);
    if (v) return _strdup(v);
    if (depth > 4) return NULL;
    /* 前後の空白・改行は外して訳す */
    {
        size_t a = 0, z = n;
        while (a < z && (s[a] == ' ' || s[a] == '\n' || s[a] == '\r')) a++;
        while (z > a && (s[z - 1] == ' ' || s[z - 1] == '\n' || s[z - 1] == '\r')) z--;
        if ((a > 0 || z < n) && z > a) {
            char *c = tr_core(s + a, z - a, depth + 1, words);
            if (c) {
                sb_t b = {0};
                sb_put(&b, s, a); sb_puts(&b, c); sb_put(&b, s + z, n - z); free(c);
                return b.p;
            }
            return NULL;
        }
    }
    /* 先頭が大文字に直されただけ（"The goblin" など） */
    if (s[0] >= 'A' && s[0] <= 'Z') {
        char *t = dupn(s, n);
        t[0] += 32;
        v = lookup(t, n, words);
        free(t);
        if (v) return _strdup(v);
    }
    /* 品物の一覧の後ろの " [287g, DAM 3-6, extremely accurate, …]" は先に外す。中身は ", " ごとに訳す */
    if (n > 5 && s[n - 1] == ']') {
        size_t k = n - 1;
        while (k > 0 && s[k] != '[') k--;
        if (k > 1 && s[k - 1] == ' ' && s[k + 1] >= '0' && s[k + 1] <= '9') {
            char *l = tr_core(s, k - 1, depth + 1, words);
            sb_t b = {0};
            size_t i = k + 1, e;
            int changed = l != NULL;
            if (l) { sb_puts(&b, l); free(l); } else sb_put(&b, s, k - 1);
            sb_put(&b, " [", 2);
            while (i < n - 1) {
                char *c;
                for (e = i; e < n - 1 && !(s[e] == ',' && s[e + 1] == ' '); e++) ;
                c = (s[i] >= '0' && s[i] <= '9') ? NULL : tr_core(s + i, e - i, depth + 1, 0);
                if (c) { sb_puts(&b, c); free(c); changed = 1; } else sb_put(&b, s + i, e - i);
                if (e < n - 1) sb_put(&b, ", ", 2);
                i = e + 2;
            }
            sb_put(&b, "]", 1);
            if (changed) return b.p;
            free(b.p);
        }
    }
    /* 一覧の頭の "A: " も先に外す（名前の組み立てに混ざらないように） */
    if (n > 3 && ((s[0] >= 'A' && s[0] <= 'Z') || (s[0] >= 'a' && s[0] <= 'z') || (s[0] >= '0' && s[0] <= '9')) && s[1] == ':' && s[2] == ' ') {
        char *c = tr_core(s + 3, n - 3, depth + 1, 1);
        if (c) {
            sb_t b = {0};
            sb_put(&b, s, 3); sb_puts(&b, c); free(c);
            return b.p;
        }
    }
    r = try_tmpl(s, n, depth);
    if (r) return r;
    r = np_translate(s, n, depth);
    if (r) return r;
    /* 表の行（2 つ以上の空白で区切られた欄）は欄ごとに訳す */
    if (has_2sp(s, n)) {
        sb_t b = {0};
        size_t i = 0; int changed = 0;
        while (i < n) {
            size_t e = i;
            while (e < n && !(s[e] == ' ' && e + 1 < n && s[e + 1] == ' ')) e++;
            if (e > i) {
                char *c = tr_core(s + i, e - i, depth + 1, words);
                if (c) { sb_puts(&b, c); free(c); changed = 1; } else sb_put(&b, s + i, e - i);
            }
            i = e;
            while (i < n && s[i] == ' ') i++;
            /* 次の欄は元と同じ桁（バイト数）から。訳が長ければ空白 2 つ */
            if (i >= n) { size_t k; for (k = e; k < n; k++) sb_put(&b, " ", 1); }
            else if (b.n + 2 <= i) { while (b.n < i) sb_put(&b, " ", 1); }
            else sb_put(&b, "  ", 2);
        }
        if (changed) return b.p;
        free(b.p);
    }
    /* 一覧の頭の "A: " と、後ろの " [200g]" ":" は残して訳す */
    {
        size_t a = 0, z = n;
        if (n > 3 && ((s[0] >= 'A' && s[0] <= 'Z') || (s[0] >= 'a' && s[0] <= 'z') || (s[0] >= '0' && s[0] <= '9')) && s[1] == ':' && s[2] == ' ') a = 3;
        if (z > a + 2 && s[z - 1] == ']') {
            size_t k = z - 1;
            while (k > a && s[k] != '[') k--;
            if (k > a && s[k - 1] == ' ') z = k - 1;
        }
        if (z > a + 1 && s[z - 1] == ':') z--;
        if (a > 0 || z < n) {
            char *c = tr_core(s + a, z - a, depth + 1, 1);
            if (c) {
                sb_t b = {0};
                sb_put(&b, s, a); sb_puts(&b, c); sb_put(&b, s + z, n - z); free(c);
                return b.p;
            }
        }
    }
    /* 改行で区切られていれば、行ごとに訳す */
    if (memchr(s, '\n', n)) {
        sb_t b = {0};
        size_t i = 0; int changed = 0;
        while (i <= n) {
            const char *nl = (const char *)memchr(s + i, '\n', n - i);
            size_t e = nl ? (size_t)(nl - s) : n;
            char *c = e > i ? tr_core(s + i, e - i, depth + 1, words) : NULL;
            if (c) { sb_puts(&b, c); free(c); changed = 1; } else sb_put(&b, s + i, e - i);
            if (!nl) break;
            sb_put(&b, "\n", 1); i = e + 1;
        }
        if (changed) return b.p;
        free(b.p);
    }
    /* 文の切れ目で分けて、文ごとに訳す。続く 2〜4 文で 1 つの型（"Death message: {0}. Score: {1}." など）なら、まとめて訳す */
    {
        size_t i, bs[65], ss[65]; int nb = 0, j, changed = 0;
        sb_t b = {0};
        ss[0] = 0;
        for (i = 0; i + 2 < n && nb < 63; i++) {
            if ((s[i] == '.' || s[i] == '!' || s[i] == '?' || (s[i] == '"' && i > 0 && strchr(".!?", s[i - 1]))) && s[i + 1] == ' ' &&
                ((s[i + 2] >= 'A' && s[i + 2] <= 'Z') || s[i + 2] == '"' || (uint8_t)s[i + 2] >= 0xa1)) {
                bs[nb] = i + 1; nb++; ss[nb] = i + 2;
            }
        }
        bs[nb] = n;
        if (nb) {
            for (j = 0; j <= nb; ) {
                int k, used = 0;
                char *c = NULL;
                for (k = (j + 3 < nb ? j + 3 : nb); k > j && !c; k--) {
                    const char *p = s + ss[j]; size_t m = bs[k] - ss[j];
                    const char *v = lookup(p, m, words);
                    if (v) c = _strdup(v); else c = try_tmpl(p, m, depth + 1);
                    if (c) used = k - j + 1;
                }
                if (!c) { c = tr_core(s + ss[j], bs[j] - ss[j], depth + 1, words); used = 1; }
                if (c) { sb_puts(&b, c); free(c); changed = 1; }
                else { sb_put(&b, s + ss[j], bs[j] - ss[j]); if (j < nb) sb_put(&b, " ", 1); }
                j += used;
            }
            if (changed) return b.p;
        }
        free(b.p);
    }
    /* "右手の武器: -" のような「項目: 値」 */
    {
        const char *c = NULL; size_t i;
        for (i = 1; i + 2 < n; i++) if (s[i] == ':' && s[i + 1] == ' ') { c = s + i; break; }
        if (c && n < 80) {
            size_t a = c - s;
            char *l = tr_core(s, a, depth + 1, 1);
            char *r = tr_core(s + a + 2, n - a - 2, depth + 1, 1);
            if (l || r) {
                sb_t b = {0};
                if (l) sb_puts(&b, l); else sb_put(&b, s, a);
                sb_put(&b, ": ", 2);
                /* 装備の一覧は "right hand wielded:" を 20 桁に詰めた欄（空白 1 つ）。ほかの行と同じ桁に揃える */
                if (a + 2 == 20) while (b.n < 20) sb_put(&b, " ", 1);
                if (r) sb_puts(&b, r); else sb_put(&b, s + a + 2, n - a - 2);
                free(l); free(r);
                if (words || !has_english(b.p)) return b.p;
                free(b.p);
            }
        }
    }
    if (words) return subst_names(s, n, 1);
    r = subst_names(s, n, 1);
    if (r && !has_english(r)) return r;
    free(r);
    return NULL;
}

/* ---- 名詞句 ----
 * IVAN の名前は id::AddName などで組み立てられる:
 *   [the|a|an] [N] [錆び・焦げ・状態] [形容詞] [材質] 名前 [後置 of …] [(on fire)] [covered with 液体] [+N] [inscribed 刻印]
 *   死体 "corpse of a goblin"、容器 "bottle full of water"、名付き "Ivan the communist" など。
 * 冠詞・数・つなぎの語で分け、部品は表（names/words と np の種類）で引いて日本語の順に組み直す。
 * つなぎの訳は words の "#…" の型（{X} 頭の名詞 {Y} 付く方 {N} 数）。
 */
static const char *np_lookup(const char *s, size_t n)
{
    const char *v = dict_getn(&g_names, s, n);
    if (!v) v = dict_getn(&g_words, s, n);
    if (!v) v = dict_getn(&g_disp, s, n);
    return v;
}

/* EUC の最後の字がひらがなか */
static int ends_hira(const char *s)
{
    size_t n = strlen(s);
    return n >= 2 && (uint8_t)s[n - 2] == 0xa4;
}

/* 英語の部品を前から最長一致で読み、日本語を並べる。*kind に頭の名詞の種類。
 * 並び: 前の部品（形容詞・材質…）＋ 後置（"of fire" → 「炎の」）＋ 頭の名詞（後置を除いた最後の部品） */
static char *np_parts(const char *s, size_t n, char *kind_out)
{
    const char *tv[16]; char tk[16];
    int nt = 0, last = -1, k;
    sb_t r = {0};
    size_t i = 0;
    while (i < n) {
        size_t ends[8]; int ne = 0, w;
        size_t j = i;
        while (ne < 8 && j <= n) {
            while (j < n && s[j] != ' ') j++;
            ends[ne++] = j;
            if (j >= n) break;
            j++;
        }
        /* 途中の冠詞は読み飛ばす */
        if ((ends[0] - i == 1 && s[i] == 'a') || (ends[0] - i == 2 && !memcmp(s + i, "an", 2)) || (ends[0] - i == 3 && !memcmp(s + i, "the", 3))) {
            if (ends[0] < n) { i = ends[0] + 1; continue; }
        }
        for (w = ne - 1; w >= 0; w--) {
            size_t L = ends[w] - i;
            const char *v = np_lookup(s + i, L);
            if (v) {
                const char *kind = dict_getn(&g_np, s + i, L);
                if (nt >= 16) return NULL;
                tv[nt] = v; tk[nt] = kind ? kind[0] : 0;
                if (tk[nt] != 'P') last = nt;
                nt++;
                i = ends[w] < n ? ends[w] + 1 : n;
                break;
            }
        }
        if (w < 0) return NULL;
    }
    if (!nt) return NULL;
    if (last < 0) last = nt - 1;
    for (k = 0; k < nt; k++) {
        if (k == last || tk[k] == 'P') continue;
        sb_puts(&r, tv[k]);
        /* 形容詞でない部品（材質・名前）には「の」を付ける */
        if (*tv[k] && tk[k] != 'A' && !ends_hira(tv[k])) sb_puts(&r, "\xa4\xce");
    }
    for (k = 0; k < nt; k++) if (k != last && tk[k] == 'P') sb_puts(&r, tv[k]);
    sb_puts(&r, tv[last]);
    if (kind_out) *kind_out = tk[last];
    if (!r.p) sb_put(&r, "", 0);
    return r.p;
}

/* 型（{X} {Y} {N}）に入れる */
static char *np_fill(const char *key, const char *x, const char *y, const char *num)
{
    const char *t = dict_get(&g_words, key);
    sb_t b = {0};
    if (!t) return NULL;
    while (*t) {
        if (t[0] == '{' && t[2] == '}' && (t[1] == 'X' || t[1] == 'Y' || t[1] == 'N')) {
            const char *v = t[1] == 'X' ? x : t[1] == 'Y' ? y : num;
            if (v) sb_puts(&b, v);
            t += 3;
        } else sb_put(&b, t++, 1);
    }
    if (!b.p) sb_put(&b, "", 0);
    return b.p;
}

static char *np_core(const char *s, size_t n, int depth);

enum { C_FIRST = 1, C_RAWY = 2, C_CAPX = 4, C_PRE = 8, C_SUF = 16 };
static const struct { const char *sep, *key; int how; } CONN[] = {
    { " inscribed ", "#inscribed", C_FIRST | C_RAWY },
    { " named ", "#named", C_FIRST | C_RAWY },
    { " polymorphed into ", "#polymorphed", C_FIRST },
    { " covered with ", "#covered", C_FIRST },
    { " with just a little bit of ", "#little", C_FIRST },
    { " with a bit of ", "#bit", C_FIRST },
    { " with some ", "#some", C_FIRST },
    { " half full of ", "#half", C_FIRST },
    { " well filled with ", "#well", C_FIRST },
    { " almost full of ", "#almost", C_FIRST },
    { " full of ", "#full", C_FIRST },
    { " (on fire)", "#onfire", C_SUF },
    { "relation of ", "#relation", C_PRE },
    { "differences of ", "#differences", C_PRE },
    { "similarities of ", "#similarities", C_PRE },
    { "your ", "#your", C_PRE },
    { "Your ", "#your", C_PRE },
    { "his ", "#his", C_PRE },
    { "her ", "#his", C_PRE },
    { "its ", "#his", C_PRE },
    { "their ", "#his", C_PRE },
    { " the ", "#the", C_CAPX },
    { ", and ", "#and", 0 },
    { " and ", "#and", 0 },
    { ", ", "#comma", 0 },
    { " of ", "#of", 0 },
    { " with ", "#with", 0 },
    { " on ", "#on", 0 },
    { "'s ", "#poss", 0 },
};

/* strong: 1 なら決まった形のつなぎ（部品読みより先）、0 なら of / with などの一般のつなぎ */
static char *np_try_conn(const char *s, size_t n, int depth, int strong)
{
    size_t c;
    for (c = 0; c < sizeof(CONN) / sizeof(CONN[0]); c++) {
        const char *sep = CONN[c].sep;
        size_t sl = strlen(sep), p;
        int how = CONN[c].how;
        if (!!strong != !!how) continue;
        if (!dict_get(&g_words, CONN[c].key)) continue;
        if (how & C_PRE) {
            if (n > sl && !memcmp(s, sep, sl)) {
                char *y = np_core(s + sl, n - sl, depth + 1), *r;
                if (!y) continue;
                r = np_fill(CONN[c].key, y, y, NULL); free(y); return r;
            }
            continue;
        }
        if (how & C_SUF) {
            if (n > sl && !memcmp(s + n - sl, sep, sl)) {
                char *x = np_core(s, n - sl, depth + 1), *r;
                if (!x) continue;
                r = np_fill(CONN[c].key, x, x, NULL); free(x); return r;
            }
            continue;
        }
        for (p = 1; p + sl < n; p++) {
            char *x, *y, *r;
            if (memcmp(s + p, sep, sl)) continue;
            if ((how & C_CAPX) && !(s[0] >= 'A' && s[0] <= 'Z')) break;
            x = np_core(s, p, depth + 1);
            if (!x && (how & C_CAPX) && p < 40 && !memchr(s, ',', p)) x = dupn(s, p);
            if (!x) { if (how & C_FIRST) break; continue; }
            y = np_core(s + p + sl, n - p - sl, depth + 1);
            if (!y && (how & C_RAWY)) y = dupn(s + p + sl, n - p - sl);
            if (!y) { free(x); if (how & C_FIRST) break; continue; }
            r = np_fill(CONN[c].key, x, y, NULL);
            free(x); free(y);
            return r;
        }
    }
    return NULL;
}

static char *np_core(const char *s, size_t n, int depth)
{
    const char *v;
    size_t a = 0;
    char num[32] = "", kind = 0;
    char *body;
    if (n == 0 || n > 240 || depth > 8 || has_jpn(s, n)) return NULL;
    v = np_lookup(s, n);
    if (v) return _strdup(v);
    /* 強化値 " +3" " -1" */
    {
        size_t e = n;
        while (e > 0 && s[e - 1] >= '0' && s[e - 1] <= '9') e--;
        if (e < n && e >= 3 && (s[e - 1] == '+' || s[e - 1] == '-') && s[e - 2] == ' ') {
            char *x = np_core(s, e - 2, depth + 1);
            if (x) {
                sb_t r = {0};
                sb_puts(&r, x); sb_put(&r, s + e - 1, n - e + 1); free(x);
                return r.p;
            }
        }
    }
    /* 冠詞 */
    if (n > 4 && !_strnicmp(s, "the ", 4)) a = 4;
    else if (n > 3 && !_strnicmp(s, "an ", 3)) a = 3;
    else if (n > 2 && !_strnicmp(s, "a ", 2)) a = 2;
    /* 数（"2 bananas" "the 3 goblins"） */
    if (a < n && s[a] >= '0' && s[a] <= '9') {
        size_t b = a, k = 0;
        while (b < n && s[b] >= '0' && s[b] <= '9' && k < 20) num[k++] = s[b++];
        num[k] = 0;
        if (b < n && s[b] == ' ') a = b + 1; else num[0] = 0;
    }
    if (a >= n) return NULL;
    v = np_lookup(s + a, n - a);
    if (v) {
        const char *k = dict_getn(&g_np, s + a, n - a);
        kind = k ? k[0] : 0;
        body = _strdup(v);
    } else {
        body = np_try_conn(s + a, n - a, depth, 1);
        if (!body) body = np_parts(s + a, n - a, &kind);
        if (!body) body = np_try_conn(s + a, n - a, depth, 0);
    }
    if (!body) return NULL;
    if (num[0]) {
        char *r = np_fill(kind == 'C' ? "#count_c" : "#count", body, NULL, num);
        if (r) { free(body); return r; }
    }
    return body;
}

char *np_translate(const char *s, size_t n, int depth)
{
    return np_core(s, n, depth);
}

/* ---- 結果の覚え（2 世代） ---- */
typedef struct { char *k; char *v; } cent_t;
typedef struct { cent_t *t; uint32_t mask, n; } cache_t;
static cache_t g_c[2][2];

static void cache_free(cache_t *c)
{
    uint32_t i;
    if (!c->t) return;
    for (i = 0; i <= c->mask; i++) if (c->t[i].k) { free(c->t[i].k); free(c->t[i].v); }
    free(c->t); c->t = NULL; c->n = 0;
}
static cent_t *cache_slot(int kind, const char *s, int *found)
{
    cache_t *c = &g_c[kind][0];
    uint32_t h;
    if (!c->t || c->n * 2 > c->mask) {
        if (c->t && c->mask >= 65535) {
            cache_free(&g_c[kind][1]);
            g_c[kind][1] = *c; c->t = NULL;
        }
        if (!c->t) { c->mask = 4095; c->n = 0; c->t = (cent_t *)calloc(c->mask + 1, sizeof(cent_t)); }
        else {
            cache_t o = *c; uint32_t i;
            c->mask = c->mask * 2 + 1; c->n = 0; c->t = (cent_t *)calloc(c->mask + 1, sizeof(cent_t));
            for (i = 0; i <= o.mask; i++) if (o.t[i].k) {
                uint32_t x = fnv(o.t[i].k) & c->mask;
                while (c->t[x].k) x = (x + 1) & c->mask;
                c->t[x] = o.t[i]; c->n++;
            }
            free(o.t);
        }
    }
    h = fnv(s) & c->mask;
    while (c->t[h].k) {
        if (!strcmp(c->t[h].k, s)) { *found = 1; return &c->t[h]; }
        h = (h + 1) & c->mask;
    }
    /* 古い世代にあれば写す */
    {
        cache_t *o = &g_c[kind][1];
        if (o->t) {
            uint32_t x = fnv(s) & o->mask;
            while (o->t[x].k) {
                if (!strcmp(o->t[x].k, s)) {
                    c->t[h].k = _strdup(s); c->t[h].v = o->t[x].v ? _strdup(o->t[x].v) : NULL; c->n++;
                    *found = 1; return &c->t[h];
                }
                x = (x + 1) & o->mask;
            }
        }
    }
    *found = 0;
    c->t[h].k = _strdup(s); c->t[h].v = NULL; c->n++;
    return &c->t[h];
}

/* 訳した結果は覚えの中にある。覚えは 2 世代残るので、呼んだ側が使い終わるまでは消えない */
static const char *tr_cached(int kind, const char *s)
{
    cent_t *e; int found; const char *r;
    if (!D || !*s) return s;
    if (is_jp_text(s) && !has_english_out(s)) return s;
    EnterCriticalSection(&g_tcs);
    e = cache_slot(kind, s, &found);
    if (!found) {
        size_t n = strlen(s);
        if (kind == 1) {
            e->v = np_translate(s, n, 0);
            if (!e->v) e->v = tr_core(s, n, 0, 1);
        } else if (is_jp_text(s)) e->v = subst_names(s, n, 0);
        else e->v = tr_core(s, n, 0, 0);
#ifdef IVJP_TEST
        if (!e->v && g_miss && has_english(s)) { fprintf(g_miss, "%s\t%s\n", kind ? "ARG" : "MISS", s); fflush(g_miss); }
#endif
    }
    r = e->v ? e->v : s;
    LeaveCriticalSection(&g_tcs);
    return r;
}
const char *tr_text(const char *s) { return tr_cached(0, s); }
const char *tr_arg(const char *s) { return tr_cached(1, s); }

const char *tr_fmt(const char *fmt)
{
    if (!D) return NULL;
    return dict_get(&g_fmt, fmt);
}

/* AddMessage で作った訳を控える（表示のとき引く） */
void tr_stash(const char *eng, const char *jp)
{
    if (!D) return;
    EnterCriticalSection(&g_tcs);
    if (!dict_get(&g_stash, eng)) {
        /* 増えすぎたら捨てる（古いメッセージは履歴の中ですでに訳されている） */
        if (g_stash.n > 20000) { free(g_stash.t); g_stash.t = NULL; g_stash.n = 0; g_stash.mask = 0; }
        dict_put(&g_stash, _strdup(eng), _strdup(jp));
    }
    LeaveCriticalSection(&g_tcs);
}

/* ---- 一覧の項目に英語名を添える ----
 * 願い・変身・材質など、ゲームが英語の名前の入力を求めるので、一覧に出る品物・怪物の名前には
 * 「鋼の長剣（steel long sword）」のように英語名を添える。冠詞と個数は外す。
 * 一覧（felist）は項目の文字列を写さずに指すことがあるので、作った文字列は捨てずに持っておく */
static dict_t g_hint;
static int core_ok(const char *c, size_t n)
{
    size_t i; int letters = 0;
    if (n < 3 || n > 60) return 0;
    for (i = 0; i < n; i++) {
        unsigned char ch = (unsigned char)c[i];
        if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z')) letters++;
        else if (!((ch >= '0' && ch <= '9') || ch == ' ' || ch == '\'' || ch == '-' || ch == '.')) return 0;
        if (ch == ' ' && i + 1 < n && c[i + 1] == ' ') return 0;
    }
    return letters >= 3;
}
const char *tr_entry_hint(const char *s)
{
    size_t n, ps = 0, ne, cs, ce, i;
    const char *colon, *r = NULL;
    char *core, *left;
    const char *jc;
    if (!D || !s || !*s || is_jp_text(s)) return NULL;
    EnterCriticalSection(&g_tcs);
    r = dict_get(&g_hint, s);
    LeaveCriticalSection(&g_tcs);
    if (r) return *r ? r : NULL;
    n = strlen(s);
    colon = strstr(s, ": ");
    if (colon) { ps = (size_t)(colon - s) + 2; while (ps < n && s[ps] == ' ') ps++; }
    ne = n;
    for (i = ps; i + 1 < n; i++) if (s[i] == ' ' && (s[i + 1] == '[' || s[i + 1] == '(')) { ne = i; break; }
    cs = ps;
    if (!strncmp(s + cs, "a ", 2)) cs += 2;
    else if (!strncmp(s + cs, "an ", 3)) cs += 3;
    else if (!strncmp(s + cs, "the ", 4)) cs += 4;
    else if (s[cs] >= '0' && s[cs] <= '9') { while (cs < ne && s[cs] >= '0' && s[cs] <= '9') cs++; if (cs < ne && s[cs] == ' ') cs++; else cs = ps; }
    ce = ne;
    while (ce > cs && s[ce - 1] == ' ') ce--;
    /* 後ろの強化値 " +1" " -2" は外す */
    {
        size_t k = ce;
        while (k > cs && s[k - 1] >= '0' && s[k - 1] <= '9') k--;
        if (k < ce && k >= cs + 2 && (s[k - 1] == '+' || s[k - 1] == '-') && s[k - 2] == ' ') ce = k - 2;
    }
    /* 画面の文言（disp の表にあるもの）は名前ではない */
    if (dict_getn(&g_disp, s + cs, ce - cs)) ce = cs;
    if (core_ok(s + cs, ce - cs)) {
        core = dupn(s + cs, ce - cs);
        jc = tr_arg(core);
        if (jc != core && strcmp(jc, core) && !has_english(jc)) {
            /* 名前の部分（ラベル・個数込み）の訳 + （英語名） + 後ろ（" [287g, …]" や " (11)"）の訳 */
            sb_t b = {0};
            size_t jn;
            char *fullc, *jlc;
            fullc = _strdup(tr_text(s));
            left = dupn(s, ne);
            jlc = _strdup(tr_text(left));
            jn = strlen(jlc);
            if (strcmp(jlc, left) && !has_english(jlc)) {
                sb_puts(&b, jlc);
                sb_puts(&b, "\xa1\xca"); sb_puts(&b, core); sb_puts(&b, "\xa1\xcb");
                if (ne < n) {
                    if (!strncmp(fullc, jlc, jn)) sb_puts(&b, fullc + jn);
                    else sb_puts(&b, tr_text(s + ne));
                }
            }
            r = b.p;
            free(left); free(fullc); free(jlc);
        }
        free(core);
    }
    EnterCriticalSection(&g_tcs);
    dict_put(&g_hint, _strdup(s), r ? r : "");
    LeaveCriticalSection(&g_tcs);
    return r;
}
