;===================================================================
; tizix - arch/z80-gb/mbc3a crt0 (Game Boy, MBC3 cartridge, Sharp SM83)
;   0x0000-0x00FF : RST and interrupt vectors
;   0x0100-0x014F : cartridge header (entry jump here, the rest is filled by makebin -Z)
;   0x0150-0x01FF : kernel entry points for the commands (fixed, user/ links to them) and drv_tbl
;   0x0200-0x7FFF : the kernel (ROM bank 0 and bank 1, which stays mapped: the disk image in banks 2..
;                   is only mapped for a moment by gb_romread, with the interrupts off)
;   WRAM 0xC000-0xDFFF : the C statics from 0xC000, the stacks of blocks 1..4 below 0xD300,
;                   the z80 block0 work area moved up by 0x5000 (src/kmem.h), the kernel stack to 0xE000
;   SRAM 0xA000-0xBFFF : blocks 1..4 = banks 0..3 of the cartridge RAM (one process each)
; The scheduler is the one of arch/common-z80/crt0-sched.inc written for the SM83 (no IX/IY to save,
; and the mapped SRAM block is part of a context). The startup follows SDCC's sm83 crt0.s.
;===================================================================
        .globl  _init
        .globl  _con_init
        .globl  _plt_interrupt
        .globl  _vblank_isr
        .globl  _kputchar, _kgetchar, _kprintf, _getticks, _time_get, _time_set
        .globl  _drv_putc, _drv_getc, _drv_printf
        .globl  _drv_fopen, _drv_fwrite, _drv_fclose
        .globl  _drv_fread, _drv_fputs, _drv_fgets
        .globl  _drv_kbhit, _drv_getc_timeout
        .globl  _drv_fseek, _drv_ftell, _drv_feof
        .globl  _drv_ferror, _drv_fflush, _drv_fgetc
        .globl  _drv_fputc, _drv_puts
        .globl  _proc_block, _proc_wake
        .globl  _kdir_open, _kdir_read, _kdir_close
        .globl  _kfs_mkdir, _kfs_unlink, _kfs_rename
        .globl  _kdir_size
        .globl  _kexec_argv
        .globl  _builtin_try, _builtin_is
        .globl  _redir_begin, _redir_end, _in_begin, _in_end
        .globl  _pipe_setup, _pipe_attach_writer, _pipe_teardown, _pipe_note_exit
        .globl  _pipe_ovf, _pipe_tail, _krun_pipe
        .globl  _kchdir, _kgetcwd
        .globl  _con_break
        .globl  _krun_wait
        .globl  _klog_write
        .globl  _kfs_df
        .globl  _drv_conraw
        .globl  __divuint, __moduint, __divsint, __modsint, __divulong, __mullong, __mulint
        .globl  _memcmp, _strcmp
        .globl  _gb_flash
        .globl  l__INITIALIZER, s__INITIALIZER, s__INITIALIZED, s__DATA, l__DATA

; ---- the block0 work area (src/kmem.h, ARCH_Z80_GB: the z80 addresses + 0x5000) ----
KW_PIDTAB   = 0xD400        ; pid_tbl[block] 0..4
KW_SPTBL    = 0xD408        ; sp_tbl[block]  0..4 (2B each)
KW_CURRENT  = 0xD418        ; the running block
KW_BLOCKED  = 0xD529        ; blocked[block]
KW_CLR_LO   = 0xD400        ; cleared at boot: 0xD400-0xD544 (PCB .. KW_CONRAW, as crt0-init.inc)
KW_CLR_N    = 0x0145
NBLK        = 5             ; block0 (kernel) + 4 SRAM banks
PID_IDLE    = 1
PID_CONT    = 0xFD
PID_PIPEBUF = 0xFC
PID_BAD     = 0xFB
PID_DRIVER  = 0xFE

