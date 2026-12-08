; cscalls.asm - read by tools/cstack.py only, never assembled: calls that crt0.s makes from a function C code
; calls, so that the compiled stack places the callee after that function's callers.
	.area CODE
_drv_putc:
	jmp	_drv_putc_c
