;===================================================================
; tizix - arch/m6502/nes/crt0.s (NES / Famicom, sdas6500)
;   Reset, the NMI (60Hz: the console's output, the tick), the console (layer 1 of src/console.h: text on the
;   background through the PPU), the bank of the cartridge RAM, the SD card's SPI by bit-banging.
;
;   The cartridge (TIZIX_NES_MMC): PRG ROM 0x8000-0xFFFF, CHR ROM, a 62256 as 4 banks of 8KB at 0x6000,
;   one latch at 0x5000 (write) and one buffer at 0x5000 (read):
;     write: bit0-1 = the bank of the RAM, bit2 = MOSI, bit3 = SD /CS. Every write is one SCK pulse (SCK is
;            the latch enable inverted, idle high: SPI mode 3), so the latch cannot be written without a
;            clock: the card ignores it while /CS is high, and the bank is never changed while /CS is low.
;            bit4-5 = the bank of the CHR ROM (4 banks of 8KB; bank 0 has the font).
;     read:  bit7 = MISO, bit6 = card detect, bit5 = write protect.
;   The latch cannot be read back: io_shadow has what was written last.
;
;   Overlays: the parts of the kernel that are seldom used are not in the PRG ROM but in the CHR ROM, and run in
;   the cartridge RAM (bank 0, OVL_SLOT), one at a time. tools/ovl.py moves the functions and leaves an entry
;   in the PRG ROM for each (jsr ovl_enter, the overlay, the address). The CHR ROM is read through the PPU
;   (PPUDATA), which is only possible while the PPU does not draw: the NMI reads OVL_GROUPS * 8 bytes in each
;   vertical blank, with the CHR bank of the overlay mapped, and maps the font again before the picture starts.
;===================================================================
	.module crt0

PPUCTRL   = 0x2000
PPUMASK   = 0x2001
PPUSTATUS = 0x2002
PPUSCROLL = 0x2005
PPUADDR   = 0x2006
PPUDATA   = 0x2007
IOLATCH   = 0x5000

; src/kmem.h (ARCH_M6502_NES): what the NMI touches, in the console's RAM
KW_EPOCH_SEC = 0x07A1
KW_SUB_TICK  = 0x07A5
KW_TICKS     = 0x07A6
KW_PIDTAB    = 0x0780		; one byte for each task (0 = free)
KW_SPTBL     = 0x0788		; its stack pointer while it does not run (2 bytes each, the low one used)
KW_CURRENT   = 0x0798		; the task that runs
KW_OUTROUTE  = 0x0799		; where each task's output goes (0 = the console)
KW_BLOCKED   = 0x07A8		; not 0: the task sleeps
PID_IDLE     = 1
NTASK        = 4		; task 0 = the kernel's own (init), tasks 1..3 = the banks 1..3 of the cartridge RAM
; Every task has its own 64 bytes of the stack page: task n from 0x01FF - 64 * n downwards.
; What a task has in the zero page and in the kernel's statics while it waits is kept in bank 0, CTX_SIZE bytes
; for each task from CTX_BASE (src/kmem.h KW_CTX): the pieces of ctx_tab.
CTX_BASE     = 0x6000
CTX_SIZE     = 160
USER_ZP      = 0xB4		; the zero page of a command: 0xB4-0xDF
USER_ZPLEN   = 44
TICK_HZ      = 60

; The text is kept inside what a television shows (overscan hides the edges): CON_COLS x CON_VIS characters,
; CON_LEFT columns in from the left, one row down from the top. The name table stays a ring of CON_ROWS rows; the
; rows not used by the text (one above it, the rest below it) are kept empty.
CON_COLS  = 30
CON_LEFT  = 1
CON_VIS   = 28
CON_ROWS  = 30
CON_RING  = 64			; a power of 2
; The soft keyboard (kbd.c) is the second name table, shown in the last 6 rows of the screen while it is on, under
; the last KBD_TEXT rows of the text. The console has no interrupt for a line of the screen: the NMI itself waits
; until sprite 0 (one line of dots, not seen: black on black) meets the marks in the last column of the text's
; name table, one line above the keyboard, and goes on with the second name table at the end of the next line.
; That wait is most of a frame: the system is much slower while the keyboard is shown.
KBD_TEXT  = 22
OAMADDR   = 0x2003
OAMDATA   = 0x2004
KBD_NSPR  = 5			; sprites of the keyboard: the line that finds the place, the arrow, 3 for the key typed
KBD_LINE  = (1 + KBD_TEXT) * 8	; the first line of the keyboard on the screen (the text starts one row down)
TILE_MARK = 0x01		; a full tile of colour 2 (black as the background, but not "transparent")
TILE_LINE = 0x02		; its last line only
SPLIT_DELAY = 20
CON_BUDGET = 52			; what the NMI may put on the screen in one vertical blank, in units of about 32
				; cycles: a character of a run 1 (the loop at 21$), any other character 2, setting the
				; PPU's address 2, a control code 2, clearing a row 12. The PPU can be written for 2270
				; cycles after the NMI; the worst case here is about 2100.
OVL_SLOT  = 0x7000		; where an overlay runs (bank 0 of the cartridge RAM), 4KB
OVL_GROUPS = 18			; an overlay is read 18 * 8 bytes in a vertical blank (about 1850 of its 2270 cycles)
OVL_BIG   = 70			; and 70 * 8 more in each frame while the keyboard is shown: the PPU stops drawing at
				; the keyboard's first line, and the NMI reads until the next vertical blank has begun
				; (104 cycles a group: from line 184 to about line 248)

	; the order of the areas: the ROM first, then the RAM (the linker places them in this order)
	.area _CODE
	.area GSINIT
	.area GSFINAL
	.area CODE
	.area RODATA
	.area XINIT
	.area ZP      (PAG)
	.area OSEG    (PAG, OVR)
	.area _DATA
	.area DATA
	.area BSS

	.area CODEIVT (ABS)
	.org	0xFFFA
	.dw	nmi
	.dw	reset
	.dw	irq

	.area ZP (PAG)
