/* user/cu.h - what the small CORE commands share: one input stream (a file or stdin).
 *   A header, not a library: tzcc builds one .c per command.  Define CU_NUM / CU_PUTU2 before the #include
 *   to get those functions; tzcc emits every function it sees, so unused ones would only cost memory. */
#ifndef CU_H
#define CU_H

static FILE *cu_fp;                     /* 0 = stdin */

static int cu_getc(void)
{
    int cu_getc_c;
    if (cu_fp != 0) return fgetc(cu_fp);
    cu_getc_c = getchar();
    if (cu_getc_c == 0x04) return EOF;          /* Ctrl+D; the same rule as cat */
    return cu_getc_c;
}

/* path 0 or "-" = stdin.  0 = ok, 1 = cannot open (the message is out). */
static int cu_open(char *cu_open_cmd, char *cu_open_path)
{
    cu_fp = 0;
    if (cu_open_path == 0) return 0;
    if (cu_open_path[0] == '-' && cu_open_path[1] == 0) return 0;
    cu_fp = fopen(cu_open_path, "r");
    if (cu_fp != 0) return 0;
    prs(cu_open_cmd);
    prs(": cannot open ");
    puts(cu_open_path);
    return 1;
}

static void cu_close(void)
{
    if (cu_fp != 0) fclose(cu_fp);
    cu_fp = 0;
}

#ifdef CU_NUM
static unsigned cu_num(char *cu_num_s)
{
    unsigned cu_num_v = 0;
    while (*cu_num_s >= '0' && *cu_num_s <= '9') {
        cu_num_v = cu_num_v * 10 + (unsigned)(*cu_num_s - '0');
        cu_num_s++;
    }
    return cu_num_v;
}
#endif
#endif
