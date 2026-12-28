/* arch/esp32-s3/cmd/esp32io.h: the GPIO layer shared by the device handlers
 * inside esp32d, ESP32-S3 version (arch/esp32-wroom-32e/cmd/esp32io.h picks
 * this one when ARCH_ESP32S3 is defined).
 *
 *   Registers from ESP-IDF v5.5 soc/esp32s3 (gpio_reg.h, io_mux_reg.h,
 *   system_reg.h); same values as arch/esp32-s3/gpio_hw.c.
 *
 *   GPIO 0-21 and 26-48 exist.  Refused: 26-37 (SPI flash and the octal
 *   PSRAM of the R8 modules) and 43/44 (UART0 = the console).
 */
#ifndef ESP32IO_S3_H
#define ESP32IO_S3_H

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
#define MUX_SEL_SHIFT       12
#define MUX_SEL_MASK        (7UL << 12)
#define MUX_FUNC_GPIO       1                                /* GPIO is function 1 on the S3 */

#define NPINS               49
#define pin_exists(p)       ((p) < NPINS && !((p) >= 22 && (p) <= 25))

/* RTC GPIOs (0-21): the pull-up/down may be taken from RTC_IO instead of
 * IO_MUX, as on the ESP32 (gpio.c prints a note) */
static int pin_is_rtc(unsigned p)
{
    return p <= 21;
}

/* 0 = usable / otherwise the reason */
static const char *pin_check(unsigned p, int out)
{
    (void)out;
    if (!pin_exists(p))                     return "no such GPIO";
    if (p >= 26 && p <= 37)                 return "GPIO26-37 are the SPI flash / PSRAM (refused)";
    if (p == 43 || p == 44)                 return "GPIO43/44 are the console UART (refused)";
    return 0;
}

/* Make the pin a GPIO (input always enabled).  GPIO1-10 may have been
 * handed to RTC_IO by esp32-adc (TOUCH_PADn MUX_SEL, bit 19); take them back,
 * or neither the GPIO matrix output nor the input reaches the pad. */
#define RTCIO_TOUCH_PAD(n)  (0x60008400UL + 0x84 + 4 * (n))
static void pin_gpio(unsigned p)
{
    if (p >= 1 && p <= 10)
        REG(RTCIO_TOUCH_PAD(p)) &= ~(1UL << 19);
    REG(IO_MUX(p)) = (REG(IO_MUX(p)) & ~MUX_SEL_MASK) | ((unsigned long)MUX_FUNC_GPIO << MUX_SEL_SHIFT) | MUX_IE;
}

/* pull: 0 = none / 1 = pull-up / 2 = pull-down */
static void pin_pull(unsigned p, int pull)
{
    unsigned long v = REG(IO_MUX(p)) & ~(MUX_WPU | MUX_WPD);
    if (pull == 1) v |= MUX_WPU;
    if (pull == 2) v |= MUX_WPD;
    REG(IO_MUX(p)) = v;
}

static void pin_output(unsigned p, int on)
{
    pin_gpio(p);
    REG(GPIO_OUT_SEL(p)) = SIG_GPIO_OUT;
    if (on) {
        if (p < 32) REG(GPIO_ENABLE_W1TS) = 1UL << p; else REG(GPIO_ENABLE1_W1TS) = 1UL << (p - 32);
    } else {
        if (p < 32) REG(GPIO_ENABLE_W1TC) = 1UL << p; else REG(GPIO_ENABLE1_W1TC) = 1UL << (p - 32);
    }
}

static void pin_set(unsigned p, int v)
{
    if (p < 32) REG(v ? GPIO_OUT_W1TS : GPIO_OUT_W1TC) = 1UL << p;
    else        REG(v ? GPIO_OUT1_W1TS : GPIO_OUT1_W1TC) = 1UL << (p - 32);
}

static int pin_get(unsigned p)
{
    return p < 32 ? (int)((REG(GPIO_IN) >> p) & 1) : (int)((REG(GPIO_IN1) >> (p - 32)) & 1);
}

static int pin_is_output(unsigned p)
{
    return p < 32 ? (int)((REG(GPIO_ENABLE) >> p) & 1) : (int)((REG(GPIO_ENABLE1) >> (p - 32)) & 1);
}

/* A number argument (decimal, or hex with 0x) */
static unsigned long num(const char *s)
{
    unsigned long v = 0;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        for (s += 2; *s; s++) {
            int d = (*s >= '0' && *s <= '9') ? *s - '0' : (*s >= 'a' && *s <= 'f') ? *s - 'a' + 10
                  : (*s >= 'A' && *s <= 'F') ? *s - 'A' + 10 : -1;
            if (d < 0) break;
            v = v * 16 + (unsigned long)d;
        }
        return v;
    }
    while (*s >= '0' && *s <= '9')
        v = v * 10 + (unsigned long)(*s++ - '0');
    return v;
}

static int isnum(const char *s)
{
    return s && *s >= '0' && *s <= '9';
}

/* CPU MHz = CCOUNT ticks per us, from the clock registers.
 *   SYSTEM_SYSCLK_CONF SOC_CLK_SEL (bit 11-10): 0 = XTAL / 1 = PLL
 *   PLL: SYSTEM_CPU_PER_CONF CPUPERIOD_SEL (bit 1-0) 0 = 80 / 1 = 160 / 2 = 240,
 *        PLL_FREQ_SEL (bit 2) 0 = 320MHz PLL (then 80 / 160)
 *   XTAL: 40MHz / (PRE_DIV_CNT + 1) */
#define SYSTEM_CPU_PER_CONF 0x600C0010UL
#define SYSTEM_SYSCLK_CONF  0x600C0060UL
static unsigned long cpu_mhz(void)
{
    unsigned long sc = REG(SYSTEM_SYSCLK_CONF), pc = REG(SYSTEM_CPU_PER_CONF);
    if (((sc >> 10) & 3) == 1) {
        static const unsigned char pll[4] = { 80, 160, 240, 240 };
        unsigned long m = pll[pc & 3];
        return (pc & 4) ? m : (m == 240 ? 160 : m);
    }
    return 40 / ((sc & 0x3FF) + 1);
}

/* Busy wait of about us microseconds (bit-banged I2C / SPI timing) */
static void udelay(unsigned us)
{
    unsigned long t0, t, n = (unsigned long)us * cpu_mhz();
    __asm__ volatile ("rsr.ccount %0" : "=r"(t0));
    do { __asm__ volatile ("rsr.ccount %0" : "=r"(t)); } while (t - t0 < n);
}

#endif
