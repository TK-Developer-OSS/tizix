;===================================================================
; boot.s - the head of tizix.mzf for the Sharp MZ-700.
;
; The monitor loads the whole file to 0x1200 and jumps to 0x1200.  The stub sets up the screen, the 8255 and
; the 8253 for the kernel (to keep that code out of the kernel's 32KB).  The kernel image (KLEN bytes,
; linked for 0x0100) follows this stub at 0x1200 + STUB.  0x0000-0x0FFF is the monitor ROM, so the
; stub first maps it to RAM (OUT 0xE0), then moves the copier below to 0xCF00 (out of the way of
; the copy, which runs downwards over the stub itself) and jumps there.  The copier is position
; independent (immediates only).
;===================================================================
STUB    = 0x60
KLEN    = 200 * 128              ; = NSEC * 128 (Makefile)

        .module boot
        .area   _BOOT (ABS)
        .org    0x1200
        di
        ; --- hardware set-up for the kernel (here, outside its 32KB).  The monitor leaves 0xD000- as VRAM + I/O ---
        ld      hl, #0xD000             ; clear the screen (display code 0) and the colour plane (white on black)
        ld      de, #0xD001
        ld      bc, #0x07FF
        ld      (hl), #0
        ldir
        ld      hl, #0xD800
        ld      de, #0xD801
        ld      bc, #0x07FF
        ld      (hl), #0x70
        ldir
        ld      hl, #0xE003
        ld      (hl), #0x8A             ; 8255: A out, B in, C upper in, C lower out
        ld      a, #0xFF
        ld      (0xE000), a
        ld      hl, #0xE007
        ld      (hl), #0x74             ; 8253 ch 1, LSB then MSB, mode 2: 15.7kHz / 262 = about 60Hz
        ld      hl, #0xE005
        ld      (hl), #0x06
        ld      (hl), #0x01
        ld      hl, #0xE007
        ld      (hl), #0xB0             ; ch 2, mode 0, count 1: the one-shot that the kernel ISR rearms
        ld      hl, #0xE006
        ld      (hl), #1
        ld      (hl), #0
        ld      hl, #0xE003
        ld      (hl), #0x05             ; 8255 bit set: PC2 = 1 (interrupt mask off; the CPU stays in DI)
        out     (0xE0), a               ; 0x0000-0x0FFF -> RAM (the data byte does not matter)
        ld      hl, #copier
        ld      de, #0xCF00
        ld      bc, #copier_end - copier
        ldir
        jp      0xCF00
copier:
        ld      hl, #0x1200 + STUB
        ld      de, #0x0100
        ld      bc, #KLEN
        ldir
        jp      0x0100
copier_end:
