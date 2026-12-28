/* user/linesel.h - put the lines of a file out in some order, with a small buffer (sort, tac, shuf).
 *   Each pass reads the whole file and keeps the lines that come next in the order, as many as fit; then they are
 *   printed and the next pass takes up after them.  So the size of the file is not limited by memory: a bigger file only
 *   takes more passes.  The command defines, before the #include:
 *     static int before(char *a, unsigned na, char *b, unsigned nb);   1 = line a (number na) comes before line b
 *   A line longer than LS_LINE - 1 is cut.  Stdin is copied to ls.tmp in the current directory first. */
#ifndef LINESEL_H
#define LINESEL_H

#ifdef TZ_SYSCALL
#define LS_BUF  6000
#define LS_MAX  256
#define LS_LINE 512
#else
#define LS_BUF  640
#define LS_MAX  40
#define LS_LINE 128
#endif

static int before(char *a, unsigned na, char *b, unsigned nb);

static char ls_buf[LS_BUF];
static unsigned ls_off[LS_MAX];
static unsigned ls_no[LS_MAX];
static char ls_ln[LS_LINE];             /* the line just read */
static char ls_last[LS_LINE];           /* the last line printed */
static char ls_top[LS_LINE];            /* the first line that did not fit in this pass */
static unsigned ls_nlast, ls_ntop;
static int ls_n, ls_used, ls_more, ls_uniq, ls_any;

/* 1 = a line is in ls_ln */
static int ls_read(void)
{
    int rd_c;
    int rd_k = 0;
    for (;;) {
        rd_c = fgetc(cu_fp);
        if (rd_c == EOF) { if (rd_k == 0) return 0; break; }
        if (rd_c == '\n') break;
        if (rd_k < LS_LINE - 1) { ls_ln[rd_k] = (char)rd_c; rd_k++; }
    }
    ls_ln[rd_k] = 0;
    return 1;
}

static void ls_add(unsigned la_no)
{
    int la_len, la_pos, la_i, la_l;
    unsigned la_o;

    if (ls_any && !before(ls_last, ls_nlast, ls_ln, la_no)) return;
    if (ls_more && !before(ls_ln, la_no, ls_top, ls_ntop)) return;
    la_len = strlen(ls_ln) + 1;
    la_pos = ls_n;
    while (la_pos > 0) {
        if (before(ls_buf + ls_off[la_pos - 1], ls_no[la_pos - 1], ls_ln, la_no)) break;
        la_pos--;
    }
    while (ls_n >= LS_MAX || ls_used + la_len > LS_BUF) {
        ls_more = 1;
        if (la_pos >= ls_n) {                      /* the new line is the last one: leave it for the next pass */
            strcpy(ls_top, ls_ln);
            ls_ntop = la_no;
            return;
        }
        ls_n--;
        la_o = ls_off[ls_n];
        strcpy(ls_top, ls_buf + la_o);
        ls_ntop = ls_no[ls_n];
        la_l = strlen(ls_top) + 1;
        memmove(ls_buf + la_o, ls_buf + la_o + la_l, ls_used - (int)la_o - la_l);
        ls_used = ls_used - la_l;
        for (la_i = 0; la_i < ls_n; la_i++) if (ls_off[la_i] > la_o) ls_off[la_i] = ls_off[la_i] - (unsigned)la_l;
    }
    for (la_i = ls_n; la_i > la_pos; la_i--) { ls_off[la_i] = ls_off[la_i - 1]; ls_no[la_i] = ls_no[la_i - 1]; }
    ls_off[la_pos] = (unsigned)ls_used;
    ls_no[la_pos] = la_no;
    strcpy(ls_buf + ls_used, ls_ln);
    ls_used = ls_used + la_len;
    ls_n++;
}

/* limit: print at most this many lines (0 = all).  ls_same() is asked with -u only. */
static int ls_same(char *a, char *b);
static int ls_run(char *lr_cmd, char *lr_path, unsigned lr_limit)
{
    int lr_i, lr_c, lr_tmp;
    unsigned lr_no;
    unsigned lr_done = 0;
    FILE *lr_fo;

    lr_tmp = 0;
    if (lr_path == 0 || (lr_path[0] == '-' && lr_path[1] == 0)) {
        lr_fo = fopen("ls.tmp", "w");
        if (lr_fo == 0) { prs(lr_cmd); puts(": cannot create ls.tmp"); return 1; }
#ifdef TZ_SYSCALL
        lr_i = 0;
#endif
        for (;;) {
            lr_c = getchar();
            if (lr_c == EOF || lr_c == 0x04) break;
#ifdef TZ_SYSCALL
            ls_buf[lr_i] = (char)lr_c;          /* in pieces: byte by byte the two files would share the one sector buffer */
            lr_i++;
            if (lr_i >= 512) { fwrite(ls_buf, 1, lr_i, lr_fo); lr_i = 0; }
        }
        if (lr_i) fwrite(ls_buf, 1, lr_i, lr_fo);
#else
            fputc(lr_c, lr_fo);                 /* the Z80 has no room for more code here (stack) */
        }
#endif
        fclose(lr_fo);
        lr_path = "ls.tmp";
        lr_tmp = 1;
    }
    ls_any = 0;
    for (;;) {
        if (cu_open(lr_cmd, lr_path) != 0) return 1;
        ls_n = 0;
        ls_used = 0;
        ls_more = 0;
        lr_no = 0;
        for (;;) {
            if (ls_read() == 0) break;
            lr_no++;
            ls_add(lr_no);
        }
        cu_close();
        for (lr_i = 0; lr_i < ls_n; lr_i++) {
            if (!(ls_uniq && ls_any && ls_same(ls_last, ls_buf + ls_off[lr_i]))) {
                puts(ls_buf + ls_off[lr_i]);
                lr_done++;
            }
            strcpy(ls_last, ls_buf + ls_off[lr_i]);
            ls_nlast = ls_no[lr_i];
            ls_any = 1;
            if (lr_limit != 0 && lr_done >= lr_limit) { ls_more = 0; break; }
        }
        if (!ls_more) break;
    }
    if (lr_tmp) unlink("ls.tmp");
    return 0;
}
#endif
