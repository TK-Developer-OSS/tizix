;===================================================================
; crt0_xip.s - start of a command that runs from its own ROM bank (tzcc --tizix-user-sm83 --sm83-xip)
;   The code is linked at 0x4000 (the bank is mapped there while the command runs), the data (variables and
;   strings, which the kernel reads, so they are in RAM) at 0: every address of the data is an offset from BC.
;   kexec (src/kexec.c) enters 0x4000 with BC = the base of the data in the SRAM block, HL = argc, DE = &argv[0].
;   main(argc, argv): the arguments are pushed from the right (--sdcccall 0); the result is in HL.
;   Nothing here may change BC.
;===================================================================
        .module crt0_xip
        .globl  _main
        .globl  _kexit

        .area   _CODE
_start::
        push    de              ; argv
        push    hl              ; argc
        call    _main
        jp      _kexit
