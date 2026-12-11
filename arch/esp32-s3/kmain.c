/* arch/esp32-s3 kmain.c
 * Comes from crt0.S (shared with arch/esp32-wroom-32e).  Stops the
 * watchdogs, arms the tick, marks slot0 runnable and goes on to the shared
 * src/ init().  The C entered from the exception code in crt0.S lives here
 * too (esp32_irq / esp32_fault / esp32_panic).
 */
#include "kmem.h"
#include "io.h"
#include "kernel.h"

#define REG(a) (*(volatile unsigned long *)(a))

#define RSR(r)     ({ unsigned long _v; __asm__ volatile ("rsr." #r " %0" : "=r"(_v)); _v; })
#define WSR(r, v)  __asm__ volatile ("wsr." #r " %0\n\trsync" :: "r"((unsigned long)(v)))

#define TIMER_BIT     (1UL << TIMER_INTNO)
static unsigned long tick_cycles = CPU_HZ / TICK_HZ;

/* Other interrupts (the UART).  Index = CPU interrupt number. */
static struct { void (*f)(void *); void *arg; } isr_tab[32];
void esp32_set_isr(int n, void (*f)(void *), void *arg)
{
    if (n >= 0 && n < 32 && n != TIMER_INTNO) { isr_tab[n].f = f; isr_tab[n].arg = arg; }
}
int esp32_has_isr(int n)
{
    return n == TIMER_INTNO || (n >= 0 && n < 32 && isr_tab[n].f != 0);
}
void esp32_ints_on(unsigned long mask)
{
    unsigned long ps;
    __asm__ volatile ("rsil %0, 15" : "=r"(ps) :: "memory");
    WSR(intenable, RSR(intenable) | mask);
    __asm__ volatile ("wsr.ps %0\n\trsync" :: "r"(ps) : "memory");
}
void esp32_ints_off(unsigned long mask)
{
    unsigned long ps;
    __asm__ volatile ("rsil %0, 15" : "=r"(ps) :: "memory");
    WSR(intenable, RSR(intenable) & ~mask);
    __asm__ volatile ("wsr.ps %0\n\trsync" :: "r"(ps) : "memory");
}

extern void init(void);        /* src/init.c */
extern void con_putc(char c);  /* console.c */
extern void con_poll_rx(void); /* console.c */

static void wdt_off(void)
{
    REG(TIMG0_WDTWPROTECT) = WDT_WKEY;
    REG(TIMG0_WDTCONFIG0)  = 0;
    REG(TIMG0_WDTWPROTECT) = 0;
    REG(TIMG1_WDTWPROTECT) = WDT_WKEY;
    REG(TIMG1_WDTCONFIG0)  = 0;
    REG(TIMG1_WDTWPROTECT) = 0;
    REG(RTC_WDTWPROTECT)   = WDT_WKEY;
    REG(RTC_WDTCONFIG0)    = 0;
    REG(RTC_WDTWPROTECT)   = 0;
    /* The super watchdog cannot be stopped, only fed by hardware. */
    REG(RTC_SWD_WPROTECT)  = SWD_WKEY;
    REG(RTC_SWD_CONF)     |= SWD_AUTO_FEED_EN;
    REG(RTC_SWD_WPROTECT)  = 0;
}

/* Level-1 interrupt (crt0.S exc_irq, interrupts masked).  Same as the ESP32
 * port: catch the timer up to CCOUNT after long masked stretches (flash erase). */
void esp32_irq(void)
{
    unsigned long pend = RSR(interrupt) & RSR(intenable);

    if (pend & TIMER_BIT) {
        unsigned long cmp = RSR(ccompare0);
        do {
            cmp += tick_cycles;
            WSR(ccompare0, cmp);
            plt_interrupt();
        } while ((long)(RSR(ccount) - cmp) >= 0);
        pend &= ~TIMER_BIT;
        con_poll_rx();
    }
    while (pend) {
        int n = __builtin_ctz(pend);
        pend &= pend - 1;
        if (isr_tab[n].f)
            isr_tab[n].f(isr_tab[n].arg);
        else
            WSR(intenable, RSR(intenable) & ~(1UL << n));
    }
}

static void rputs(const char *s)
{
    for (; *s; s++) {
        if (*s == '\n') con_putc('\r');
        con_putc(*s);
    }
}

static void rhex(unsigned long v, int digits)
{
    while (digits--)
        con_putc("0123456789ABCDEF"[(v >> (digits * 4)) & 0xF]);
}

static void report(unsigned long what, unsigned long pc, unsigned long vaddr)
{
    rputs("\n*** EXC cause=");  rhex(what, 2);
    rputs(" PC=");              rhex(pc, 8);
    rputs(" VADDR=");           rhex(vaddr, 8);
    rputs(" slot=");            rhex(*(volatile unsigned char *)KW_CURRENT, 1);
    rputs(" ***\n");
}

void esp32_fault(unsigned long cause, unsigned long *frame, unsigned long vaddr)
{
    report(cause, frame[CTX_PC / 4], vaddr);
    if (*(volatile unsigned char *)KW_CURRENT != 0)
        return;
    rputs("kernel halted\n");
    for (;;)
        ;
}

void esp32_panic(unsigned long what, unsigned long pc, unsigned long vaddr, unsigned long cause)
{
    report(what, pc, vaddr);
    rputs("bad vector, exccause=");  rhex(cause, 2);
    rputs(". halted\n");
    for (;;)
        ;
}

