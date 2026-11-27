/* Host test driver for source/save.c:  save_cli in.sav out.sav [op ...]
 * ops:  seti:NAME=VALUE   seta:NAME:IDX=VALUE   deli:NAME   dela:NAME   resize:NAME=N
 * prints "err=<code>" and a one line summary; exit code 0 when the final file was written. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../source/save.h"

static Save S;

static unsigned char *slurp(const char *p, unsigned *n) {
    FILE *f = fopen(p, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long l = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char *b = (unsigned char *)malloc((size_t)l + 1);
    if (fread(b, 1, (size_t)l, f) != (size_t)l) { fclose(f); free(b); return NULL; }
    fclose(f);
    *n = (unsigned)l;
    return b;
}

int main(int argc, char **argv) {
    if (argc < 3) return 2;
    unsigned n;
    unsigned char *b = slurp(argv[1], &n);
    if (!b) { printf("err=io\n"); return 2; }
    int rc = sv_parse(&S, b, n);
    free(b);
    if (rc) { printf("err=%d\n", rc); return 1; }
    for (int i = 3; i < argc; i++) {
        char *op = argv[i];
        char name[128];
        long idx, val;
        if (sscanf(op, "seti:%127[^=]=%ld", name, &val) == 2) rc = sv_seti(&S, name, (int32_t)val);
        else if (sscanf(op, "seta:%127[^:]:%ld=%ld", name, &idx, &val) == 3) rc = sv_setai(&S, name, (uint32_t)idx, (int32_t)val);
        else if (sscanf(op, "deli:%127s", name) == 1) rc = sv_del_int(&S, name);
        else if (sscanf(op, "dela:%127s", name) == 1) rc = sv_del_arr(&S, name);
        else if (sscanf(op, "resize:%127[^=]=%ld", name, &val) == 2) rc = sv_resize_arr(&S, name, (uint32_t)val);
        else { printf("err=badop %s\n", op); return 2; }
        if (rc) { printf("err=op %s -> %d\n", op, rc); return 1; }
    }
    uint32_t need = sv_size(&S);
    unsigned char *out = (unsigned char *)malloc(need);
    uint32_t w = sv_write(&S, out, need);
    if (w != need) { printf("err=write\n"); return 1; }
    FILE *f = fopen(argv[2], "wb");
    fwrite(out, 1, w, f);
    fclose(f);
    free(out);
    printf("ok ints=%lu arrs=%lu bytes=%lu rev=%lu version=%lu\n", (unsigned long)S.nints, (unsigned long)S.narrs,
           (unsigned long)w, (unsigned long)S.rev, (unsigned long)S.version);
    return 0;
}
