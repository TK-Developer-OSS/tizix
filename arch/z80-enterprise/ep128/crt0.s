.module crt0

;===================================================================
; arch/z80-enterprise crt0.s (Enterprise 128).  Our system ROM (tools/exos.s) reads the kernel image to 0x0100 (RAM
; segments F8-FB at pages 0-3) and jumps to it.
;
;   Enterprise specific here:
;     - the memory map: Dave's page registers B0-B3 = RAM segments F8, F9, FA, FB.  Block 7 (0xF000 and up) holds the
;       screen code, font and text shadow (hi.s) and is not touched by the kernel (MEMCHK_TOP_H).  The video RAM
;       (segments FC-FF) is mapped only inside hi.s.
;     - Dave's 50Hz interrupt (register A7 bits 6-5 = 01 selects 50Hz for the "1kHz/50Hz" source; B4 bit 0 enables
;       it; writing B4 with bit 1 set clears its latch), IM 1.  The clock, the keyboard scan and the scheduler run at
;       every interrupt.
;   The rest (vectors at 0x0038.., scheduler, init) is shared with the other z80 ports.
;===================================================================

; 0xF000 and above (block 7) is hi.s: neither the memory check nor the process slots touch it
; (MEMCHK_TOP_H in common-z80/crt0-init.inc).
MEMCHK_TOP_H = 0xF0
        .include "../../common-z80/crt0-defs.inc"

		.area   _HEADER (ABS)
        .org    0x0100
        jp      start

        .area   _CODE
start:
        di
        ;
        ld      sp, #0x9000
        im      1
        ld      a, #0xF8              ; RAM segments F8-FB (exos.s left them so)
        out     (0xB0), a
        inc     a
        out     (0xB1), a
        inc     a
        out     (0xB2), a
        inc     a
        out     (0xB3), a
        ld      a, #0x20              ; the selectable interrupt source = 50Hz
        out     (0xA7), a
        ld      a, #0x03              ; enable it, clear its latch
        out     (0xB4), a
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

; ---- 0x0038 ISR (50Hz): acknowledges, scans the keys and reschedules ----
        .globl  _kb_isr
isr:
        push    af
        ld      a, #0x03              ; clear the 50Hz latch (and keep it enabled)
        out     (0xB4), a
        push    bc
        push    de
        push    hl
        call    _kb_isr               ; keyboard scan (C; IX is kept by the callee, IY is reserved)
        pop     hl
        pop     de
        pop     bc
        .include "../../common-z80/crt0-sched.inc"

        .include "../../common-z80/crt0-areas.inc"
