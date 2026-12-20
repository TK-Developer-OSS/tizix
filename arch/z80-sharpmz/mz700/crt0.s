.module crt0

;===================================================================
; arch/z80-sharpmz/mz700 crt0.s.  boot.s copies the kernel image to 0x0100 and jumps to it.
;
;   MZ-700 specific here:
;     - all 64KB is RAM (OUT E0 / OUT E1).  VRAM and the I/O at 0xE000 are mapped in only inside console.c's
;       short routines.  Block 7 (0xF000-0xFFFF) is not used (MEMCHK_TOP_H), as the other ports
;     - the interrupt is the 8253: channel 1 (15.7kHz) / 262 clocks channel 2, a one-shot that the ISR reloads (IM 1)
;   The rest (vectors at 0x0038.., scheduler, init) is shared with the other z80 ports.
;===================================================================

MEMCHK_TOP_H = 0xF0
        .include "../../common-z80/crt0-defs.inc"

		.area   _HEADER (ABS)
        .org    0x0100
        jp      start

        .area   _CODE
start:
        di
        out     (0xE0), a             ; 0x0000-0x0FFF RAM (boot.s did it already)
        out     (0xE1), a             ; 0xD000-0xFFFF RAM
        ld      sp, #0x9000
        im      1
        ld      hl, #0xF400           ; the screen shadow (console.c) starts as spaces, the tape flags (diskio.c) as 0
        ld      de, #0xF401
        ld      bc, #40 * 25 - 1
        ld      (hl), #0x20
        ldir
        xor     a
        ld      (0xF3F0), a
        ld      (0xF3F1), a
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

        ; 8255 / 8253 / interrupt mask and the screen were set up by boot.s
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

; ---- 0x0038 timer ISR : reload the one-shot, scan the keys, then ticks++ / save / pick / restore ----
        .globl  _kb_isr
        .globl  _mz_tick
        .globl  _tape_busy
        .globl  _plt_interrupt
isr:
        push    af
        push    bc
        push    de
        push    hl
        call    _mz_tick              ; rearm 8253 channel 2 (drops the interrupt line)
        call    _kb_isr               ; keyboard scan (C; IX is kept by the callee, IY is reserved)
        ld      a, (_tape_busy)       ; a tape read in progress (diskio.c): count the tick, but do not switch
        or      a                     ;   tasks, or the reader misses the start of the next block
        jr      z, 1$
        call    _plt_interrupt
        pop     hl
        pop     de
        pop     bc
        pop     af
        ei
        reti
1$:     pop     hl
        pop     de
        pop     bc
        .include "../../common-z80/crt0-sched.inc"

        .include "../../common-z80/crt0-areas.inc"
