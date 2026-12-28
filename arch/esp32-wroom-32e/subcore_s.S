/* arch/esp32-wroom-32e subcore_s.S (also the S3) - entry of the second core and the proxy (#421, subcore.c) */
#include "plat.h"

/* struct subq (subcore.c) */
#define SQ_REQ   0
#define SQ_NUM   4
#define SQ_A1    8
#define SQ_A2    12
#define SQ_A3    16
#define SQ_A4    20
#define SQ_RET   24

    .text

/* Core 1 comes here from the ROM (ets_set_appcpu_boot_addr), and again
 * after each program: no interrupts, our vectors, a fresh window and stack,
 * then wait for a job and restore its frame (crt0.S exc_restore). */
    .global c1_start
    .type   c1_start, @function
    .align  4
c1_start:
    movi    a2, PS_UM | 15
    wsr.ps  a2
    rsync
    movi    a2, 0
    wsr.intenable a2
    wsr.lcount a2
    movi    a2, _vectors
    wsr.vecbase a2
    movi    a2, 0
    wsr.windowbase a2
    rsync
    movi    a2, 1
    wsr.windowstart a2
    rsync
    movi    a1, c1_stk_top
    movi    a0, 0
    movi    a2, PS_UM | PS_WOE | 15
    wsr.ps  a2
    rsync
    call4   subcore_main
    mov     a1, a6
    movi    a2, exc_restore
    jx      a2
    .size   c1_start, . - c1_start

/* The proxy: runs in user mode (call0) on core 0 as the slot of the program
 * that went to core 1, and makes its syscalls for it. */
    .global proxy_loop
    .type   proxy_loop, @function
    .align  4
proxy_loop:
    movi    a8, subq
1:  memw
    l32i    a9, a8, SQ_REQ
    beqi    a9, 1, 2f
    movi    a2, -1                      /* nothing posted: let the others run */
    syscall
    j       1b
2:  l32i    a2, a8, SQ_NUM
    l32i    a3, a8, SQ_A1
    l32i    a4, a8, SQ_A2
    l32i    a5, a8, SQ_A3
    l32i    a6, a8, SQ_A4
    beqz    a2, 3f
    syscall
    s32i    a2, a8, SQ_RET
    movi    a9, 2
    memw
    s32i    a9, a8, SQ_REQ
    j       1b
3:  movi    a2, 61                      /* subcore_done: report, free core 1 */
    syscall
    movi    a2, 0                       /* exit(code) as the program */
    l32i    a3, a8, SQ_A1
    syscall
4:  j       4b
    .size   proxy_loop, . - proxy_loop

    .section .bss
    .align  16
c1_stk:
    .space  1024
c1_stk_top:
