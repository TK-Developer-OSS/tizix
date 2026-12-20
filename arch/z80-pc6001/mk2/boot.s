;===================================================================
; boot.s - the PC-6001mkII / PC-6601 boot sector (drive 0, track 0, sector 1, 256 bytes).
;
; NOT SUPPORTED: an unrun draft for a floppy boot (MAME's pc6001mk2 has no floppy).  Not built; the port boots
; from the cassette (tools/p6rom.s, tools/mktape.py).  Kept for a later floppy port.
;
; PROVISIONAL: assumed that the ROM (disk BASIC start-up) reads this sector to 0xF000, checks "SYS" at the
; start and runs 0xF003.  The code maps all 64KB to RAM, reads KSECT sectors (drive 0, track 0 from
; sector 2) to 0x0100 through the drive's 8255 handshake (ports 0xD0-0xD3, as arch/z80-pc8801/ipl.s
; with the ports moved), then jumps to 0x0100.
;===================================================================
KERNEL  = 0x0100
NSECT   = 127                   ; kernel sectors of 256B (= NSEC * 128 / 256)

        .module boot
        .area   _BOOT (ABS)
        .org    0xF000
        .ascii  "SYS"
start:
        di
        ld      sp, #0xF100 + 0xF0      ; above this sector, below 0xF200
        ld      a, #0xDD                ; PROVISIONAL: 0xD = internal RAM, for both 16KB halves
        out     (0xF0), a               ; 0x0000-0x7FFF
        out     (0xF1), a               ; 0x8000-0xFFFF
        ld      a, #0xFF
        out     (0xF2), a               ; writes go to RAM everywhere (PROVISIONAL)
        ld      hl, #KERNEL
        ld      b, #0                   ; track
        ld      c, #2                   ; sector (1 is this one)
        ld      d, #NSECT               ; left
nexttrk:
        ld      a, #17                  ; sectors left on this track = 17 - sector
        sub     c
        cp      d
        jr      c, n_ok
        ld      a, d
n_ok:
        ld      e, a                    ; this time
        ld      a, #2                   ; READ DISK
        call    sendcmd
        ld      a, e
        call    senddata
        xor     a                       ; drive 0
        call    senddata
        ld      a, b
        call    senddata
        ld      a, c
        call    senddata
        ld      a, #3                   ; SEND BUFFER
        call    sendcmd
        push    bc
        push    de
rxsec:  ld      b, #0
rxbyte: call    recv
        ld      (hl), a
        inc     hl
        djnz    rxbyte
        dec     e
        jr      nz, rxsec
        pop     de
        pop     bc
        ld      a, d
        sub     e
        ld      d, a
        jp      z, KERNEL
        inc     b
        ld      c, #1
        jr      nexttrk

sendcmd:
        push    af
        ld      a, #0x0F                ; ATN=1
        out     (0xD3), a
        pop     af
senddata:
        push    af
sd1:    in      a, (0xD2)
        and     #0x02                   ; wait for RFD=1
        jr      z, sd1
        ld      a, #0x0E                ; ATN=0
        out     (0xD3), a
        pop     af
        out     (0xD1), a
        push    af
        ld      a, #0x09                ; DAV=1
        out     (0xD3), a
sd2:    in      a, (0xD2)
        and     #0x04                   ; wait for DAC=1
        jr      z, sd2
        ld      a, #0x08                ; DAV=0
        out     (0xD3), a
sd3:    in      a, (0xD2)
        and     #0x04                   ; wait for DAC=0
        jr      nz, sd3
        pop     af
        ret
recv:
        ld      a, #0x0B                ; RFD=1
        out     (0xD3), a
rc1:    in      a, (0xD2)
        and     #0x01                   ; wait for DAV=1
        jr      z, rc1
        ld      a, #0x0A                ; RFD=0
        out     (0xD3), a
        in      a, (0xD0)
        push    af
        ld      a, #0x0D                ; DAC=1
        out     (0xD3), a
rc2:    in      a, (0xD2)
        and     #0x01                   ; wait for DAV=0
        jr      nz, rc2
        ld      a, #0x0C                ; DAC=0
        out     (0xD3), a
        pop     af
        ret
