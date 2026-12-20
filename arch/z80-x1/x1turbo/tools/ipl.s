; ipl.s - a minimal X1turbo IPL ROM of our own, for running tizix on MAME (x1turbo) without the Sharp IPL.
;   Not a replacement for the real IPL: it only does what tizix's boot disk needs.
;   - 8255 (0x1A03 = 0x82: A out, B in, C out), port C bit6 = 40 columns, bit5 = 1 (bit5 = 0 turns every OUT into a graphics write until the next IN)
;   - CRTC 6845 (0x1800 index / 0x1801 data) for 40x25, 8-line characters
;   - clears text VRAM (0x3000), attributes (0x2000, = 0x07 white) and kanji VRAM (0x3800)
;   - reads the IPL record (disk sector 0) from drive 0, checks byte 0 = 0x01,
;     loads SIZE bytes from START SECTOR to LOAD ADDRESS, switches the ROM off (out 0x1E00) and jumps to EXEC.
;   Record: +00 0x01, +12 size, +14 load, +16 exec, +1E start sector (256B units, sector n = cyl n>>5, side (n>>4)&1, id (n&15)+1).
;   Writes under the ROM (0x0000-0x7FFF) go to RAM, so loading to 0x0100 is fine; the stack and buffers are in high RAM.
        .module ipl
        .area   IPL (ABS)
        .org    0x0000

FDC_CMD  = 0x0FF8
FDC_TRK  = 0x0FF9
FDC_SEC  = 0x0FFA
FDC_DAT  = 0x0FFB
FDC_SEL  = 0x0FFC
REC      = 0xF000           ; IPL record buffer
TRAMP    = 0xFF00           ; ROM-off trampoline
CURTRK   = 0xFE00           ; head position (byte)

start:  di
        ld      sp, #0xFFF0
        ld      bc, #0x1A03
        ld      a, #0x82
        out     (c), a
        dec     bc              ; the mode set clears port C (bit5 = 0): one IN ends the graphics write mode
        in      a, (c)          ; 0x1A02
        ld      a, #0x60        ; bit6 = 40 columns; bit5 must stay 1 (0 = simultaneous graphics write mode)
        out     (c), a
        ; CRTC
        ld      hl, #crtc
        ld      d, #0
crtl:   ld      bc, #0x1800
        out     (c), d
        inc     bc
        ld      a, (hl)
        out     (c), a
        inc     hl
        inc     d
        ld      a, d
        cp      #14
        jr      nz, crtl
        ; text VRAM: spaces, attributes white
        ld      bc, #0x3000
        ld      e, #0x20
        call    fill
        ld      bc, #0x2000
        ld      e, #0x07
        call    fill
        ld      hl, #msg
        ld      bc, #0x3000
msgl:   ld      a, (hl)
        or      a
        jr      z, msge
        out     (c), a
        inc     hl
        inc     bc
        jr      msgl
msge:
        ; FDC: drive 0, motor on, restore
        ld      bc, #FDC_SEL
        ld      a, #0x80
        out     (c), a
        ld      bc, #FDC_CMD   ; wait for the drive to become ready (status bit7 = 0)
rdy:    in      a, (c)
        rlca
        jr      c, rdy
        ld      a, #0x03        ; restore, 30ms rate
        out     (c), a
        call    wbusy
        xor     a
        ld      (CURTRK), a
        ; record
        ld      de, #0
        ld      hl, #REC
        call    rdsec
        ld      a, (REC)
        cp      #0x01
        jr      nz, fail
        ld      hl, (REC+0x12)  ; size -> sectors
        ld      a, l
        or      a
        jr      z, 1$
        inc     h
1$:     ld      a, h            ; A = sector count
        ld      de, (REC+0x1E)  ; start sector
        ld      hl, (REC+0x14)  ; load address
ldl:    push    af
        call    rdsec           ; reads into HL, advances HL by 256
        inc     de
        pop     af
        dec     a
        jr      nz, ldl
        ; motor off, then ROM off and jump through high RAM
        ld      bc, #FDC_SEL
        xor     a
        out     (c), a
        ld      hl, #tramp
        ld      de, #TRAMP
        ld      bc, #tramp_end - tramp
        ldir
        ld      hl, (REC+0x16)
        ld      (TRAMP + tramp_jp - tramp + 1), hl
        jp      TRAMP

fail:   ld      hl, #msgf
        ld      bc, #0x3000 + 40
fl:     ld      a, (hl)
        or      a
        jr      z, .
        out     (c), a
        inc     hl
        inc     bc
        jr      fl

; fill 2KB of I/O space from BC with E
fill:   ld      hl, #0x0800
fi1:    out     (c), e
        inc     bc
        dec     hl
        ld      a, h
        or      l
        jr      nz, fi1
        ret

; wait until the FDC is not busy; returns status in A
wbusy:  ld      bc, #FDC_CMD
wb1:    in      a, (c)
        rrca
        jr      c, wb1
        rlca
        ret

; read logical sector DE (256B) into HL; HL += 256. Keeps DE.
rdsec:  push    de
        ; cylinder = DE >> 5
        ld      a, e
        srl     d
        rra
        srl     d
        rra
        srl     d
        rra
        srl     d
        rra
        srl     d
        rra                     ; A = cylinder (disks are < 256 cylinders)
        ld      d, a
        ld      a, (CURTRK)
        cp      d
        jr      z, 2$
        ld      bc, #FDC_DAT
        out     (c), d
        ld      bc, #FDC_CMD
        ld      a, #0x13        ; seek, 30ms rate
        out     (c), a
        call    wbusy
        ld      a, d
        ld      (CURTRK), a
2$:     pop     de
        push    de
        ld      a, e            ; side = bit4
        and     #0x10
        or      #0x80
        ld      bc, #FDC_SEL
        out     (c), a
        ld      a, e
        and     #0x0F
        inc     a
        ld      bc, #FDC_SEC
        out     (c), a
        ld      bc, #FDC_CMD
        ld      a, #0x80        ; read sector, no side compare
        out     (c), a
rd1:    in      a, (c)          ; BC = FDC_CMD (status)
        bit     1, a
        jr      nz, rd2
        rrca
        jr      c, rd1          ; busy, no DRQ yet
        ld      (0xFE01), a     ; last status >> 1 (for debugging)
        and     #0x0E           ; done: error bits (status >> 1)
        jr      nz, fail
        pop     de
        ret
rd2:    ld      bc, #FDC_DAT
        in      a, (c)
        ld      (hl), a
        inc     hl
        ld      bc, #FDC_CMD
        jr      rd1

tramp:  ld      bc, #0x1E00
        out     (c), a
tramp_jp:
        jp      0x0000
tramp_end:

crtc:   .db     0x37, 40, 0x2D, 0x34, 0x1F, 0x02, 25, 0x1C, 0x00, 0x07, 0x00, 0x00, 0x00, 0x00
msg:    .ascii  "tizix IPL (not Sharp's)"
        .db     0
msgf:   .ascii  "IPL: boot failed"
        .db     0