REGTEMP::	.ds	8	; SDCC's own temporaries
DPTR::		.ds	2
_io_shadow::
io_shadow::	.ds	1	; what the latch at 0x5000 holds
con_head::	.ds	1	; the ring of characters waiting for the NMI: con_putc puts at head
con_tail::	.ds	1	; the NMI takes at tail
con_row:	.ds	1	; the cursor
con_col:	.ds	1
con_top::	.ds	1	; the row of the name table shown at the top of the screen
nmi_n:		.ds	1
nmi_t:		.ds	1
sd_out:		.ds	1
sd_in:		.ds	1
sd_ptr:		.ds	2
sd_y:		.ds	1
nes_t:		.ds	1
ovl_ptr:	.ds	2	; ovl_enter: the entry's data; then where the NMI puts the next bytes of the overlay
_gb_peek_PARM_2::		; the address (a pointer here)
_gb_poke_PARM_2::
_nes_bput_PARM_2::
ctx_q:				; ctx_xfer: the piece
		.ds	2
ctx_p = sd_ptr			; ctx_xfer: the place in bank 0 (the SD card is not in use then)

	.area BSS
con_buf::	.ds	CON_RING
_con_trace::	.ds	1	; every character given to the console is written here (the test harness taps it)
_gb_poke_PARM_3::
_nes_bput_PARM_3::
ctx_n:		.ds	1	; ctx_xfer: the length of the piece
ctx_d:		.ds	1	; 0 = keep, 1 = bring back
_kbd_on::	.ds	1	; not 0: the soft keyboard is shown
; pad 1, read by the NMI once a frame: the buttons down now (A = bit 7, B, SELECT, START, up, down, left, right =
; bit 0), and a ring of the presses (the buttons that went down in one frame) for kbd.c, so that none is lost
; while the kernel does something else
_pad_now::	.ds	1
pad_prev_n:	.ds	1
pad_t:		.ds	1
_pad_ev_head::	.ds	1
_pad_ev_tail::	.ds	1
_pad_ev::	.ds	16
_kbd_kf::	.ds	1	; frames the key typed still blinks
spr_up:		.ds	1	; not 0: the PPU has the sprites (sprite 0 is there to wait for)
cur_t:		.ds	1
drvp_c:		.ds	2	; drv_putc's character
_kbd_spr::	.ds	4*KBD_NSPR	; the sprites of the keyboard (kbd.c): y, tile, attribute, x
ppu_job_n:	.ds	1	; not 0: the NMI writes that many bytes of ppu_job_buf at ppu_job_a
ppu_job_a:	.ds	2
_ppu_job_PARM_2:: .ds	1
_ppu_job_buf::	.ds	32
ovl_cur::	.ds	1	; the overlay in the slot (0 = none)
ovl_act:	.ds	1	; the overlay whose code is running or waiting for a call to return (0 = none)
ovl_go:		.ds	1	; not 0: the NMI is reading an overlay
ovl_bank:	.ds	1	; its CHR bank, as bits of the latch
ovl_src:	.ds	2	; the next address in the CHR ROM
ovl_n:		.ds	2	; groups of 8 bytes still to read
ovl_a:		.ds	1
ovl_x:		.ds	1
ovl_y:		.ds	1
ovl_t:		.ds	2
; the overlays kept in the banks of the cartridge RAM no task uses (ovc_load)
ovc_bank:	.ds	16	; the bank an overlay is kept in (0 = not kept)
ovc_hi:		.ds	16	; the page it starts at
ovc_used:	.ds	4	; pages used in each bank (1..3)
_nes_ovc_excl::	.ds	1	; the bank a command is being loaded into (kexec.c): not used until its task is there
ovc_i:		.ds	1	; the overlay being read, from 0
ovc_pg:		.ds	1	; its size in pages
ovc_ls:		.ds	1	; the copy: the latch with the bank read
ovc_ld:		.ds	1	; and with the bank written

	.area _CODE
;-------------------------------------------------------------------
reset:
	sei
	cld
	ldx	#0x40
	stx	0x4017		; no APU frame interrupt
	ldx	#0xFF
	txs
	inx
	stx	PPUCTRL		; NMI off
	stx	PPUMASK		; screen off
	stx	0x4010
	bit	PPUSTATUS
1$:	bit	PPUSTATUS	; two vertical blanks: the PPU is ready
	bpl	1$
2$:	bit	PPUSTATUS
	bpl	2$
	txa			; X = 0: clear the console's RAM
3$:	sta	*0x00,x
	sta	0x0100,x
	sta	0x0200,x
	sta	0x0300,x
	sta	0x0400,x
	sta	0x0500,x
	sta	0x0600,x
	sta	0x0700,x
	inx
	bne	3$
	lda	#0x0C		; bank 0, MOSI high, /CS high
	sta	*io_shadow
	sta	IOLATCH
	; the initialized statics: XINIT (ROM) -> _DATA
	lda	#<s_XINIT
	sta	*REGTEMP
	lda	#>s_XINIT
	sta	*REGTEMP+1
	lda	#<s__DATA
	sta	*REGTEMP+2
	lda	#>s__DATA
	sta	*REGTEMP+3
	ldx	#>l_XINIT
	ldy	#0
	lda	#<l_XINIT
	sta	*REGTEMP+4
4$:	lda	*REGTEMP+4
	bne	5$
	cpx	#0
	beq	7$
	dex
5$:	dec	*REGTEMP+4
	lda	[*REGTEMP],y
	sta	[*REGTEMP+2],y
	iny
	bne	4$
	inc	*REGTEMP+1
	inc	*REGTEMP+3
	bne	4$
7$:
	lda	#PID_IDLE
	sta	KW_PIDTAB	; task 0 = this one
	jsr	con_init
	lda	#0x80		; NMI at every vertical blank
	sta	PPUCTRL
	jsr	_init		; src/init.c
