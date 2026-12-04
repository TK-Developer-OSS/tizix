;===================================================================
; gbsyms.s - the fixed kernel entry points a command links to (arch/z80-gb/<device>/crt0.s, 0x0150..)
;===================================================================
        .module gbsyms
___sdcc_call_hl == 0x0008
_kexit          == 0x0150
_kputchar       == 0x0153
_kgetchar       == 0x0156
_getticks       == 0x0159
_kprintf        == 0x015C
_time_get       == 0x015F
_time_set       == 0x0162
__divuint       == 0x0165
__moduint       == 0x0168
__divsint       == 0x016B
__modsint       == 0x016E
__divulong      == 0x0171
__mullong       == 0x0174
__mulint        == 0x0177
_drv_tbl        == 0x0180
