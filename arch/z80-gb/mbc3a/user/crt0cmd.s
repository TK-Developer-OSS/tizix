;===================================================================
; crt0cmd.s - start of a command on the Game Boy (arch/z80-gb), linked at 0xA000 (an SRAM block)
;   0xA000-0xA01F : the header (src/kmem.h HDR_*; the kernel writes imgtop / nblk there)
;   0xA020        : entry. hl = argc, de = &argv[0] (top of the block), sp = this block's stack (work RAM)
;   Unlike the z80 commands, the data is initialised here (gsinit), so file-scope statics work.
;===================================================================
        .module crt0cmd
        .globl  _main
        .globl  s__DATA, l__DATA, s__INITIALIZER, l__INITIALIZER, s__INITIALIZED

        .area   _CODE
        .ds     0x20
_start::
        push    de              ; argv
        push    hl              ; argc
        call    gsinit
        call    _main           ; main(argc, argv), --sdcccall 0
        jp      0x0150          ; exit (kernel crt0.s)

        .area   _HOME
        .area   _INITIALIZER
        .area   _GSINIT
        .area   _GSFINAL
        .area   _DATA
        .area   _INITIALIZED
        .area   _BSEG
        .area   _BSS
        .area   _HEAP

        .area   _GSINIT
gsinit::
        ld      hl, #s__DATA
        ld      bc, #l__DATA + 0x0101
        xor     a, a
        jr      2$
1$:     ld      (hl+), a
2$:     dec     c
        jr      NZ, 1$
        dec     b
        jr      NZ, 1$
        ld      de, #s__INITIALIZED
        ld      hl, #s__INITIALIZER
        ld      bc, #l__INITIALIZER + 0x0101
        jr      4$
3$:     ld      a, (hl+)
        ld      (de), a
        inc     de
4$:     dec     c
        jr      NZ, 3$
        dec     b
        jr      NZ, 3$
        .area   _GSFINAL
        ret