8$:	jmp	8$

irq:
	rti

;-------------------------------------------------------------------
; kyield: the task that runs gives its turn away (src/kmem.h KYIELD). This is the only place where the tasks
; change: the NMI does not switch, so the kernel's C (which keeps its locals in static memory, tools/cstack.py)
; is never entered by two tasks at once, except for the functions that wait here. Their memory is the first
; cstk_zp_ylen / cstk_x_ylen bytes of the two pools: it is kept per task, with SDCC's temporaries and the
; command's zero page.
; On the task's stack while it waits, from the top: return address, P, A, X, Y, the bank mapped at 0x6000.
kyield::
	php
	pha
	txa
	pha
	tya
	pha
	lda	*io_shadow
	and	#3
	pha
	lda	#0
	jsr	_nes_map
	lda	KW_CURRENT
	asl	a
	tay
	tsx
	txa
	sta	KW_SPTBL,y
	lda	#0
	jsr	ctx_xfer
; the next task that can run, round robin. Task 0 can always run.
sched_pick:
	ldx	KW_CURRENT
1$:	inx
	cpx	#NTASK
	bcc	2$
	ldx	#0
2$:	lda	KW_PIDTAB,x
	beq	1$		; free
	cmp	#0xFB
	bcs	1$		; not a task (src/kmem.h PID_BAD, PID_PIPEBUF, PID_CONT, PID_DRIVER)
	cpx	#0
	beq	3$
	lda	KW_BLOCKED,x
	bne	1$
3$:	stx	KW_CURRENT
	lda	#1
	jsr	ctx_xfer
	lda	KW_CURRENT
	asl	a
	tay
	ldx	KW_SPTBL,y
	txs
	pla
	jsr	_nes_map
	pla
	tay
	pla
	tax
	pla
	plp
	rts

; void kexit(void): the command that runs is done. Its task becomes free; what it had is not kept.
_kexit::
	lda	#0
	jsr	_nes_map
	ldx	KW_CURRENT
	lda	#0
	sta	KW_PIDTAB,x
	beq	sched_pick

; A = 0: keep the pieces of ctx_tab for the task KW_CURRENT, 1: bring them back. Bank 0 is mapped.
ctx_xfer:
	sta	ctx_d
	lda	#<CTX_BASE
	sta	*ctx_p
	lda	#>CTX_BASE
	sta	*ctx_p+1
	ldx	KW_CURRENT
	beq	3$
1$:	lda	*ctx_p
	clc
	adc	#CTX_SIZE
	sta	*ctx_p
	bcc	2$
	inc	*ctx_p+1
2$:	dex
	bne	1$
3$:	ldx	#0
4$:	lda	ctx_tab,x
	sta	*ctx_q
	lda	ctx_tab+1,x
	sta	*ctx_q+1
	lda	ctx_tab+2,x
	sta	ctx_n
	ldy	#0
5$:	cpy	ctx_n
	beq	8$
	lda	ctx_d
	bne	6$
	lda	[*ctx_q],y
	sta	[*ctx_p],y
	jmp	7$
6$:	lda	[*ctx_p],y
	sta	[*ctx_q],y
7$:	iny
	bne	5$
8$:	tya
	clc
	adc	*ctx_p
	sta	*ctx_p
	bcc	9$
	inc	*ctx_p+1
9$:	txa
	clc
	adc	#4
	tax
	cpx	#CTX_TABLEN
	bcc	4$
	rts
; the pieces: address, length (below 256). tools/checkmap.py checks that they fit CTX_SIZE.
ctx_tab:
	.dw	REGTEMP, 10		; SDCC's temporaries: REGTEMP and DPTR
	.dw	cstk_zp, cstk_zp_ylen
	.dw	s_OSEG, l_OSEG
	.dw	cstk_x, cstk_x_ylen
	.dw	USER_ZP, USER_ZPLEN
CTX_TABLEN = . - ctx_tab

;-------------------------------------------------------------------
; The NMI: the characters waiting in the ring go to the screen, then the tick.
nmi:
	pha
	txa
	pha
	tya
	pha
	lda	ovl_go
	bne	16$
	jmp	10$
16$:	; an overlay is wanted: this vertical blank reads the CHR ROM (nothing goes to the screen meanwhile)
	lda	*io_shadow
	ora	ovl_bank
	sta	IOLATCH		; the CHR bank of the overlay (/CS of the SD card is high: the clock is ignored)
	lda	ovl_src+1
	sta	PPUADDR
	lda	ovl_src
	sta	PPUADDR
	lda	PPUDATA		; the first read gives what was read before
	ldx	#OVL_GROUPS
	lda	ovl_n+1
	bne	11$
	cpx	ovl_n
	bcc	11$
	ldx	ovl_n
11$:	stx	*nmi_t
	ldy	#0
12$:	.rept	8
	lda	PPUDATA
	sta	[*ovl_ptr],y
	iny
	.endm
	dex
	bne	12$
	lda	*io_shadow
	sta	IOLATCH		; the font again
	tya
	clc
	adc	*ovl_ptr
	sta	*ovl_ptr
	bcc	13$
	inc	*ovl_ptr+1
13$:	tya
	clc
	adc	ovl_src
	sta	ovl_src
	bcc	14$
	inc	ovl_src+1
14$:	lda	ovl_n
	sec
	sbc	*nmi_t
	sta	ovl_n
	bcs	15$
	dec	ovl_n+1
15$:	ora	ovl_n+1
	bne	50$
	sta	ovl_go		; all of it is in the slot
50$:	; the read took nearly all of the vertical blank: the scroll must be written before it ends, so the
	; sprites of the soft keyboard stay as they are in this frame (and its blink waits)
	lda	#0x80
	sta	PPUCTRL
	lda	#0
	sta	PPUSCROLL
	ldx	*con_top
	lda	_kbd_on
	bne	51$
	jmp	32$
