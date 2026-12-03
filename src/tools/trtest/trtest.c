/* 訳の表だけを試す: trtest text.bin in.txt(EUC/ASCII) out.txt  1 行ずつ tr_text / tr_arg */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../src/ivjp.h"
char *np_translate(const char *s, size_t n, int depth);
int main(int argc, char **argv)
{
    FILE *f = fopen(argv[1], "rb"), *in, *out;
    long n; char *d; char line[4096];
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
    d = malloc(n); fread(d, 1, n, f); fclose(f);
    if (!tr_init(d, n)) { printf("bad data\n"); return 1; }
    in = fopen(argv[2], "rb"); out = fopen(argv[3], "wb");
    while (fgets(line, sizeof line, in)) {
        size_t l = strlen(line);
        int arg = 0;
        while (l && (line[l - 1] == '\n' || line[l - 1] == '\r')) line[--l] = 0;
        if (line[0] == '@') arg = 1;
        fprintf(out, "%s\t%s\n", line, arg ? tr_arg(line + 1) : tr_text(line));
    }
    fclose(out);
    return 0;
}
