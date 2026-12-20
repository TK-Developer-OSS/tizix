.module crt0

;===================================================================
; arch/z80-x1/x1turbo crt0.s.  The IPL ROM loads the kernel image to 0x0100 and jumps to it.
;
;   X1turbo specific here:
;     - the IPL ROM (0x0000-0x7FFF) is switched off by any OUT to 0x1Exx; then all 64KB is RAM.
;       Block 7 (0xF000-0xFFFF) is not used (MEMCHK_TOP_H), as the other ports
;     - the interrupt is CTC channel 0 (I/O 0x1FA0), IM 2, vector 0xF0 with I = 0: the table word is at 0x00F0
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
        ld      bc, #0x1E00
        out     (c), a                ; IPL ROM off (our tools/ipl.s has done it already; Sharp's IPL not checked)
        ld      sp, #0x9000
        xor     a
        ld      i, a
        im      2
        ld      hl, #isr
        ld      (0x00F0), hl          ; IM 2 table entry for CTC channel 0 (vector 0xF0)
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

        ; CTC channel 0: timer, prescaler 256, interrupt on.  4MHz / 256 / 156 = 100.2Hz (the CTC clock as MAME has it)
        ld      bc, #0x1FA0
        ld      a, #0xF0              ; vector (bit 0 = 0)
        out     (c), a
        ld      a, #0xA7              ; int on, timer, /256, auto trigger, time constant follows, reset, control
        out     (c), a
        ld      a, #156
        out     (c), a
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

; ---- CTC channel 0 ISR (IM 2 via 0x00F0; 0x0038 points here too): keys, then ticks++ / save / pick / restore ----
;      crt0-sched.inc ends with ei / reti, which the CTC's daisy chain needs.
        .globl  _kb_isr
isr:
        push    af
        push    bc
        push    de
        push    hl
        call    _kb_isr               ; keyboard via the sub CPU (C; IX is kept by the callee, IY is reserved)
        pop     hl
        pop     de
        pop     bc
        .include "../../common-z80/crt0-sched.inc"

        .include "../../common-z80/crt0-areas.inc"
