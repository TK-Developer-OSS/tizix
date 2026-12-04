;===================================================================
; bootrom.s - a boot ROM of our own for MAME's gameboy driver (it wants a dmg_boot.bin; Nintendo's is not used).
;   It does only what the program after it relies on: the LCD on (the kernel waits for LY >= 144 before it turns
;   the LCD off), the registers as the DMG leaves them, then the boot ROM is unmapped at 0x00FE and the CPU
;   runs on into the cartridge at 0x0100. No logo is shown and the header is not checked.
;===================================================================
        .module bootrom
        .area   _BOOT (ABS)
        .org    0x0000
        ld      sp, #0xFFFE
        xor     a, a
        ldh     (0x26), a       ; sound off
        ld      a, #0xFC
        ldh     (0x47), a       ; BGP
        ld      a, #0x91
        ldh     (0x40), a       ; LCD on, BG on
        ld      bc, #0x01B0
        push    bc
        pop     af              ; a = 0x01, f = 0xB0 (as a DMG after its boot ROM)
        ld      bc, #0x0013
        ld      de, #0x00D8
        ld      hl, #0x014D
        jp      0x00FC

        .org    0x00FC
        ld      a, #0x01
        ldh     (0x50), a       ; unmap the boot ROM: the next instruction is the cartridge's 0x0100
