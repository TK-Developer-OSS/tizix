/* arch/esp32-s3 gpio_hw.c - hooks for /dev/gpio (src/gpiodev.h)
 *
 *   Same behaviour as arch/esp32-wroom-32e/gpio_hw.c with the S3 registers
 *   (ESP-IDF v5.5 soc/esp32s3 gpio_reg.h / io_mux_reg.h).  The IO_MUX bits
 *   are laid out as on the ESP32; the GPIO function is number 1 here.
 *   GPIO 0-21 and 26-48 exist.
 */
#include "gpiodev.h"

#define REG(a)              (*(volatile unsigned long *)(a))

#define GPIO_BASE           0x60004000UL
#define GPIO_OUT            (GPIO_BASE + 0x04)
#define GPIO_OUT_W1TS       (GPIO_BASE + 0x08)
#define GPIO_OUT_W1TC       (GPIO_BASE + 0x0C)
#define GPIO_OUT1           (GPIO_BASE + 0x10)
#define GPIO_OUT1_W1TS      (GPIO_BASE + 0x14)
#define GPIO_OUT1_W1TC      (GPIO_BASE + 0x18)
#define GPIO_ENABLE         (GPIO_BASE + 0x20)
#define GPIO_ENABLE_W1TS    (GPIO_BASE + 0x24)
#define GPIO_ENABLE_W1TC    (GPIO_BASE + 0x28)
#define GPIO_ENABLE1        (GPIO_BASE + 0x2C)
#define GPIO_ENABLE1_W1TS   (GPIO_BASE + 0x30)
#define GPIO_ENABLE1_W1TC   (GPIO_BASE + 0x34)
#define GPIO_IN             (GPIO_BASE + 0x3C)
#define GPIO_IN1            (GPIO_BASE + 0x40)
#define GPIO_OUT_SEL(n)     (GPIO_BASE + 0x554 + 4 * (n))   /* GPIO_FUNCn_OUT_SEL_CFG */
#define SIG_GPIO_OUT        256

#define IO_MUX(n)           (0x60009000UL + 0x04 + 4 * (n))
#define MUX_WPD             (1UL << 7)
#define MUX_WPU             (1UL << 8)
#define MUX_IE              (1UL << 9)
#define MUX_SEL_MASK        (7UL << 12)
#define MUX_FUNC_GPIO       1

unsigned gpio_npins(void) { return 49; }

/* Refused: the flash and the octal PSRAM of the S3R8 (26-37), the console
 * UART (43/44). */
const char *pin_check(unsigned p, int out)
{
    (void)out;
    if (p > 48 || (p >= 22 && p <= 25))  return "no such GPIO";
    if (p >= 26 && p <= 37)               return "GPIO26-37 are the SPI flash / PSRAM (refused)";
    if (p == 43 || p == 44)               return "GPIO43/44 are the console UART (refused)";
    return 0;
}

static void pin_gpio(unsigned p)
{
    REG(IO_MUX(p)) = (REG(IO_MUX(p)) & ~MUX_SEL_MASK) | ((unsigned long)MUX_FUNC_GPIO << 12) | MUX_IE;
}

void pin_pull(unsigned p, int pull)
{
    unsigned long v = REG(IO_MUX(p)) & ~(MUX_WPU | MUX_WPD);
    if (pull == 1) v |= MUX_WPU;
    if (pull == 2) v |= MUX_WPD;
    REG(IO_MUX(p)) = v;
}

void pin_output(unsigned p, int on)
{
    pin_gpio(p);
    REG(GPIO_OUT_SEL(p)) = SIG_GPIO_OUT;
    if (on) {
        if (p < 32) REG(GPIO_ENABLE_W1TS) = 1UL << p; else REG(GPIO_ENABLE1_W1TS) = 1UL << (p - 32);
    } else {
        if (p < 32) REG(GPIO_ENABLE_W1TC) = 1UL << p; else REG(GPIO_ENABLE1_W1TC) = 1UL << (p - 32);
    }
}

void pin_set(unsigned p, int v)
{
    if (p < 32) REG(v ? GPIO_OUT_W1TS : GPIO_OUT_W1TC) = 1UL << p;
    else        REG(v ? GPIO_OUT1_W1TS : GPIO_OUT1_W1TC) = 1UL << (p - 32);
}

int pin_is_output(unsigned p)
{
    return p < 32 ? (int)((REG(GPIO_ENABLE) >> p) & 1) : (int)((REG(GPIO_ENABLE1) >> (p - 32)) & 1);
}

/* Outputs: the driven value.  Inputs: the pad (input enable set, function untouched). */
int pin_get(unsigned p)
{
    if (pin_is_output(p))
        return p < 32 ? (int)((REG(GPIO_OUT) >> p) & 1) : (int)((REG(GPIO_OUT1) >> (p - 32)) & 1);
    REG(IO_MUX(p)) |= MUX_IE;
    return p < 32 ? (int)((REG(GPIO_IN) >> p) & 1) : (int)((REG(GPIO_IN1) >> (p - 32)) & 1);
}
