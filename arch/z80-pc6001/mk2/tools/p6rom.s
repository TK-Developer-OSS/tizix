;===================================================================
; p6rom.s - a stand-in for the PC-6001mkII BASIC ROM (basicrom.62) for MAME: no NEC code.  It only loads tizix from
; the tape: the kernel blocks (sector 0x8000 + n, 512 bytes each, to 0x0100 + n * 512; the last one has bit 14 set),
; then maps RAM over itself and jumps to 0x0100.  The other blocks (the volume) are skipped.
; Tape bytes come from the sub CPU: interrupt vector 0x08 (a byte, read at port 0x90), 0x12 (end of the tape).
; A block (tools/mktape.py): 'T' 'Z' 0xA5, the sector (low first), 512 bytes, the 16-bit sum (not checked here).
;===================================================================
        .module p6rom
        .area   _ROM (ABS)
        .org    0x0000

RXB     = 0xF100                        ; the last byte, and a flag that one came
RXF     = 0xF101
STUB    = 0xF180

        di
        ld      sp, #0xF800
        ld      a, #0xFF
        out     (0xF2), a               ; writes go to the internal RAM everywhere (reads: this ROM at 0x0000-0x3FFF)
        ld      a, #0xDD
        out     (0xF1), a
        ld      a, #0xF0
        ld      i, a
        im      2
        ld      hl, #ign
        ld      b, #128
        ld      de, #0xF000
1$:     ex      de, hl                  ; every vector -> ign
        ld      (hl), e
        inc     hl
        ld      (hl), d
        inc     hl
        ex      de, hl
        djnz    1$
        ld      hl, #rx
        ld      (0xF008), hl
        ld      hl, #tend
        ld      (0xF012), hl
        xor     a
        ld      (RXF), a
        ld      a, #0x01
        out     (0xB0), a               ; timer off, tape stopped
        ld      a, #0x09
        out     (0xB0), a               ; PLAY
        ei

blk:    call    get                     ; hunt for 'T' 'Z' 0xA5
2$:     cp      #'T
        jr      nz, blk
        call    get
        cp      #'Z
        jr      nz, 2$
        call    get
        cp      #0xA5
        jr      nz, 2$
        call    get
        ld      l, a
        call    get
        ld      h, a                    ; HL = the sector
        push    hl
        ld      de, #0x9000             ; not ours: read it to a scratch place
        bit     7, h
        jr      z, 3$
        ld      a, h
        and     #0x3F
        ld      d, a
        ld      a, l                    ; DE = 0x0100 + n * 512 (n = HL & 0x3FFF, below 0x80)
        add     a, a
        inc     a
        ld      d, a
        ld      e, #0
3$:     ld      bc, #512
4$:     call    get
        ld      (de), a                 ; RAM under this ROM
        inc     de
        dec     bc
        ld      a, b
        or      c
        jr      nz, 4$
        call    get
        call    get
        pop     hl
        bit     7, h
        jr      z, blk
        bit     6, h
        jr      z, blk
        di
        ld      a, #0x01
        out     (0xB0), a               ; stop the tape
        ld      hl, #stub
        ld      de, #STUB
        ld      bc, #stub_end - stub
        ldir
        jp      STUB
stub:   ld      a, #0xDD
        out     (0xF0), a               ; RAM at 0x0000-0x7FFF (the kernel is there now)
        jp      0x0100
stub_end:

get:    ld      a, (RXF)
        or      a
        jr      z, get
        xor     a
        ld      (RXF), a
        ld      a, (RXB)
        ret

rx:     push    af
        in      a, (0x90)
        ld      (RXB), a
        ld      a, #1
        ld      (RXF), a
        pop     af
        ei
        reti
tend:   push    af                      ; the end of the tape (MAME rewinds it): PLAY again
        ld      a, #0x01
        out     (0xB0), a
        ld      a, #0x09
        out     (0xB0), a
        pop     af
ign:    ei
        reti
