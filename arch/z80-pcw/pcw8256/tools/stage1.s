;===================================================================
; stage1.s - our boot program for the Amstrad PCW8256 (not Amstrad's).  The PCW has no boot ROM: at power on the
; printer controller (an 8041) hands the Z80 a short program.  MAME (0.264, src/mame/amstrad/pcw.cpp machine_reset)
; skips that step and copies bytes 0x300-0x3FF of the printer controller ROM to RAM 0x0002; the Z80 starts at 0 (two
; NOPs in the cleared RAM).  tools/mkroms.py puts this there.
;   It turns the motor on, sets the uPD765 to non-DMA mode (specify), recalibrates drive 0, reads track 0 sector id 0x41 (512 bytes) to 0x9000 (again until it reads without an error) with the uPD765
;   polled (port 0x00 status, 0x01 data) and jumps there (boot.s).  Banks 0-3 stay as MAME's reset left them.
;===================================================================
        .module stage1
        .area   STAGE1 (ABS)
        .org    0x0002
        di
        ld      sp, #0x8000
        ld      a, #4                   ; the uPD765 interrupt to neither INT nor NMI
        out     (0xF8), a
        ld      a, #9                   ; motor on
        out     (0xF8), a
        ld      a, #0x03                ; specify: step rate 3ms, head unload 240ms, head load 2ms, non-DMA (the
        call    wr                      ; uPD765 starts in DMA mode, which the PCW does not wire)
        ld      a, #0xDF
        call    wr
        ld      a, #0x03
        call    wr
again:  ld      a, #0x07                ; recalibrate drive 0 (and again after a failed read: the drive may not
        call    wr                      ; have been up to speed)
        xor     a, a
        call    wr
1$:     ld      a, #0x08                ; sense interrupt status until the seek end
        call    wr
        call    rd
        ld      e, a
        cp      a, #0x80
        jr      z, 1$
        call    rd
        ld      a, e
        and     a, #0x20
        jr      z, 1$
        ld      hl, #cmd                ; read data, MFM: head 0 drive 0, C 0 H 0 R 0x41 N 2, EOT 0x41, GPL, DTL
        ld      b, #9
2$:     ld      a, (hl)
        call    wr
        inc     hl
        djnz    2$
        ld      hl, #0x9000
        ld      c, #0x01
3$:     in      a, (0x00)
        or      a, a                    ; (in a,(n) sets no flags)
        jp      p, 3$
        and     a, #0x20                ; execution phase over?
        jr      z, 4$
        ini
        jr      3$
4$:     call    rd                      ; result phase: ST0
        ld      d, a
        call    rd                      ; ST1
        ld      l, a
        ld      e, #5                   ; ST2 C H R N
5$:     call    rd
        dec     e
        jr      nz, 5$
        ld      a, d                    ; ok: normal end, or "abnormal, end of cylinder" (no terminal count is given)
        and     a, #0xC0
        jp      z, 0x9000
        cp      a, #0x40
        jr      nz, again
        ld      a, l
        cp      a, #0x80
        jr      nz, again
        jp      0x9000

wr:     push    af
1$:     in      a, (0x00)
        or      a, a                    ; (in a,(n) sets no flags)
        jp      p, 1$
        pop     af
        out     (0x01), a
        ret

rd:     in      a, (0x00)
        or      a, a                    ; (in a,(n) sets no flags)
        jp      p, rd
        in      a, (0x01)
        ret

cmd:    .db     0x46, 0x00, 0x00, 0x00, 0x41, 0x02, 0x41, 0x2A, 0xFF