HB_BASE     = 0x80          ; HRAM 0xFF80: the base address of the running tzcc command (copy of its BC), context
HB_R1       = 0x82          ; HRAM 0xFF82: the return address held by __kcall while the kernel runs, context
HB_CRB      = 0x84          ; HRAM 0xFF84: the ROM bank the command runs from (XIP; 1 = it is not in a ROM bank of its own), context
HB_ROM      = 0x85          ; HRAM 0xFF85: the ROM bank that is to be mapped at 0x4000 now (1 = the kernel), context
MBC_RAMEN   = 0x0000
MBC_ROMBANK = 0x2000
MBC_RAMBANK = 0x4000

        .area   _HEADER (ABS)
        .org    0x00
        jp      init

        .org    0x08            ; call through a function pointer (SDCC); the commands use it too
___sdcc_call_hl::
        jp      (hl)

        .org    0x10            ; KYIELD (src/kmem.h): give the rest of the turn to the next block
        jp      kyield_entry

        .org    0x38
1$:     halt                    ; rst 0x38 = a jump into erased (0xFF) memory: stop here
        jr      1$

        .org    0x40            ; VBlank: the console (console.c)
        jp      __vbl
        .org    0x48            ; LCD STAT
        reti
        .org    0x50            ; timer: the scheduler
        jp      isr_timer
        .org    0x58            ; serial
        reti
        .org    0x60            ; joypad
        reti

        .org    0x100
        nop
        jp      init

