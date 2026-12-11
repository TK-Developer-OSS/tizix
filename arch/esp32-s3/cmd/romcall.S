/* arch/esp32-s3/cmd/romcall.S: call a ROM function (windowed ABI) from a
 * command (call0 ABI), for esp32d on the S3 (the ADC's analog I2C writes,
 * rom_i2c_writeReg_Mask).
 *
 *   unsigned long romcall(unsigned long fn, const unsigned long *args);
 *   args[0..5] become the ROM function's a2..a7.
 *
 *   Same idea as the call0 kernel's rom_call before #109 (git f17e719^,
 *   arch/esp32-wroom-32e/crt0.S): interrupts off while windows are in use,
 *   WINDOWSTART = only the current window, PS.WOE on, call4 (with call8 the
 *   overflow handler of this oldest frame would read a caller SP that does
 *   not exist).  The kernel's vectors handle the window overflows (the kernel
 *   is windowed since #109), so VECBASE is left alone.
 *   call4: the callee's a2..a7 are our a6..a11; our a4..a15 are clobbered,
 *   call0 needs a0 and a12..a15 kept.
 */
#define PS_WOE  (1 << 18)

    .text
    .global romcall
    .type   romcall, @function
    .align  4
romcall:
    addi    a1, a1, -32
    s32i    a0, a1, 0
    s32i    a12, a1, 4
    s32i    a13, a1, 8
    s32i    a14, a1, 12
    s32i    a15, a1, 16
    rsil    a6, 15
    s32i    a6, a1, 20                  /* the old PS (WOE = 0) */
    rsr.windowstart a6
    s32i    a6, a1, 24
    rsr.windowbase a6
    ssl     a6
    movi    a6, 1
    sll     a6, a6
    wsr.windowstart a6
    rsync
    rsr.ps  a6
    movi    a7, PS_WOE
    or      a6, a6, a7
    wsr.ps  a6
    rsync
    mov     a12, a2                     /* fn */
    l32i    a6, a3, 0
    l32i    a7, a3, 4
    l32i    a8, a3, 8
    l32i    a9, a3, 12
    l32i    a10, a3, 16
    l32i    a11, a3, 20
    callx4  a12
    mov     a2, a6
    l32i    a6, a1, 20
    wsr.ps  a6                          /* WOE off, INTLEVEL back */
    rsync
    l32i    a6, a1, 24
    wsr.windowstart a6
    rsync
    l32i    a0, a1, 0
    l32i    a12, a1, 4
    l32i    a13, a1, 8
    l32i    a14, a1, 12
    l32i    a15, a1, 16
    addi    a1, a1, 32
    ret
    .size   romcall, . - romcall