51$:	ldy	#0
	jmp	38$
10$:	lda	ppu_job_n
	beq	31$
	lda	ppu_job_a+1	; a row of the soft keyboard: nothing else goes to the screen in this vertical blank
	sta	PPUADDR
	lda	ppu_job_a
	sta	PPUADDR
	ldx	#0
30$:	lda	_ppu_job_buf,x
	sta	PPUDATA
	inx
	cpx	ppu_job_n
	bne	30$
	lda	#0
	sta	ppu_job_n
	jmp	2$
31$:	lda	#CON_BUDGET
	sta	*nmi_n
	lda	#1
	sta	*nmi_t		; not 0: the PPU's address is not at the cursor
1$:	lda	*nmi_n
	bmi	26$
	beq	26$
	ldx	*con_tail
	cpx	*con_head
	beq	26$
	inx
	txa
	and	#CON_RING-1
	sta	*con_tail
	lda	con_buf-1,x	; X is still tail + 1 (1..CON_RING)
	bmi	27$
	cmp	#0x20
	bcs	54$
	jmp	17$
26$:	jmp	2$
27$:	jmp	19$
54$:
	ldx	*nmi_t
	beq	18$
	jsr	con_addr
18$:	sta	PPUDATA		; the PPU's address goes on to the next column
	dec	*nmi_n
	dec	*nmi_n
	inc	*con_col
	; then a run of printable characters, as many as the row, the ring and the budget allow, 28 cycles each:
	; Y = how many at most, X = the ring's tail
	lda	#CON_COLS
	sec
	sbc	*con_col
	beq	29$
	ldy	*nmi_n
	bmi	28$
	sty	*nmi_t
	cmp	*nmi_t
	bcc	22$
	lda	*nmi_t
22$:	sta	*nmi_t
	lda	*con_head
	sec
	sbc	*con_tail
	and	#CON_RING-1
	cmp	*nmi_t
	bcs	23$
	sta	*nmi_t
23$:	ldy	*nmi_t
	beq	28$
	sty	*nmi_t		; how many were asked
	ldx	*con_tail
21$:	lda	con_buf,x
	cmp	#0x20
	bcc	24$
	cmp	#0x80
	bcs	24$
	sta	PPUDATA
	inx
	cpx	#CON_RING
	bne	25$
	ldx	#0
25$:	dey
	bne	21$
24$:	stx	*con_tail
	tya			; how many were not written
	eor	#0xFF
	sec
	adc	*nmi_t		; how many were written
	tax
	clc
	adc	*con_col
	sta	*con_col
	txa
	eor	#0xFF
	sec
	adc	*nmi_n
	sta	*nmi_n
	lda	#0		; the PPU's address is at the cursor
	sta	*nmi_t
28$:	lda	*con_col
	cmp	#CON_COLS
	bcs	29$
	jmp	1$
29$:	jsr	con_nl		; the line is full: go on at the next one
	jmp	1$
17$:	jsr	con_ctl
	jmp	1$
19$:	jsr	con_pos
	jmp	1$
2$:	lda	#0x80		; the scroll: writes to PPUADDR moved it
	sta	PPUCTRL
	lda	#0
	sta	PPUSCROLL
	ldx	*con_top
	lda	_kbd_on
	bne	53$
	jmp	32$
53$:	ldy	#1		; not 0: the cursor's sprite is set below (not in a frame that read an overlay)
	; the soft keyboard: its sprites, and the text shows its last KBD_TEXT rows
	lda	#0
	sta	OAMADDR
	tax
33$:	lda	_kbd_spr,x
	sta	OAMDATA
	inx
	cpx	#4*KBD_NSPR
	bne	33$
	stx	spr_up
	; the key typed blinks twice, counted here so that it does not depend on how often kbd.c runs: its
	; block is on at 10..7, off at 6..5, on at 4..1 (frames left)
	lda	_kbd_kf
	beq	37$
	dec	_kbd_kf
	cmp	#7
	bcs	38$
	cmp	#5
	bcc	38$
37$:	ldx	#8		; off: the three sprites of the block leave the screen
36$:	stx	OAMADDR
	lda	#0xFF
	sta	OAMDATA
	txa
	clc
	adc	#4
	tax
	cpx	#4*KBD_NSPR
	bne	36$
38$:	lda	#0
	sta	OAMADDR
	lda	*con_row
	sec
	sbc	*con_top
	bcs	40$
	adc	#CON_ROWS
40$:	cmp	#KBD_TEXT
	bcc	41$
	sbc	#KBD_TEXT-1
	bcs	42$
41$:	lda	#0
42$:	clc
	adc	*con_top
	cmp	#CON_ROWS
	bcc	43$
	sbc	#CON_ROWS
43$:	tax
	cpy	#0
	beq	32$
	; the cursor: one more sprite, a blue block behind the place of the next character (as the block of
	; the key typed: a "_" would not be seen under a letter)
	stx	cur_t
	lda	*con_row
	sec
	sbc	cur_t
	bcs	52$
	adc	#CON_ROWS
52$:	clc
	adc	#1
	asl	a
	asl	a
	asl	a
	sec
	sbc	#1
	ldy	#4*KBD_NSPR
	sty	OAMADDR
	sta	OAMDATA
	lda	#TILE_MARK
	sta	OAMDATA
	lda	#0x21
	sta	OAMDATA
	lda	*con_col
	clc
	adc	#CON_LEFT
	asl	a
	asl	a
	asl	a
	sta	OAMDATA
	lda	#0
	sta	OAMADDR
32$:	txa			; the screen starts one row above the text
	bne	20$
	ldx	#CON_ROWS
20$:	dex
	txa
	asl	a
	asl	a
	asl	a
	sta	PPUSCROLL
	lda	#0x0A		; background on, its left column too
	ldx	_kbd_on
	beq	35$
	lda	#0x1E		; and the sprites