; ---- kernel entry points for the commands (user/ links to these numbers) ----
        .org    0x150
        jp      _kexit          ; 0x0150 exit (the command's crt0 jumps here after main)
        jp      _kputchar       ; 0x0153
        jp      _kgetchar       ; 0x0156
        jp      _getticks       ; 0x0159
        jp      _kprintf        ; 0x015C
        jp      _time_get       ; 0x015F
        jp      _time_set       ; 0x0162
        jp      __divuint       ; 0x0165 the runtime of --sdcccall 0 (src/ivthelpers.c)
        jp      __moduint       ; 0x0168
        jp      __divsint       ; 0x016B
        jp      __modsint       ; 0x016E
        jp      __divulong      ; 0x0171
        jp      __mullong       ; 0x0174
        jp      __mulint        ; 0x0177
        jp      _memcmp         ; 0x017A
        jp      _strcmp         ; 0x017D

; ---- drv_tbl: the same numbers as user/drvvec.s (the DRIVER is in the kernel here) ----
        .org    0x180
_drv_tbl::
        .dw _drv_putc, _drv_getc, _drv_printf, _drv_fopen, _drv_fwrite        ; 0..4
        .dw _drv_fclose, _drv_fread, _drv_fputs, _drv_fgets, _drv_kbhit       ; 5..9
        .dw _drv_getc_timeout, _drv_fseek, _drv_ftell, _drv_feof, _drv_ferror ; 10..14
        .dw _drv_fflush, _drv_fgetc, _drv_fputc, _drv_puts                    ; 15..18
        .dw _proc_block, _proc_wake                                           ; 19..20
        .dw _kdir_open, _kdir_read, _kdir_close                               ; 21..23
        .dw _kfs_mkdir, _kfs_unlink, _kfs_rename                              ; 24..26
        .dw _kexec_argv, _builtin_try, _builtin_is                            ; 27..29
        .dw _redir_begin, _redir_end, _in_begin, _in_end                      ; 30..33
        .dw _pipe_setup, _pipe_attach_writer, _pipe_teardown, _pipe_note_exit ; 34..37
        .dw _kdir_size, _pipe_ovf, _pipe_tail, _krun_pipe                     ; 38..41
        .dw _kchdir, _kgetcwd, _con_break, _krun_wait                         ; 42..45
        .dw _klog_write, _kfs_df, _drv_conraw                                 ; 46..48
        .dw _gb_rtc                                                           ; 49 (Game Boy only, rtc.c)

; ---- for the position independent commands (tzcc --tizix-user-sm83, BC = the base address) ----
        .org    0x1E4
        jp      __kcall         ; 0x01E4  hl = a kernel function
        jp      __kdrv          ; 0x01E7  a = drv_tbl index
        jp      __fjmp          ; 0x01EA  call __fjmp / .dw label : a far jump
        jp      __ldw           ; 0x01ED  call __ldw / .dw var : hl = the word at base+var (spoils a)
        jp      __stw           ; 0x01F0  call __stw / .dw var : the word at base+var = hl (spoils a, de; hl kept)
        jp      __stb           ; 0x01F3  call __stb / .dw var : the byte at base+var = a (spoils de and the flags; a, hl kept)
        jp      __exdh          ; 0x01F6  ex de,hl
        jp      _gb_flash       ; 0x01F9  flash.s (call it through __kcall)

        .area   _CODE           ; this module is linked first: its code is at 0x0200, in ROM bank 0
init:
        di
        ld      sp, #0xE000
        xor     a, a
        ldh     (0xFF), a       ; IE = 0
        ld      a, #0x0A
        ld      (MBC_RAMEN), a  ; cartridge RAM (and RTC) on
        ld      a, #1
        ld      (MBC_ROMBANK), a
        ldh     (HB_ROM), a
        ldh     (HB_CRB), a
        xor     a, a
        ld      (_gb_mapblk), a
        ld      (MBC_RAMBANK), a
        call    gsinit
        ; the scheduler's tables (src/kmem.h): all zero, block0 = idle (always runnable)
        ld      hl, #KW_CLR_LO
        ld      bc, #KW_CLR_N
2$:     xor     a, a
        ld      (hl+), a
        dec     bc
        ld      a, b
        or      a, c
        jr      NZ, 2$
        ld      a, #PID_IDLE
        ld      (KW_PIDTAB), a
        call    _con_init
        ; timer: 16384 Hz / 164 = 99.9 Hz (TICK_HZ = 100)
        ld      a, #(256 - 164)
        ldh     (0x06), a       ; TMA
        ldh     (0x05), a       ; TIMA
        ld      a, #0x07
        ldh     (0x07), a       ; TAC: on, 16384 Hz
        xor     a, a
        ldh     (0x0F), a       ; IF
        ld      a, #0x05
        ldh     (0xFF), a       ; IE = VBlank | timer (kernel_init does ei)
        call    _init
3$:     halt
        jr      3$

;-------------------------------------------------------------------
; the timer interrupt: tick, save the context, pick the next block, restore
;   frame (from the top): HB_BASE, HB_R1, the mapped block, hl, de, bc, af, pc
;-------------------------------------------------------------------
isr_timer:
        push    af
        push    bc
        push    de
        push    hl
        ld      a, (_gb_mapblk)
        push    af
        ldh     a, (HB_R1+1)
        ld      h, a
        ldh     a, (HB_R1)
        ld      l, a
        push    hl
        ldh     a, (HB_BASE+1)
        ld      h, a
        ldh     a, (HB_BASE)
        ld      l, a
        push    hl
        ldh     a, (HB_ROM)
        ld      h, a
        ldh     a, (HB_CRB)
        ld      l, a
        push    hl              ; l = the command's ROM bank, h = the bank mapped now
        ld      a, #1
        ldh     (HB_ROM), a
        ld      (MBC_ROMBANK), a ; the kernel (bank 1) is mapped from here on
        call    _plt_interrupt
        jr      isr_save
; KYIELD (rst 0x10): the same frame as the interrupt, without the tick
kyield_entry:
        di
        push    af
        push    bc
        push    de
        push    hl
        ld      a, (_gb_mapblk)
        push    af
        ldh     a, (HB_R1+1)
        ld      h, a
        ldh     a, (HB_R1)
        ld      l, a
        push    hl
        ldh     a, (HB_BASE+1)
        ld      h, a
        ldh     a, (HB_BASE)
        ld      l, a
        push    hl
        ldh     a, (HB_ROM)
        ld      h, a
        ldh     a, (HB_CRB)
        ld      l, a
        push    hl              ; l = the command's ROM bank, h = the bank mapped now
        ld      a, #1
        ldh     (HB_ROM), a
        ld      (MBC_ROMBANK), a ; the kernel (bank 1) is mapped from here on
isr_save:
        ld      hl, #0
        add     hl, sp
        ld      d, h
        ld      e, l
        ld      a, (KW_CURRENT)
        add     a, a
        add     a, #<KW_SPTBL
        ld      l, a
        ld      h, #>KW_SPTBL
        ld      (hl), e
        inc     hl
        ld      (hl), d
sched_pick:
        ld      a, (KW_CURRENT)
rr_lp:
        inc     a
        cp      a, #NBLK
        jr      C, rr_chk
        xor     a, a
rr_chk:
        ld      b, a
        add     a, #<KW_PIDTAB
        ld      l, a
        ld      h, #>KW_PIDTAB
        ld      a, (hl)
        or      a, a
        jr      Z, rr_next
        cp      a, #PID_DRIVER
        jr      Z, rr_next
        cp      a, #PID_CONT
        jr      Z, rr_next
        cp      a, #PID_PIPEBUF
        jr      Z, rr_next
        cp      a, #PID_BAD
        jr      Z, rr_next
        ld      a, b
        or      a, a
        jr      Z, rr_ok        ; block0 is always runnable
        add     a, #<KW_BLOCKED
        ld      l, a
        ld      h, #>KW_BLOCKED
        ld      a, (hl)
        or      a, a
        jr      NZ, rr_next
        jr      rr_ok
rr_next:
        ld      a, b
        jr      rr_lp
rr_ok:
        ld      a, b
        ld      (KW_CURRENT), a
        add     a, a
        add     a, #<KW_SPTBL
        ld      l, a
        ld      h, #>KW_SPTBL
        ld      a, (hl+)
        ld      h, (hl)
        ld      l, a
        ld      sp, hl
        pop     hl
        ld      a, l
        ldh     (HB_CRB), a
        ld      a, h
        ldh     (HB_ROM), a
        ld      (MBC_ROMBANK), a ; the bank of the block that is to run
        pop     hl
        ld      a, l
        ldh     (HB_BASE), a
        ld      a, h
        ldh     (HB_BASE+1), a
        pop     hl
        ld      a, l
        ldh     (HB_R1), a
        ld      a, h
        ldh     (HB_R1+1), a
        pop     af
        call    map_a
        pop     hl
        pop     de
        pop     bc
        pop     af
        reti

;-------------------------------------------------------------------
; _kexit: the command is done. Free its block and switch (the dead context is not saved).
;-------------------------------------------------------------------
_kexit::
        di
        ld      a, (KW_CURRENT)
        add     a, #<KW_PIDTAB
        ld      l, a
        ld      h, #>KW_PIDTAB
        ld      (hl), #0
        jr      sched_pick

;-------------------------------------------------------------------
; SRAM banks. gb_mapblk = the block mapped at 0xA000 now (0 = none in particular, bank 0 is there).
; It is part of every context, so the kernel may map another block for a moment anywhere.
;   void gb_map(unsigned char blk)
;   unsigned char gb_peek(unsigned char blk, unsigned addr)
;   void gb_poke(unsigned char blk, unsigned addr, unsigned char v)
;-------------------------------------------------------------------
_gb_map::
        ldhl    sp, #2
        ld      a, (hl)
map_a:
        ld      (_gb_mapblk), a
        or      a, a
        jr      Z, 1$
        dec     a
1$:     ld      (MBC_RAMBANK), a
        ret

_gb_peek::
        ld      a, (_gb_mapblk)
        ld      c, a            ; c = the caller's block
        ldhl    sp, #2
        ld      a, (hl+)        ; blk
        ld      e, (hl)
        inc     hl
        ld      d, (hl)         ; de = addr
        call    map_a
        ld      a, (de)
        ld      e, a
        ld      a, c
        call    map_a
        ret                     ; e = the byte (--sdcccall 0)

_gb_poke::
        ld      a, (_gb_mapblk)
        ld      c, a
        ldhl    sp, #2
        ld      a, (hl+)        ; blk
        ld      e, (hl)
        inc     hl
        ld      d, (hl)
        inc     hl
        ld      b, (hl)         ; v
        call    map_a
        ld      a, b
        ld      (de), a
        ld      a, c
        jr      map_a

;-------------------------------------------------------------------
; for the commands built by tzcc --tizix-user-sm83 (arch/z80-gb/mbc3a/doc/tzcc-sm83.md)
;   BC is the base address of the command and nobody but the kernel changes it. The kernel is SDCC code and
;   spoils BC, so a command calls it through __kcall / __kdrv, which put BC back from HRAM (HB_BASE, kept
;   for every context by the scheduler). The return address is held in HB_R1 meanwhile (also a context).
;     __kdrv   a = index of drv_tbl     __kcall   hl = the address of the kernel function
;   The arguments are on the stack as for a call; the function sees them as after a call.
;-------------------------------------------------------------------
__kdrv::
        ld      e, a
        add     a, a
        add     a, #0x80
        ld      l, a
        ld      h, #0x01
        ld      a, (hl+)
        ld      h, (hl)
        ld      l, a
        ld      a, e            ; a 32-bit result: SDCC gives HL high : DE low, tzcc wants DE high : HL low
        cp      a, #12          ;   drv_ftell
        jr      Z, __kdrvl
        cp      a, #38          ;   kdir_size
        jr      Z, __kdrvl
        cp      a, #47          ;   kfs_df
        jr      Z, __kdrvl
        jr      __kdrv2
__kdrvl:
        ld      d, h
        ld      e, l
        pop     hl              ; the return address of the command
        ld      a, l
        ldh     (HB_R1), a
        ld      a, h
        ldh     (HB_R1+1), a
        ld      h, d
        ld      l, e
        ld      a, #1
        ldh     (HB_ROM), a
        ld      (MBC_ROMBANK), a
        rst     0x08            ; call hl
        ldh     a, (HB_CRB)
        ldh     (HB_ROM), a
        ld      (MBC_ROMBANK), a ; the command's bank again
        push    hl              ; swap the halves
        ld      h, d
        ld      l, e
        pop     de
        jr      __kdrv3
__kcall::
        ld      d, h
        ld      e, l
        pop     hl              ; the return address of the command
        ld      a, l
        ldh     (HB_R1), a
        ld      a, h
        ldh     (HB_R1+1), a
        ld      h, d
        ld      l, e
        ld      a, #1
        ldh     (HB_ROM), a
        ld      (MBC_ROMBANK), a ; the kernel is bank 1 (the command may run from another ROM bank)
        rst     0x08            ; call hl
        ldh     a, (HB_CRB)
        ldh     (HB_ROM), a
        ld      (MBC_ROMBANK), a ; the command's bank again
        ldh     a, (HB_R1)
        ld      c, a
        ldh     a, (HB_R1+1)
        ld      b, a
        push    bc              ; back to the command
        ldh     a, (HB_BASE)
        ld      c, a
        ldh     a, (HB_BASE+1)
        ld      b, a
        ret
__kdrv2:
        ld      d, h
        ld      e, l
        pop     hl              ; the return address of the command
        ld      a, l
        ldh     (HB_R1), a
        ld      a, h
        ldh     (HB_R1+1), a
        ld      h, d
        ld      l, e
        ld      a, #1
        ldh     (HB_ROM), a
        ld      (MBC_ROMBANK), a ; the kernel is bank 1 (the command may run from another ROM bank)
        rst     0x08            ; call hl
        ldh     a, (HB_CRB)
        ldh     (HB_ROM), a
        ld      (MBC_ROMBANK), a ; the command's bank again
        ld      h, d            ; a 16-bit result is in DE, tzcc wants HL
        ld      l, e
__kdrv3:
        ldh     a, (HB_R1)
        ld      c, a
        ldh     a, (HB_R1+1)
        ld      b, a
        push    bc              ; back to the command
        ldh     a, (HB_BASE)
        ld      c, a
        ldh     a, (HB_BASE+1)
        ld      b, a
        ret

;-------------------------------------------------------------------
; call __ldw / call __stw, then .dw var: the variable at base+var (BC). The return address is moved past the .dw.
;-------------------------------------------------------------------
; VBlank: the console is kernel code (bank 1); the command's bank is mapped again after it
__vbl::
        push    af
        ldh     a, (HB_ROM)
        push    af
        ld      a, #1
        ldh     (HB_ROM), a
        ld      (MBC_ROMBANK), a
        call    _vblank_isr     ; the SDCC interrupt function ends with reti (ei)
        pop     af
        ldh     (HB_ROM), a
        ld      (MBC_ROMBANK), a
        pop     af
        reti

__ldw::
        pop     hl
        inc     hl
        inc     hl
        push    hl              ; return after the .dw
        dec     hl
        ld      a, (hl-)
        ld      l, (hl)
        ld      h, a            ; hl = var
        add     hl, bc
        ld      a, (hl+)
        ld      h, (hl)
        ld      l, a
        ret
__exdh::
        push    hl
        ld      h, d
        ld      l, e
        pop     de
        ret
__stb::
        push    hl              ; [hl][P]
        ld      e, a
        ldhl    sp, #2
        ld      a, (hl+)
        ld      h, (hl)
        ld      l, a            ; hl = P
        ld      a, (hl+)
        ld      d, (hl)         ; da = the offset
        inc     hl
        push    hl              ; [ret][hl][P]
        ld      h, d
        ld      l, a
        add     hl, bc
        ld      (hl), e
        ld      a, e
        pop     de              ; ret
        pop     hl
        add     sp, #2          ; P
        push    de
        ret
__stw::
        ld      d, h
        ld      e, l
        pop     hl
        inc     hl
        inc     hl
        push    hl
        dec     hl
        ld      a, (hl-)
        ld      l, (hl)
        ld      h, a
        add     hl, bc
        ld      (hl), e
        inc     hl
        ld      (hl), d
        ld      h, d
        ld      l, e
        ret

;-------------------------------------------------------------------
; call __fjmp / .dw label : jump to base + label, every register and the flags kept (a jr out of range)
;-------------------------------------------------------------------
__fjmp::
        push    af
        push    hl
        push    de              ; [de][hl][af][P]  P = the address of the .dw
        ldhl    sp, #6
        ld      d, h
        ld      e, l            ; de = &P (the slot is overwritten with the target)
        ld      a, (hl+)
        ld      h, (hl)
        ld      l, a            ; hl = P
        ld      a, (hl+)
        ld      h, (hl)
        ld      l, a            ; hl = the offset
        add     hl, bc
        ld      a, l
        ld      (de), a
        inc     de
        ld      a, h
        ld      (de), a
        pop     de
        pop     hl
        pop     af
        ret

;-------------------------------------------------------------------
; void gb_romread(unsigned char *dst, unsigned char bank, unsigned off, unsigned n)
;   copy n bytes from ROM bank `bank` offset `off` (0..0x3FFF) to dst. The bank is mapped at 0x4000
;   with the interrupts off, then the caller's bank again (HB_ROM: the kernel's bank 1 or a FatFs bank).
;   Lives in ROM bank 0 (this file is linked first).
;-------------------------------------------------------------------
_gb_romread::
        ldhl    sp, #2
        ld      e, (hl)
        inc     hl
        ld      d, (hl)         ; de = dst
        inc     hl
        ld      a, (hl+)        ; bank
        ld      c, (hl)
        inc     hl
        ld      b, (hl)         ; bc = off
        inc     hl
        push    de
        ld      e, (hl)
        inc     hl
        ld      d, (hl)         ; de = n
        ld      h, b
        ld      l, c
        ld      bc, #0x4000
        add     hl, bc          ; hl = source
        ld      b, d
        ld      c, e            ; bc = n
        pop     de              ; de = dst
        di
        ld      (MBC_ROMBANK), a
        inc     b
        inc     c
        jr      2$
