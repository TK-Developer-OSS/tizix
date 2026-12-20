.module crt0

;===================================================================
; arch/z80-pc6001/mk2 crt0.s.  boot.s reads the kernel image to 0x0100 and jumps to it.
;
;   PC-6001mkII / PC-6601 specific here (PROVISIONAL, from memory):
;     - all 64KB is RAM (0xF0 / 0xF1 = 0xDD, 0xF2 = write enable); the text VRAM is RAM at 0xE000, so block 6
;       (0xE000-0xEFFF) is reserved after the memory check; block 7 is a process block
;     - IM 2 with I = 0x7E (the table at 0x7E00, above the kernel): the sub CPU gives vector 0x02 for a key (read
;       port 0x90) and 0x06 for the timer
;     - 0x7000-0x7FFF (above the kernel, which ends below 0x6000): the tape driver's FAT and sector caches
;       (0x7000-0x77FF), this vector table (0x7E00) and the tape byte ring (0x7F00)
;     - port 0xB0: bit 0 = 0 enables the timer, bits 1-2 = 01 put the VRAM at 0xE000; port 0xF6 = timer period
;   The rest (vectors at 0x0038.., scheduler, init) is shared with the other z80 ports.
;===================================================================

        .include "../../common-z80/crt0-defs.inc"

		.area   _HEADER (ABS)
        .org    0x0100
        jp      start

        .area   _CODE
start:
        di
        ld      a, #0xDD
        out     (0xF0), a             ; 0x0000-0x7FFF internal RAM (boot.s did it already)
        out     (0xF1), a             ; 0x8000-0xFFFF internal RAM
        ld      a, #0xFF
        out     (0xF2), a
        ld      sp, #0x9000
        ld      a, #0x7E
        ld      i, a
        im      2
        ld      hl, #ignisr           ; every vector first ignored (0x16 joystick, 0x22 VRTC, ...)
        ld      de, #0x7E00
        ld      b, #128
9$:     ex      de, hl
        ld      (hl), e
        inc     hl
        ld      (hl), d
        inc     hl
        ex      de, hl
        djnz    9$
        ld      hl, #keyisr
        ld      (0x7E02), hl          ; vector 0x02: a key from the sub CPU
        ld      (0x7E14), hl          ; vector 0x14: a function key
        ld      hl, #isr
        ld      (0x7E06), hl          ; vector 0x06: the timer
        ld      hl, #_tape_rx
        ld      (0x7E08), hl          ; vector 0x08: a byte from the tape (diskio.c)
        ld      hl, #_tape_end
        ld      (0x7E12), hl          ; vector 0x12: the end of the tape
        ; --- the fixed vectors 0x0038-0x006C, copied from a table (vec_table below) ---
        ;     0x0038 isr        0x003B _kexit      0x003E _kputchar   0x0041 _kgetchar
        ;     0x0044 _getticks  0x0047 _kprintf    0x004A _time_get   0x004D _time_set
        ;     0x0050 jp (hl)    (SDCC 4.x helper)
        ;     0x0052 __divuint  0x0055 __moduint   0x0058 __divsint   0x005B __modsint
        ;     0x005E __divulong 0x0061 __mullong   0x0064 __mulint
        ;     0x0067 _memcmp    0x006A _strcmp
        ;   The addresses are fixed: external commands link against them (-g _kputchar=0x003E ...).
        ld      hl, #vec_table
        ld      de, #0x0038
        ld      bc, #0x0035
        ldir

        .include "../../common-z80/crt0-init.inc"

        ld      a, #PID_BAD
        ld      (KW_PIDTAB + 6), a    ; block 6 = 0xE000-0xEFFF: the text VRAM

        ld      a, #0x06
        out     (0xF7), a             ; the timer's vector
        ld      a, #19
        out     (0xF6), a             ; timer: 1950Hz / (19 + 1) = 97.5Hz (as MAME has it; TICK_HZ = 100)
        ld      a, #0x02
        out     (0xC1), a             ; N60 screen (not the 40x20 one), its VRAM with 0xB0 bits 1-2 = 01: 0xE000
        out     (0xB0), a             ; timer on (bit 0 = 0), tape stopped (bit 3 = 0); diskio.c keeps a copy
        call    _init
        halt

vec_table:
        jp      isr
        jp      _kexit
        jp      _kputchar
        jp      _kgetchar
        jp      _getticks
        jp      _kprintf
        jp      _time_get
        jp      _time_set
        .db     0xE9, 0xC9              ; 0x0050: jp (hl) ; ret
        jp      __divuint
        jp      __moduint
        jp      __divsint
        jp      __modsint
        jp      __divulong
        jp      __mullong
        jp      __mulint
        jp      _memcmp
        jp      _strcmp

; ---- key ISR (vector 0x02): one code from the sub CPU into the queue ----
        .globl  _kb_isr
        .globl  _tape_rx
        .globl  _tape_end
ignisr: ei
        reti
keyisr:
        push    af
        push    bc
        push    de
        push    hl
        call    _kb_isr
        pop     hl
        pop     de
        pop     bc
        pop     af
        ei
        reti

; ---- timer ISR (vector 0x06; 0x0038 points here too): ticks++ then save / pick / restore ----
isr:
        push    af
        .include "../../common-z80/crt0-sched.inc"

        .include "../../common-z80/crt0-areas.inc"