35$:	sta	PPUMASK
34$:
	; the tick (src/kernel.c plt_interrupt, here so that no C runs in the NMI)
	inc	KW_TICKS
	bne	3$
	inc	KW_TICKS+1
3$:	inc	KW_SUB_TICK
	lda	KW_SUB_TICK
	cmp	#TICK_HZ
	bcc	4$
	lda	#0
	sta	KW_SUB_TICK
	inc	KW_EPOCH_SEC
	bne	4$
	inc	KW_EPOCH_SEC+1
	bne	4$
	inc	KW_EPOCH_SEC+2
	bne	4$
	inc	KW_EPOCH_SEC+3
4$:	lda	#1		; the pad
	sta	0x4016
	lda	#0
	sta	0x4016
	ldx	#8
60$:	lda	0x4016
	and	#3		; bit 1: a pad on the Famicom's expansion port
	cmp	#1
	rol	pad_t
	dex
	bne	60$
	lda	pad_prev_n
	eor	#0xFF
	and	pad_t		; went down in this frame
	ldx	pad_t
	stx	_pad_now
	stx	pad_prev_n
	tay
	beq	61$
	ldx	_pad_ev_head
	sta	_pad_ev,x
	inx
	txa
	and	#15
	cmp	_pad_ev_tail
	beq	61$		; the ring is full: this press is lost
	sta	_pad_ev_head
61$:	lda	_kbd_on
	beq	49$
	lda	spr_up		; shown in a frame that read an overlay: the sprites come with the next other frame
	beq	49$
	; wait for sprite 0 (the flag of the frame before goes off first). Not for ever.
	ldy	#4
	ldx	#0
44$:	bit	PPUSTATUS
	bvc	45$
	dex
	bne	44$
	dey
	bne	44$
45$:	ldy	#10
	ldx	#0
46$:	bit	PPUSTATUS
	bvs	47$
	dex
	bne	46$
	dey
	bne	46$
47$:	ldx	#SPLIT_DELAY	; sprite 0 is at the end of its line: one line further, in the horizontal blank,
48$:	dex			; the PPU's address is set (0x2006, 0x2005, 0x2005, 0x2006)
	bne	48$
	lda	ovl_go
	beq	62$
	jmp	70$		; an overlay is being read: the keyboard's rows go to reading it
62$:
	lda	#0x04
	sta	PPUADDR
	lda	#0
	sta	PPUSCROLL
	sta	PPUSCROLL
	sta	PPUADDR
49$:	pla
	tay
	pla
	tax
	pla
	rti

	; Reading an overlay while the keyboard is shown (plan b): at the keyboard's first line the PPU stops
	; drawing (those rows are one colour meanwhile) and the CHR ROM is read until the vertical blank of the
	; next frame has begun; the NMI that would come there is held off, and that frame's work (the scroll,
	; the sprites, the tick, the pad) is done from 2$ as an NMI would. This goes on, frame after frame,
	; until the overlay is in: only then does the NMI return to the code that waits for it (ovl_enter).
70$:	lda	#0
	sta	PPUMASK		; the PPU stops drawing
	sta	PPUCTRL		; no NMI at the vertical blank
	lda	*io_shadow
	ora	ovl_bank
	sta	IOLATCH		; the CHR bank of the overlay
	lda	ovl_src+1
	sta	PPUADDR
	lda	ovl_src
	sta	PPUADDR
	lda	PPUDATA		; the first read gives what was read before
	ldx	#OVL_BIG	; X = the groups of this frame: OVL_BIG, or what is left
	lda	ovl_n+1
	bne	71$
	cpx	ovl_n
	bcc	71$
	ldx	ovl_n
71$:	stx	*nmi_t
	ldy	#0
72$:	.rept	8
	lda	PPUDATA
	sta	[*ovl_ptr],y
	iny
	.endm
	bne	73$
	inc	*ovl_ptr+1	; Y went round: the next page
73$:	dex
	bne	72$
	tya			; the pointer goes on by what Y has left
	clc
	adc	*ovl_ptr
	sta	*ovl_ptr
	bcc	74$
	inc	*ovl_ptr+1
74$:	lda	*io_shadow
	sta	IOLATCH		; the font again
	lda	*nmi_t		; ovl_src += 8 * groups, ovl_n -= groups
	asl	a
	asl	a
	asl	a		; the low byte of 8 * groups
	clc
	adc	ovl_src
	sta	ovl_src
	lda	ovl_src+1
	adc	#0
	sta	ovl_src+1
	lda	*nmi_t		; and its high byte: groups / 32
	lsr	a
	lsr	a
	lsr	a
	lsr	a
	lsr	a
	clc
	adc	ovl_src+1
	sta	ovl_src+1
	lda	ovl_n
	sec
	sbc	*nmi_t
	sta	ovl_n
	bcs	76$
	dec	ovl_n+1
76$:	ora	ovl_n+1
	bne	78$
	sta	ovl_go		; all of it is in the slot
	; the same time as the groups not read, so that the vertical blank has begun here as well
	lda	#OVL_BIG
	sec
	sbc	*nmi_t
	beq	78$
	tax
77$:	ldy	#20
79$:	dey
	bne	79$
	dex
	bne	77$
78$:	bit	PPUSTATUS	; its vertical blank flag off: the NMI is allowed again at 2$ and must not come now
	jmp	2$

; a control character (in the vertical blank). A = the character.
con_ctl:
	dec	*nmi_n
	dec	*nmi_n
	ldx	#1
	stx	*nmi_t
	cmp	#0x0A
	beq	con_nl
	cmp	#0x0D
	bne	1$
	lda	#0
	sta	*con_col
	rts
1$:	cmp	#0x08
	bne	2$
	lda	*con_col
	beq	9$
	dec	*con_col
9$:	rts
2$:	cmp	#0x02		; clear to the end of the line: the cursor stays
	bne	9$
	lda	#CON_COLS
	sec
	sbc	*con_col
	bcc	9$
	beq	9$
	tax
	jsr	con_addr
	lda	#0x20
