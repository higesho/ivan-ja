#pragma once
#include <windows.h>
#include <stdint.h>

/* ログ（試験版だけ。配布版では引数ごと消えるので、引数で関数を呼ばない） */
#ifdef IVJP_TEST
void dbg(const char *fmt, ...);
#else
#define dbg(...) ((void)0)
#endif

/* festring（IVAN のゲームの文字列）の中身。16 バイト */
typedef struct {
    char *Data;
    uint32_t Size;
    uint32_t Flags;   /* bit0 OwnsData, bit1.. Reserved */
} festring_t;

/* sym.c: IVAN.exe の COFF シンボル表から関数の場所を探す */
int sym_load(void);
void *sym_find(const char *mangled);
void *sym_next(void *addr);

/* text.c: 訳す */
int tr_init(const void *data, DWORD len);
const char *tr_text(const char *s);                 /* 文を訳す（訳せなければ s） */
const char *tr_fmt(const char *fmt);                 /* 書式の訳（{0}.. の型）。なければ NULL */
const char *tr_arg(const char *s);                   /* 書式の穴に入る文字列（名前など）を訳す */
int is_jp_text(const char *s);
const char *tr_entry_hint(const char *s);         /* 一覧の項目: 名前に英語名を添えた訳（添えないときは NULL） */
extern char g_tmpdir[MAX_PATH];
void dbg_init(void);

/* testio.c（試験版だけ） */
void testio_init(void);

/* pad.c: XInput のパッドをキー入力に */
void pad_init(void);
