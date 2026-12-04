;===================================================================
; crt0_tzc.s - start of a command built by tzcc --tizix-user-sm83 (position independent, base address = BC)
;
;   0x00-0x1F is the header: 'T' 'Z' at 0x10, 'P' at 0x13 tells kexec (src/kexec.c) that BC is to be the base address.
;   The kernel enters _start (= base + 0x20) with BC = base, HL = argc, DE = &argv[0] (absolute), SP in the
;   work RAM. main(argc, argv): the arguments are pushed from the right (--sdcccall 0); the result is in HL.
;   Nothing here may change BC.
;===================================================================
        .module crt0_tzc
        .globl  _main
        .globl  _kexit
        .globl  ___sdcc_call_hl

        .area   _CODE
        .ds     0x10
        .ascii  "TZ"
        .db     0
        .ascii  "P"
        .ds     0x0C

_start::
        push    de              ; argv
        push    hl              ; argc
        ld      hl, #_main
        add     hl, bc
        rst     0x08            ; call main
        jp      _kexit
