;===================================================================
; monitor.s - a stand-in for the MZ-700 monitor ROM (1Z-013A) for MAME: no Sharp code.  It does only what tizix
; needs from the real one's L command: read the first file on the tape (the standard MZF format: tape mark, 128-byte
; header, tape mark, data) to its load address and jump to its start address.  Checksums and the second copy are not
; looked at.  The real monitor waits for L and a key; this one starts reading at once (press PLAY).
;
; Tape bits (as the real format): a pulse is high then low, long (about 464 + 494 us) = 1, short (240 + 264 us) = 0.
; Measured: the time the line stays high.  A byte = a long pulse and 8 bits, MSB first.  A tape mark = 16 or more
; long pulses, then 16 or more short ones, then one long (no run of 16 short pulses can occur inside data).
;===================================================================
        .module monitor
        .area   _MON (ABS)
        .org    0x0000

HDR     = 0x10F0                        ; the header buffer, as the real monitor
THR     = 41                            ; 30 T a round: short about 29, long about 53

        di
        im      1
        ld      sp, #HDR
        ld      hl, #0xE003
        ld      (hl), #0x8A             ; 8255: A out, B in, C upper in, C lower out
        ld      (hl), #0x07             ; PC3 = 1 then 0: the motor pulse
        ld      (hl), #0x06
        ld      hl, #0xD000             ; clear the characters
        ld      de, #0xD001
        ld      bc, #0x03E7
        ld      (hl), #0
        ldir
        ld      hl, #0xD800             ; white on blue
        ld      de, #0xD801
        ld      bc, #0x03E7
        ld      (hl), #0x71
        ldir
        ld      hl, #msg
        ld      de, #0xD000
        ld      bc, #7
        ldir

        ld      hl, #0xE002
        call    mark
        ld      de, #HDR
        ld      bc, #128
        call    block
        call    mark
        ld      de, (HDR + 20)          ; load address
        ld      bc, (HDR + 18)          ; size
        call    block
        ld      hl, (HDR + 22)          ; start address
        jp      (hl)

; ---- BC bytes to DE ----
block:
        push    bc
        call    byte
        ld      (de), a
        inc     de
        pop     bc
        dec     bc
        ld      a, b
        or      c
        jr      nz, block
        ret

; ---- one byte (a start pulse, then 8 bits) -> A ----
byte:
        call    pulse
        ld      c, #1
1$:     call    pulse
        rl      c
        jr      nc, 1$
        ld      a, c
        ret

; ---- find the tape mark ----
mark:
        ld      d, #0                   ; long pulses in a row
2$:     call    pulse
        jr      nc, 3$
        inc     d
        jr      nz, 2$
        dec     d
        jr      2$
3$:     ld      a, d
        cp      #16
        jr      c, mark
        ld      e, #1                   ; short pulses in a row
4$:     call    pulse
        jr      c, 5$
        inc     e
        jr      nz, 4$
        dec     e
        jr      4$
5$:     ld      a, e
        cp      #16
        ret     nc                      ; that long one was the end of the mark
        ld      d, #1
        jr      2$

; ---- one pulse: carry = long.  HL = 0xE002 (bit 5 = the tape) ----
pulse:
6$:     ld      a, (hl)
        and     #0x20
        jr      nz, 6$                  ; wait for low
7$:     ld      a, (hl)
        and     #0x20
        jr      z, 7$                   ; wait for high
        ld      b, #0
8$:     inc     b
        ld      a, (hl)
        and     #0x20
        jr      nz, 8$
        ld      a, b
        cp      #THR                    ; carry when short
        ccf
        ret

msg:    .db     0x0C, 0x0F, 0x01, 0x04, 0x09, 0x0E, 0x07        ; LOADING in display code
