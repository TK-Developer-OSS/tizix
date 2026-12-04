;===================================================================
; tzxb.s - getxbase() / getxsize() of tzcc/include/tizix.h for a command that runs from its ROM bank:
;   the free RAM of the SRAM block after the data of the command, up to the argv at the top of the block.
;   BC is the base of the data (the data is linked at 0x1000, kexec: BC = block + 0x20 - 0x1000).
;===================================================================
        .module tzxb
        .globl  s__DATA, l__DATA
        .area   _CODE
_getxbase::
        ld      hl, #s__DATA
        ld      de, #l__DATA
        add     hl, de
        add     hl, bc
        ret
_getxsize::
        call    _getxbase
        ld      d, h
        ld      e, l
        ld      hl, #0xBEC0     ; GB_BASE + 0x2000 - 0x140
        ld      a, l
        sub     e
        ld      l, a
        ld      a, h
        sbc     a, d
        ld      h, a
        ret