void kmain(void)
{
    unsigned long mhz;

    wdt_off();
    {
        extern unsigned long esp32s3_clock_pll(unsigned long mhz);
        mhz = esp32s3_clock_pll(CPU_MHZ);       /* clock.c; Makefile CPU_MHZ */
    }
    if (mhz >= 10 && mhz <= 240)
        tick_cycles = mhz * 1000000UL / TICK_HZ;
    {
        extern void con_init(void);
        con_init();
    }
    rputs("\ntizix esp32-s3, cpu ");
    if (mhz >= 100)
        con_putc('0' + mhz / 100 % 10);
    if (mhz >= 10)
        con_putc('0' + mhz / 10 % 10);
    con_putc('0' + mhz % 10);
    rputs(" MHz\n");
    *(volatile unsigned char *)KW_PIDTAB = PID_IDLE;   /* slot0 = kernel/init */

    WSR(ccompare0, RSR(ccount) + tick_cycles);
    WSR(intenable, RSR(intenable) | TIMER_BIT);

#ifdef PLAT_SUBCORE
    {
        extern void subcore_init(void);
        subcore_init();                         /* core 1 waits for `tzsh -b` (subcore.c) */
    }
#endif
    init();

    for (;;)
        ;
}

#ifdef PLAT_WIFI
/* The WiFi libraries run from flash.  The ROM loader only loads the RAM
 * segments, so the cache MMU is set up here, when WiFi is brought up
 * (net/wifi.c), as on the ESP32 port.  From then on diskio.c stops the
 * caches around every flash read/write/erase (the same flash is behind them).
 * ESP-IDF v5.5: bootloader_support/src/bootloader_utility.c, hal/esp32s3. */
#define MMU_TABLE            0x600C5000UL
#define MMU_INVALID          (1UL << 14)
#define EXTMEM_DCACHE_CTRL1  0x600C4004UL
#define EXTMEM_ICACHE_CTRL1  0x600C4064UL
#define SHUT_CORE0_BUS       (1UL << 0)
extern unsigned long Cache_Disable_ICache(void);
extern unsigned long Cache_Disable_DCache(void);
extern void Cache_Enable_ICache(unsigned long autoload);
extern void Cache_Enable_DCache(unsigned long autoload);
extern void Cache_Invalidate_ICache_All(void);
extern void Cache_Invalidate_DCache_All(void);
extern void ROM_Boot_Cache_Init(void);
extern void Cache_Occupy_ICache_MEMORY(unsigned long low, unsigned long high);
extern void Cache_Set_ICache_Mode(unsigned long size, unsigned long ways, unsigned long line);

int esp32_cache_mapped;
static unsigned long ic_auto, dc_auto;

void esp32s3_cache_off(void)
{
    ic_auto = Cache_Disable_ICache();
    dc_auto = Cache_Disable_DCache();
}

void esp32s3_cache_on(void)
{
    Cache_Enable_DCache(dc_auto);
    Cache_Enable_ICache(ic_auto);
}

static void mmu_map(unsigned long vaddr, unsigned long off, unsigned long size)
{
    unsigned long e = (vaddr & 0x1FFFFFFUL) >> 16, n;
    for (n = 0; n < size >> 16; n++)
        REG(MMU_TABLE + 4 * (e + n)) = (off >> 16) + n;    /* flash page, valid */
}

void esp32_cache_map(void)
{
    unsigned long i;

    /* The ROM sets the cache up only for an image that came through the
     * second-stage loader; a RAM app has to do it (ESP-IDF hal/mmu_hal.c,
     * ESP_ROM_RAM_APP_NEEDS_MMU_INIT on the S3). */
    ROM_Boot_Cache_Init();
    /* Nor does it give the instruction cache its memory: without this the
     * data bus sees the flash and the instruction bus reads zeros.  16KB in
     * SRAM0 bank 0 (0x40370000-0x40373FFF, below the kernel), 8 ways, 32-byte
     * lines, as ESP-IDF's esp_config_instruction_cache_mode with the Arduino
     * settings. */
    Cache_Disable_ICache();
    Cache_Occupy_ICache_MEMORY(1 /* IBANK0 */, 0 /* none */);
    Cache_Set_ICache_Mode(0 /* HALF = 16KB */, 1 /* 8 ways */, 1 /* 32B */);
    esp32s3_cache_off();
    for (i = 0; i < 512; i++)
        REG(MMU_TABLE + 4 * i) = MMU_INVALID;
    mmu_map(IROM_VADDR, IROM_FLASH_OFF, IROM_FLASH_SIZE);
    mmu_map(DROM_VADDR, DROM_FLASH_OFF, DROM_FLASH_SIZE);
    Cache_Invalidate_ICache_All();
    Cache_Invalidate_DCache_All();
    REG(EXTMEM_ICACHE_CTRL1) &= ~SHUT_CORE0_BUS;
    REG(EXTMEM_DCACHE_CTRL1) &= ~SHUT_CORE0_BUS;
    esp32s3_cache_on();
    esp32_cache_mapped = 1;
}

/* net/wifi.c calls this just before bringing WiFi up (on the ESP32 it moves
 * to the 80MHz PLL).  The S3 is on the PLL from boot (clock.c); what it lacks
 * is the modem clock setup ESP-IDF's startup does (esp_system
 * port/soc/esp32s3/clk.c esp_perip_clk_init).  Without the WiFi clock bits
 * the MAC never answers (libpp hal_init waits for ever). */
void esp32_clock_pll(void)
{
    REG(0x600C0028) &= ~0xFFFUL;                        /* SYSTEM_BT_LPCK_DIV_NUM = 0 */
    REG(0x600C002C) = (REG(0x600C002C) & ~(0xFUL << 24)) | (1UL << 24);   /* LPCLK = RTC slow clock */
    REG(0x60026014) |= 0x00FB9FCFUL;                    /* SYSTEM_WIFI_CLK_EN */
}
#endif

