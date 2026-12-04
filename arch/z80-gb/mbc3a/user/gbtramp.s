;===================================================================
; gbtramp.s - the stdio of the commands on the Game Boy: each name jumps to its entry of drv_tbl
;   (arch/z80-gb/<device>/crt0.s, 0x0180; the same numbers as user/drvvec.s). The arguments stay on the stack
;   as the caller pushed them (--sdcccall 0 on both sides). About 180 bytes in each command.
;===================================================================
        .module gbtramp
        .area   _CODE
_putchar::
        ld      a, #0
        jp      ___gb_drv
_putc::
        ld      a, #0
        jp      ___gb_drv
_getchar::
        ld      a, #1
        jp      ___gb_drv
_printf::
        ld      a, #2
        jp      ___gb_drv
_fopen::
        ld      a, #3
        jp      ___gb_drv
_fwrite::
        ld      a, #4
        jp      ___gb_drv
_fclose::
        ld      a, #5
        jp      ___gb_drv
_fread::
        ld      a, #6
        jp      ___gb_drv
_fputs::
        ld      a, #7
        jp      ___gb_drv
_fgets::
        ld      a, #8
        jp      ___gb_drv
_kbhit::
        ld      a, #9
        jp      ___gb_drv
_getc_timeout::
        ld      a, #10
        jp      ___gb_drv
_fseek::
        ld      a, #11
        jp      ___gb_drv
_ftell::
        ld      a, #12
        jp      ___gb_drv
_feof::
        ld      a, #13
        jp      ___gb_drv
_ferror::
        ld      a, #14
        jp      ___gb_drv
_fflush::
        ld      a, #15
        jp      ___gb_drv
_fgetc::
        ld      a, #16
        jp      ___gb_drv
_fputc::
        ld      a, #17
        jp      ___gb_drv
_puts::
        ld      a, #18
        jp      ___gb_drv
_proc_block::
        ld      a, #19
        jp      ___gb_drv
_proc_wake::
        ld      a, #20
        jp      ___gb_drv
_opendir::
        ld      a, #21
        jp      ___gb_drv
_readdir::
        ld      a, #22
        jp      ___gb_drv
_closedir::
        ld      a, #23
        jp      ___gb_drv
_mkdir::
        ld      a, #24
        jp      ___gb_drv
_unlink::
        ld      a, #25
        jp      ___gb_drv
_rename::
        ld      a, #26
        jp      ___gb_drv
_readdir_size::
        ld      a, #38
        jp      ___gb_drv
_krun_wait::
        ld      a, #45
        jp      ___gb_drv
_klog::
        ld      a, #46
        jp      ___gb_drv
_kfs_df::
        ld      a, #47
        jp      ___gb_drv
_con_raw::
        ld      a, #48
        jp      ___gb_drv
_pipe_ovf::
        ld      a, #39
        jp      ___gb_drv
_pipe_tail::
        ld      a, #40
        jp      ___gb_drv
_kchdir::
        ld      a, #42
        jp      ___gb_drv
_kgetcwd::
        ld      a, #43
        jp      ___gb_drv
_con_break::
        ld      a, #44
        jp      ___gb_drv
___gb_drv::
        add     a, a
        add     a, #0x80
        ld      l, a
        ld      h, #0x01
        ld      a, (hl+)
        ld      h, (hl)
        ld      l, a
        jp      (hl)
_gb_rtc::
        ld      a, #49
        jp      ___gb_drv
