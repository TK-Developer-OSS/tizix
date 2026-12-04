;===================================================================
; tzctramp.s - the stdio of the commands on the Game Boy: each name jumps to its entry of drv_tbl
;   (arch/z80-gb/<device>/crt0.s, 0x0180; the same numbers as user/drvvec.s). The arguments stay on the stack
;   as the caller pushed them (--sdcccall 0 on both sides). About 180 bytes in each command.
;===================================================================
        .module tzctramp
        .area   _CODE
_putchar::
        ld      a, #0
        jp      ___kdrv
_putc::
        ld      a, #0
        jp      ___kdrv
_getchar::
        ld      a, #1
        jp      ___kdrv
_printf::
        ld      a, #2
        jp      ___kdrv
_fopen::
        ld      a, #3
        jp      ___kdrv
_fwrite::
        ld      a, #4
        jp      ___kdrv
_fclose::
        ld      a, #5
        jp      ___kdrv
_fread::
        ld      a, #6
        jp      ___kdrv
_fputs::
        ld      a, #7
        jp      ___kdrv
_fgets::
        ld      a, #8
        jp      ___kdrv
_kbhit::
        ld      a, #9
        jp      ___kdrv
_getc_timeout::
        ld      a, #10
        jp      ___kdrv
_fseek::
        ld      a, #11
        jp      ___kdrv
_ftell::
        ld      a, #12
        jp      ___kdrv
_feof::
        ld      a, #13
        jp      ___kdrv
_ferror::
        ld      a, #14
        jp      ___kdrv
_fflush::
        ld      a, #15
        jp      ___kdrv
_fgetc::
        ld      a, #16
        jp      ___kdrv
_fputc::
        ld      a, #17
        jp      ___kdrv
_puts::
        ld      a, #18
        jp      ___kdrv
_proc_block::
        ld      a, #19
        jp      ___kdrv
_proc_wake::
        ld      a, #20
        jp      ___kdrv
_opendir::
        ld      a, #21
        jp      ___kdrv
_readdir::
        ld      a, #22
        jp      ___kdrv
_closedir::
        ld      a, #23
        jp      ___kdrv
_mkdir::
        ld      a, #24
        jp      ___kdrv
_unlink::
        ld      a, #25
        jp      ___kdrv
_rename::
        ld      a, #26
        jp      ___kdrv
_readdir_size::
        ld      a, #38
        jp      ___kdrv
_krun_wait::
        ld      a, #45
        jp      ___kdrv
_klog::
        ld      a, #46
        jp      ___kdrv
_kfs_df::
        ld      a, #47
        jp      ___kdrv
_con_raw::
        ld      a, #48
        jp      ___kdrv
_pipe_ovf::
        ld      a, #39
        jp      ___kdrv
_pipe_tail::
        ld      a, #40
        jp      ___kdrv
_kchdir::
        ld      a, #42
        jp      ___kdrv
_kgetcwd::
        ld      a, #43
        jp      ___kdrv
_con_break::
        ld      a, #44
        jp      ___kdrv
;-------------------------------------------------------------------
; fixed kernel entries (crt0.s 0x0150..): the function address goes to __kcall
;-------------------------------------------------------------------
_getticks::
        ld      hl, #0x0159
        jp      ___kcall
_time_get::
        ld      hl, #0x015F
        jp      ___kcall
_time_set::
        ld      hl, #0x0162
        jp      ___kcall

;-------------------------------------------------------------------
; _mul: hl = de * hl (arguments 4(sp) = left, 2(sp) = right, the caller pops them)
; _div: hl = de / hl (unsigned)
;   BC is the base address: saved and restored.
;-------------------------------------------------------------------
_mul::
        push    bc
        ldhl    sp, #6
        ld      a, (hl+)
        ld      e, a
        ld      a, (hl)
        ld      d, a            ; de = left   (4(sp) + 2 for the saved bc)
        ldhl    sp, #4
        ld      a, (hl+)
        ld      c, a
        ld      b, (hl)         ; bc = right  (2(sp) + 2)
        ld      hl, #0
1$:     ld      a, d
        or      a, e
        jr      Z, 3$
        bit     0, e
        jr      Z, 2$
        add     hl, bc
2$:     srl     d
        rr      e
        sla     c
        rl      b
        jr      1$
3$:     pop     bc
        ret

_div::
        push    bc
        ldhl    sp, #6
        ld      a, (hl+)
        ld      e, a
        ld      a, (hl)
        ld      d, a            ; de = dividend
        ldhl    sp, #4
        ld      a, (hl+)
        ld      c, a
        ld      b, (hl)         ; bc = divisor
        ld      hl, #0          ; hl = remainder
        ld      a, #16
1$:     sla     e
        rl      d
        add     hl, hl
        push    af
        ld      a, l
        sub     a, c
        ld      a, h
        sbc     a, b
        jr      C, 2$           ; hl < bc
        ld      a, l
        sub     a, c
        ld      l, a
        ld      a, h
        sbc     a, b
        ld      h, a
        inc     e
2$:     pop     af
        dec     a
        jr      NZ, 1$
        ld      h, d            ; quotient is in de
        ld      l, e
        pop     bc
        ret
_gb_flash::
        ld      hl, #_gb_flash_k
        jp      ___kcall