3$:	sta	PPUDATA
	dex
	bne	3$
	lda	*nmi_n
	sec
	sbc	#12
	sta	*nmi_n
	lda	#1
	sta	*nmi_t
	rts

; the cursor's row (A = 0x80 + row, counted from the first row of the text) or column (A = 0xA0 + column)
con_pos:
	dec	*nmi_n
	dec	*nmi_n
	ldx	#1
	stx	*nmi_t
	cmp	#0xA0
	bcs	2$
	and	#0x1F
	clc
	adc	*con_top
	cmp	#CON_ROWS
	bcc	1$
	sbc	#CON_ROWS
1$:	sta	*con_row
	rts
2$:	and	#0x1F
	sta	*con_col
	rts

; the cursor to the start of the next row
con_nl:
	lda	#0
	sta	*con_col
	ldx	*con_row
	inx
	cpx	#CON_ROWS
	bcc	1$
	ldx	#0
1$:	stx	*con_row
	lda	*con_top
	clc
	adc	#CON_VIS
	cmp	#CON_ROWS
	bcc	5$
	sbc	#CON_ROWS
5$:	cmp	*con_row
	bne	4$
	; the text is full: it starts one row further down (the name table is a ring). The row it leaves becomes
	; an unused one and is cleared; the row the cursor is on now was unused, so it is empty already.
	txa
	pha
	ldx	*con_top
	stx	*con_row
	inx
	cpx	#CON_ROWS
	bcc	2$
	ldx	#0
2$:	stx	*con_top
	jsr	con_addr
	pla
	sta	*con_row
	lda	#0x20
	ldx	#CON_COLS
3$:	sta	PPUDATA
	dex
	bne	3$
	lda	*nmi_n
	sec
	sbc	#12
	sta	*nmi_n
4$:	lda	#1
	sta	*nmi_t
	rts

; PPUADDR = the name table address of (con_row, con_col). A is kept.
con_addr:
	tay
	lda	*con_row
	lsr	a
	lsr	a
	lsr	a
	ora	#0x20
	sta	PPUADDR
	lda	*con_row
	asl	a
	asl	a
	asl	a
	asl	a
	asl	a
	ora	*con_col
	clc
	adc	#CON_LEFT	; no carry: the column stays below 32
	sta	PPUADDR
	lda	#0
	sta	*nmi_t
	dec	*nmi_n
	dec	*nmi_n
	tya
	rts

; the palette and an empty screen (the screen is off)
con_init:
	lda	#0x3F
	sta	PPUADDR
	lda	#0x00
	sta	PPUADDR
	ldx	#8		; all 8: black, white, black (colour 2: the marks and sprite 0, not seen), white
1$:	lda	#0x0F
	sta	PPUDATA
	lda	#0x30
	sta	PPUDATA
	lda	#0x0F
	sta	PPUDATA
	lda	#0x30
	sta	PPUDATA
	dex
	bne	1$
	lda	#0x3F		; the second palette of the sprites: colour 2 is blue (the key typed blinks)
	sta	PPUADDR
	lda	#0x16
	sta	PPUADDR
	lda	#0x11
	sta	PPUDATA
	lda	#0x20
	sta	PPUADDR
	lda	#0x00
	sta	PPUADDR
	ldy	#8		; both name tables (0x2000-0x27FF): 960 spaces each, then the attributes (0x20 = palette 0
	ldx	#0		; for all but bits 5: harmless, the four palettes are the same)
	lda	#0x20
