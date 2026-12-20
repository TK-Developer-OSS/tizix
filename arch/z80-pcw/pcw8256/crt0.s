.module crt0

;===================================================================
; arch/z80-pcw crt0.s (Amstrad PCW8256).  boot.s reads the kernel image to 0x0100 (banks 0,1,2,7) and jumps to it.
;
;   PCW specific here:
;     - the memory map: banks 0,1,2,7 at 0000,4000,8000,C000 (ports F0-F3, 0x80 + bank: same bank for read and write).
;       Block 7 (0xF000 and up) holds the screen and disk code and the text shadow (hi.s) and is not touched by the
;       kernel (MEMCHK_TOP_H).  Bank 3 (whose top 16 bytes read as the keyboard) is never mapped by the kernel.
;     - the timer interrupts 300 times a second (IM 1).  MAME holds the line for 100us whatever the CPU does, so the
;       ISR can be entered again for the same pulse: port F4 (the count of pulses since it was last read, cleared by
;       the read) tells a new one.  One in six ticks: the clock, the keyboard scan and the scheduler run at 50Hz.
;     - the uPD765 interrupt is connected to neither INT nor NMI (system control 4); the disk code polls.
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
        ld      a, #0x80              ; banks 0,1,2,7 (boot.s left them so)
        out     (0xF0), a
        inc     a
        out     (0xF1), a
        inc     a
        out     (0xF2), a
        ld      a, #0x87
        out     (0xF3), a
        ld      a, #4                 ; the uPD765 interrupt to neither INT nor NMI
        out     (0xF8), a
        in      a, (0xF4)             ; clear the interrupt count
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

; ---- 0x0038 ISR (300Hz): every second pulse scans the keys, every sixth ticks and reschedules ----
        .globl  _kb_isr
        .globl  _isrdiv               ; console.c (starts at 0: the first pulse ticks)
        .globl  _kbdiv                ; console.c
isr:
        push    af
        in      a, (0xF4)             ; pulses since the last read (0 = the same pulse again)
        and     a, #0x0F
        jr      z, 8$
        push    bc
        ld      b, a
        ld      a, (_kbdiv)           ; the key scan, every second pulse (150Hz)
        sub     a, b
        jr      c, 2$
        jr      nz, 3$
2$:     push    de
        push    hl
        call    _kb_isr               ; keyboard scan (C; IX is kept by the callee, IY is reserved)
        pop     hl
        pop     de
        ld      a, #2
3$:     ld      (_kbdiv), a
        ld      a, (_isrdiv)          ; the tick, every sixth pulse (50Hz)
        sub     a, b
        jr      c, 1$
        jr      z, 1$
        ld      (_isrdiv), a
        pop     bc
8$:     pop     af
        ei
        reti
1$:     pop     bc
        ld      a, #6
        ld      (_isrdiv), a
        .include "../../common-z80/crt0-sched.inc"

        .include "../../common-z80/crt0-areas.inc"
