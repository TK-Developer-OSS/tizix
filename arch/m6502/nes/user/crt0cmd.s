;===================================================================
; crt0cmd.s - the start of a command on the NES (arch/m6502/nes), linked at 0x6000 (its bank of the cartridge RAM)
;   0x6000-0x601F : the header (src/kmem.h HDR_*). 0x10: the end of the command's memory (the kernel puts
;                   argv[] and its strings above it, at the top of the bank)
;   0x6020        : the entry. A = argc, X / Y = the address of argv[] (low / high)
;   The kernel's entries and the string functions are in the ROM (ksyms.s, made from the kernel's map), and so
;   are SDCC's temporaries REGTEMP and DPTR: a command shares them with the kernel.
;===================================================================
	.module crt0cmd
	.globl	_main, _main_PARM_2, _kexit
	.globl	s_XINIT, l_XINIT, s__DATA, s_BSS, l_BSS

	; the order of the areas: what is in the file first, then the memory that is not
	.area _CODE
	.area CODE
	.area RODATA
	.area XINIT
	.area _DATA
	.area DATA
	.area BSS
	.area MEMEND
	.area ZP      (PAG)
	.area OSEG    (PAG, OVR)

	.area MEMEND
c0_end:				; the end of the command's memory

	.area ZP      (PAG)
c0_p:	.ds	2
c0_q:	.ds	2
c0_n:	.ds	2

	.area _CODE
	.ds	0x10
	.dw	c0_end
	.ds	0x0E
_start:
	pha			; argc, argv: kept on the stack while the statics are set up
	txa
	pha
	tya
	pha
	; the statics with a value: XINIT -> _DATA
	lda	#<s_XINIT
	sta	*c0_p
	lda	#>s_XINIT
	sta	*c0_p+1
	lda	#<s__DATA
	sta	*c0_q
	lda	#>s__DATA
	sta	*c0_q+1
	lda	#<l_XINIT
	sta	*c0_n
	lda	#>l_XINIT
	sta	*c0_n+1
	ldy	#0
1$:	lda	*c0_n
	ora	*c0_n+1
	beq	3$
	lda	[*c0_p],y
	sta	[*c0_q],y
	inc	*c0_p
	bne	2$
	inc	*c0_p+1
2$:	inc	*c0_q
	bne	21$
	inc	*c0_q+1
21$:	lda	*c0_n
	bne	22$
	dec	*c0_n+1
22$:	dec	*c0_n
	jmp	1$
	; the others: 0
3$:	lda	#<s_BSS
	sta	*c0_q
	lda	#>s_BSS
	sta	*c0_q+1
	lda	#<l_BSS
	sta	*c0_n
	lda	#>l_BSS
	sta	*c0_n+1
4$:	lda	*c0_n
	ora	*c0_n+1
	beq	6$
	tya
	sta	[*c0_q],y
	inc	*c0_q
	bne	5$
	inc	*c0_q+1
5$:	lda	*c0_n
	bne	51$
	dec	*c0_n+1
51$:	dec	*c0_n
	jmp	4$
6$:	pla
	sta	_main_PARM_2+1
	pla
	sta	_main_PARM_2
	pla
	ldx	#0
	jsr	_main		; main(argc, argv)
	jmp	_kexit