2$:	sta	PPUDATA
	inx
	bne	2$
	dey
	bne	2$
	lda	#0x04		; the marks for sprite 0: the last column of the text's name table, all the rows
	sta	PPUCTRL		; (the PPU's address goes down a column)
	lda	#0x20
	sta	PPUADDR
	lda	#0x1F
	sta	PPUADDR
	ldx	#CON_ROWS
	lda	#TILE_MARK
4$:	sta	PPUDATA
	dex
	bne	4$
	stx	PPUCTRL
	sty	OAMADDR		; no sprite on the screen (y = 0xFF)
	lda	#0xFF
3$:	sta	OAMDATA
	inx
	bne	3$
	rts

; void ppu_job(unsigned addr, unsigned char n): the first n bytes of ppu_job_buf to the PPU's memory at addr, in the
; next vertical blank. Returns when it is done.
_ppu_job::
	sta	ppu_job_a
	stx	ppu_job_a+1
	lda	_ppu_job_PARM_2
	sta	ppu_job_n
1$:	lda	ppu_job_n
	bne	1$
	rts

;-------------------------------------------------------------------
; int drv_putc(int c): the DRIVER's character out, what a command's putchar is (A / X = c, given back).
; The usual case, a printable character that goes to the screen while no sequence is being read (con.c), goes
; straight into the ring: no bank is changed and no C runs (C here would need its statics placed by
; tools/cstack.py, which does not see this call). The rest: gate.c drv_putc_c.
_drv_putc::
	sta	drvp_c
	stx	drvp_c+1
	cmp	#0x20
	bcc	1$
	cmp	#0x7F
	bcs	1$
	lda	_con_esc
	bne	1$
	lda	_redir_on	; src/io.c: "> file"
	bne	1$
	ldx	KW_CURRENT
	lda	KW_OUTROUTE,x	; the task's output: 0 = the console
	bne	1$
	lda	drvp_c
	sta	_con_trace
	jsr	_con_out
	lda	drvp_c
	ldx	drvp_c+1
	rts
1$:	lda	drvp_c
	ldx	drvp_c+1
	jmp	_drv_putc_c

; void con_out(unsigned char c): into the ring; waits while it is full (the NMI empties it). The characters
; come from con.c (con_putc), with its codes: 0x02 = clear to the end of the line, 0x80 + row, 0xA0 + column.
_con_out::
	pha
	lda	*con_head
	clc
	adc	#1
	and	#CON_RING-1
	tax
1$:	cpx	*con_tail
	beq	1$
	ldy	*con_head
	pla
	sta	con_buf,y
	stx	*con_head
	rts

; no keys yet (the pad and the soft keyboard come next)
;-------------------------------------------------------------------
; void nes_map(unsigned char blk): the bank of the cartridge RAM at 0x6000 (never while the SD's /CS is low)
_nes_map::
	and	#3
	sta	*nes_t
	lda	*io_shadow
	and	#0xFC
	ora	*nes_t
	sta	*io_shadow
	sta	IOLATCH
	rts

; unsigned char gb_peek(unsigned char blk, unsigned addr) / void gb_poke(unsigned char blk, unsigned addr,
; unsigned char v): one byte of another bank (src/pipe.c: the buffer of a pipe). The kernel's bank is mapped again.
_gb_peek::
	jsr	_nes_map
	ldy	#0
	lda	[*_gb_peek_PARM_2],y
	pha
	tya
	jsr	_nes_map
	pla
	rts
_gb_poke::
	jsr	_nes_map
	ldy	#0
	lda	_gb_poke_PARM_3
	sta	[*_gb_poke_PARM_2],y
	tya
	jmp	_nes_map

; void nes_bput(unsigned char blk, unsigned addr, unsigned char n): the first n bytes of nes_bridge to addr in
; the bank blk. The kernel's bank is mapped again.
_nes_bput::
	jsr	_nes_map
	ldy	#0
1$:	cpy	_nes_bput_PARM_3
	beq	2$
	lda	_nes_bridge,y
	sta	[*_nes_bput_PARM_2],y
	iny
	bne	1$
2$:	lda	#0
	jmp	_nes_map

;-------------------------------------------------------------------
; Overlays. An entry (tools/ovl.py) is: jsr ovl_enter / .db overlay / .dw address. The function is called with
; A, X and Y as they were, and returns to the entry's caller with A and X (and SDCC's zero page for longer
; results) as it left them. An overlay may call a function of another one: when that returns, the first is read again.
ovl_enter::
	sta	ovl_a
	stx	ovl_x
	sty	ovl_y
	pla
	sta	*ovl_ptr
	pla
	sta	*ovl_ptr+1	; the byte before the entry's data
	ldy	#3
	lda	[*ovl_ptr],y
	sta	ovl_t+1
	dey
	lda	[*ovl_ptr],y
	sta	ovl_t
	dey
	lda	[*ovl_ptr],y	; the overlay
	tax
	lda	ovl_act
	pha			; the overlay of the caller
	stx	ovl_act
	cpx	ovl_cur
	beq	1$
	txa
	jsr	ovl_load
1$:	lda	ovl_a
	ldx	ovl_x
	ldy	ovl_y
	jsr	3$
	sta	ovl_a
	pla
	sta	ovl_act
	beq	2$		; the caller is not in an overlay
	cmp	ovl_cur
	beq	2$
	stx	ovl_x
	jsr	ovl_load	; the caller's overlay was replaced meanwhile
	ldx	ovl_x
2$:	lda	ovl_a
	rts
3$:	jmp	[ovl_t]

; A = the overlay (1..): read it into the slot. ovl_tab (generated, filled in by tools/mknes.py): 5 bytes each,
; the CHR bank as bits of the latch, the address in the CHR ROM (high, low), the number of groups of 8 bytes.
ovl_load:
	sta	ovl_cur
	sec
	sbc	#1
	sta	ovc_i
	sta	ovl_n
	asl	a
	asl	a
	clc
	adc	ovl_n
	tay
	lda	ovl_tab,y
	sta	ovl_bank
	lda	ovl_tab+1,y
	sta	ovl_src+1
	lda	ovl_tab+2,y
	sta	ovl_src
	lda	ovl_tab+3,y
	sta	ovl_n
	lda	ovl_tab+4,y
	sta	ovl_n+1
	; its pages: (groups + 31) / 32
	lda	ovl_n
	clc
	adc	#31
	lda	ovl_n+1
	adc	#0
	sta	ovc_pg
	lda	ovl_n
	clc
	adc	#31
	and	#0xE0
	asl	a
	rol	ovc_pg
	asl	a
	rol	ovc_pg
	asl	a
	rol	ovc_pg
	jsr	ovc_check
	lda	_kbd_on		; with the keyboard shown the CPU is the NMI's: the CHR ROM is read in the
	bne	3$		; keyboard's rows (OVL_BIG), which is faster then than a copy between banks
	ldx	ovc_i
	lda	ovc_bank,x
	beq	3$
	; kept in a bank: copied from there
	ora	*io_shadow
	sta	ovc_ls
	lda	ovc_hi,x
	sta	*sd_ptr+1
	lda	#>OVL_SLOT
	sta	*ovl_ptr+1
	jsr	ovc_ldset
	jmp	ovc_copy
3$:	lda	#<OVL_SLOT
	sta	*ovl_ptr
	lda	#>OVL_SLOT
	sta	*ovl_ptr+1
	inc	ovl_go
1$:	lda	ovl_go		; the NMI reads it, one piece in each vertical blank
	bne	1$
	lda	_kbd_on
	beq	9$
	rts
9$:	; keep it in a free bank, the last one first (the shell takes the first): where it fits, else in one
	; emptied for it
	ldx	#3
4$:	jsr	ovc_free
	bne	5$
	lda	ovc_used,x
	clc
	adc	ovc_pg
	cmp	#0x21
	bcc	7$
5$:	dex
	bne	4$
	ldx	#3
6$:	jsr	ovc_free
	beq	8$
	dex
	bne	6$
	rts			; no bank is free
8$:	jsr	ovc_drop
7$:	txa
	ldy	ovc_i
	sta	ovc_bank,y
	lda	ovc_used,x
	clc
	adc	#0x60
	sta	ovc_hi,y
	sta	*sd_ptr+1
	lda	ovc_used,x
	clc
	adc	ovc_pg
	sta	ovc_used,x
	txa
	ora	*io_shadow
	sta	ovc_ld
	lda	*io_shadow	; read from bank 0 (mapped now)
	sta	ovc_ls
	lda	#>OVL_SLOT
	sta	*ovl_ptr+1
	; slot -> bank: swap the pointers' roles
	lda	*sd_ptr+1
	ldx	*ovl_ptr+1
	sta	*ovl_ptr+1
	stx	*sd_ptr+1
	jmp	ovc_copy

; ovc_ldset: the copy writes to bank 0
ovc_ldset:
	lda	*io_shadow
	sta	ovc_ld
	rts

; ovc_copy: ovc_pg pages from sd_ptr (page) with the latch ovc_ls to ovl_ptr (page) with the latch ovc_ld, two
; bytes for each change of the bank. Only the bank bits change (/CS stays high: the clocks are ignored); the NMI
; does not write the latch meanwhile (ovl_go is 0). Bank 0 is mapped again at the end.
ovc_copy:
	lda	#0
	sta	*sd_ptr
	sta	*ovl_ptr
	ldy	#0
1$:	lda	ovc_ls
	sta	IOLATCH
	lda	[*sd_ptr],y
	tax
	iny
	lda	[*sd_ptr],y
	pha
	lda	ovc_ld
	sta	IOLATCH
	pla
	sta	[*ovl_ptr],y
	dey
	txa
	sta	[*ovl_ptr],y
	iny
	iny
	bne	1$
	inc	*sd_ptr+1
	inc	*ovl_ptr+1
	dec	ovc_pg
	bne	1$
	lda	*io_shadow
	sta	IOLATCH
	rts

; ovc_check: the banks a task (or a pipe's buffer) has, or a command is being loaded into, lose what they keep
ovc_check:
	ldx	_nes_ovc_excl
	beq	1$
	lda	KW_PIDTAB,x
	beq	1$
	lda	#0		; that command's task is there now: its bank is seen as any other
	sta	_nes_ovc_excl
1$:	ldx	#3
2$:	jsr	ovc_free
	beq	3$
	jsr	ovc_drop
3$:	dex
	bne	2$
	rts

; ovc_free: Z = bank X may keep overlays
ovc_free:
	lda	KW_PIDTAB,x
	bne	1$
	cpx	_nes_ovc_excl
	bne	2$
	lda	#1		; Z = 0
1$:	rts
2$:	lda	#0
	rts

; ovc_drop: bank X keeps nothing (X is kept)
ovc_drop:
	lda	ovc_used,x
	beq	3$
	lda	#0
	sta	ovc_used,x
	ldy	#15
1$:	txa
	cmp	ovc_bank,y
	bne	2$
	lda	#0
	sta	ovc_bank,y
2$:	dey
	bpl	1$
3$:	rts

; void nes_ovc_drop(unsigned char blk) (kexec.c): a command is about to be loaded into the bank blk
_nes_ovc_drop::
	sta	_nes_ovc_excl
	tax
	jmp	ovc_drop

;-------------------------------------------------------------------
; The SD card: SPI mode 3 by bit-banging. A write to the latch is one clock pulse with MOSI = bit 2; the bit the
; card answers is on bit 7 of the buffer after it.
; unsigned char sd_spi(unsigned char out): one byte out, one byte in
_sd_spi::
	sta	*sd_out
	ldy	#8
1$:	lda	*io_shadow
	and	#0xFB
	asl	*sd_out
	bcc	2$
	ora	#0x04
2$:	sta	IOLATCH
	lda	#0x7F
	cmp	IOLATCH		; carry = not MISO
	rol	*sd_in
	dey
	bne	1$
	lda	*sd_in
	eor	#0xFF
	rts

; void sd_cs(unsigned char high): the card's /CS (1 = not selected). MOSI is left high.
; The write that takes /CS low is a clock too: 7 more follow, so that the card has seen a whole byte of ones
; and the bytes after it are where the card expects them.
_sd_cs::
	tax
	lda	*io_shadow
	ora	#0x0C
	cpx	#0
	bne	1$
	and	#0xF7
	ldx	#7
	.byte	0x2C		; bit abs: skips the next instruction
1$:	ldx	#0
	sta	*io_shadow
2$:	sta	IOLATCH
	dex
	bpl	2$
	rts

; void sd_rdblk(unsigned char *buf): 512 bytes from the card (MOSI high)
_sd_rdblk::
	sta	*sd_ptr
	stx	*sd_ptr+1
	ldx	*io_shadow	; MOSI is high in the shadow while a card is selected (sd_cs)
	ldy	#0
	jsr	1$
	inc	*sd_ptr+1
1$:	lda	#0x7F
	stx	IOLATCH
	cmp	IOLATCH
	rol	*sd_in
	stx	IOLATCH
	cmp	IOLATCH
	rol	*sd_in
	stx	IOLATCH
	cmp	IOLATCH
	rol	*sd_in
	stx	IOLATCH
	cmp	IOLATCH
	rol	*sd_in
	stx	IOLATCH
	cmp	IOLATCH
	rol	*sd_in
	stx	IOLATCH
	cmp	IOLATCH
	rol	*sd_in
	stx	IOLATCH
	cmp	IOLATCH
	rol	*sd_in
	stx	IOLATCH
	cmp	IOLATCH
	rol	*sd_in
	lda	*sd_in
	eor	#0xFF
	sta	[*sd_ptr],y
	iny
	bne	1$
	rts

; void sd_wrblk(const unsigned char *buf): 512 bytes to the card
_sd_wrblk::
	sta	*sd_ptr
	stx	*sd_ptr+1
	ldy	#0
	jsr	1$
	inc	*sd_ptr+1
1$:	lda	[*sd_ptr],y
	sty	*sd_y		; sd_spi uses Y
	jsr	_sd_spi
	ldy	*sd_y
	iny
	bne	1$
	rts