1$:     ld      a, (hl+)
        ld      (de), a
        inc     de
2$:     dec     c
        jr      NZ, 1$
        dec     b
        jr      NZ, 1$
        ldh     a, (HB_ROM)     ; the bank of the caller (1 = the kernel, 2 / 3 = FatFs, ffbank.s)
        ld      (MBC_ROMBANK), a
        reti                    ; ret + ei

;-------------------------------------------------------------------
; void gb_rtc_io(unsigned char *b, unsigned char wr)
;   the MBC3 clock and its 8-byte note, 13 bytes at b (in the work RAM: the SRAM is not mapped meanwhile):
;     b[0..4]  = RTC registers 0x08..0x0C (seconds, minutes, hours, day low, day high: bit 0 = day bit 8,
;                bit 6 = halt, bit 7 = day carry)
;     b[5..12] = SRAM bank 0 at 0xBFF0..0xBFF7 (block 1's last 16 bytes are never used: src/kexec.c fills
;                the argv strings only up to top-0x11)
;   wr = 0: latch, then read them; wr != 0: halt the clock, write them (0x0C last, which runs it again).
;   Interrupts off meanwhile; the block that was mapped is mapped again.
;-------------------------------------------------------------------
MBC_LATCH   = 0x6000
_gb_rtc_io::
        ldhl    sp, #2
        ld      e, (hl)
        inc     hl
        ld      d, (hl)         ; de = b
        inc     hl
        ld      c, (hl)         ; c = wr
        di
        xor     a, a
        ld      (MBC_LATCH), a
        inc     a
        ld      (MBC_LATCH), a
        ld      a, c
        or      a, a
        jr      Z, 3$
        ld      a, #0x0C
        ld      (MBC_RAMBANK), a
        nop
        nop
        nop
        nop
        ld      a, #0x40        ; halt while the registers are written
        ld      (0xA000), a
3$:     ld      b, #0x08
1$:     ld      a, b
        ld      (MBC_RAMBANK), a
        nop                     ; the MBC3 wants a few microseconds between RTC accesses
        nop
        nop
        nop
        ld      a, c
        or      a, a
        jr      Z, 4$
        ld      a, (de)
        ld      (0xA000), a
        jr      5$
4$:     ld      a, (0xA000)
        ld      (de), a
5$:     inc     de
        inc     b
        ld      a, b
        cp      a, #0x0D
        jr      NZ, 1$
        xor     a, a
        ld      (MBC_RAMBANK), a
        ld      hl, #0xBFF0
        ld      b, #8
6$:     ld      a, c
        or      a, a
        jr      Z, 7$
        ld      a, (de)
        ld      (hl+), a
        jr      8$
7$:     ld      a, (hl+)
        ld      (de), a
8$:     inc     de
        dec     b
        jr      NZ, 6$
        ld      a, (_gb_mapblk)
        call    map_a
        reti                    ; ret + ei

        ;; order of the areas for the linker. ROM bank 0 (always mapped): _CODE (this file, the helpers, the
        ;; FatFs entries), _HOME, the constants of the whole kernel (_KCONST, sdcc --constseg: FatFs in its bank
        ;; must be able to read a path the kernel passes), the start-up data. ROM bank 1: _CODE1 (the C of the
        ;; kernel, sdcc --codeseg CODE1, linked at 0x4000). Banks 2 / 3: _FFA / _FFB (FatFs, ffbank.s).
        .area   _HOME
        .area   _CODE
        .area   _KCONST
        .area   _INITIALIZER
        .area   _GSINIT
        .area   _GSFINAL
        .area   _CODE1

        .area   _DATA
_gb_mapblk::
        .ds     1
        .area   _INITIALIZED
        .area   _BSEG
        .area   _BSS
        .area   _HEAP

        .area   _GSINIT
gsinit::
        ld      hl, #s__DATA            ; zero the uninitialised data
        ld      bc, #l__DATA + 0x0101
        xor     a, a
        jr      3$
4$:     ld      (hl+), a
3$:     dec     c
        jr      NZ, 4$
        dec     b
        jr      NZ, 4$
        ld      de, #s__INITIALIZED     ; copy the initialised data
        ld      hl, #s__INITIALIZER
        ld      bc, #l__INITIALIZER + 0x0101
        jr      5$
6$:     ld      a, (hl+)
        ld      (de), a
        inc     de
5$:     dec     c
        jr      NZ, 6$
        dec     b
        jr      NZ, 6$

        .area   _GSFINAL
        ret
