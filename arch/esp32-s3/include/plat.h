#ifndef _PLAT_H
#define _PLAT_H
/* ============================================================================
 * arch/esp32-s3 board map
 *
 * ESP32-S3 (Xtensa LX7 dual core, 512KB SRAM) running tizix bare metal, like
 * arch/esp32-wroom-32e: no ESP-IDF / FreeRTOS, the APP CPU stays held by the
 * ROM, everything runs on the PRO CPU.  crt0.S, loader.c, diskio.c and the
 * command tools are shared with arch/esp32-wroom-32e (the LX7 here has the
 * same vector layout, windowed registers, loops and CCOMPARE0 on int 6).
 *
 * Boot: the ROM first-stage loader reads the esptool image at flash 0x0
 * (on the ESP32 it was 0x1000), copies its segments to SRAM and jumps to
 * the entry.  No second-stage bootloader.
 *
 * Memory (keep in step with link-kernel.ld and the Makefile UTBASE/UDBASE).
 * SRAM1 is one block seen at two addresses: data bus 0x3FC88000- and
 * instruction bus 0x40378000- (IBUS = DBUS + 0x6F0000).  Addresses below
 * are on the data bus unless marked IBUS.
 *   0x3FC88000 48KB   kernel code (IBUS 0x40378000)
 *   0x3FC94000 64KB   kernel data + bss + stack
 *   0x3FCA4000 80KB   process code slots, 5 x 16KB (IBUS 0x40394000)
 *   0x3FCB8000 80KB   process data slots, 5 x 16KB
 *   0x3FCCC000-0x3FCE9700 (117KB) heap for the WiFi libraries (net/osal.c _sbrk)
 *   0x3FCE9700-       ROM stacks, .bss and .data: do not touch
 * SRAM0 (0x40370000-, 32KB) is left to the ROM instruction cache, SRAM2
 * (0x3FCF0000-, 64KB) to the data cache.  PSRAM (8MB on the S3R8) is not
 * mapped yet.
 * ========================================================================= */

/* Exception frame: same layout as arch/esp32-wroom-32e (crt0.S, loader.c). */
#define CTX_A(n)         ((n) * 4)
#define CTX_PC           64
#define CTX_PS           68
#define CTX_SAR          72
#define CTX_LBEG         76
#define CTX_LEND         80
#define CTX_LCOUNT       84
#define CTX_CAUSE        88
#define CTX_VADDR        92
#define CTX_SIZE         112

#define PS_EXCM          0x00000010
#define PS_UM            0x00000020
#define PS_WOE           0x00040000

/* Core 1 runs `tzsh -b` scripts (subcore.c, #421).  Here, outside the C-only
 * part: crt0.S tests it. */
#define PLAT_SUBCORE      1   /* core 1 runs `tzsh -b` scripts (subcore.c, #421) */

/* CCOMPARE0 = CPU timer 0 (interrupt 6, level 1), the tick. */
#define TIMER_INTNO      6

#ifndef __ASSEMBLER__

#define IBUS_DBUS_OFFSET 0x6F0000UL
#define IRAM_ORIGIN      0x40378000UL
#define DRAM_ORIGIN      0x3FC94000UL
#define DRAM_SIZE        0x10000UL

/* One slot = 16KB of code + 16KB of data (same split as the ESP32 port). */
#define PROC_DATA_BASE   0x3FCB8000UL
#define PROC_DATA_SIZE   0x4000UL
#define PROC_TEXT_BASE   0x40394000UL           /* IBUS */
#define PROC_TEXT_SIZE   0x4000UL

/* loader.c writes command code straight to the IBUS addresses with 32-bit
 * stores.  That works on the chip (checked 2026-12-09), and QEMU's esp32s3
 * model needs it: there the IBUS and DBUS ranges are separate memories, so
 * code written through the data-bus alias is not seen by instruction fetch. */

/* CPU clock as the ROM leaves it.  kmain.c reads the real value from the
 * ROM (ets_get_cpu_frequency) and falls back to this. */
#define CPU_HZ           40000000UL

/* UART0 (the ROM leaves it at 115200 8N1.  U0TXD=GPIO43 / U0RXD=GPIO44, on the
 * "UART" USB port of the dev boards: CH343 / CP2102). */
#define UART0_BASE       0x60000000UL
#define UART0_FIFO       (UART0_BASE + 0x00)
#define UART0_INT_ENA    (UART0_BASE + 0x0C)
#define UART0_INT_CLR    (UART0_BASE + 0x10)
#define UART0_STATUS     (UART0_BASE + 0x1C)   /* bit9-0 RXFIFO_CNT / bit25-16 TXFIFO_CNT */
#define UART0_CONF1      (UART0_BASE + 0x24)
#define UART0_MEM_CONF   (UART0_BASE + 0x60)
#define UART_FIFO_LEN    128
#define UART_RXCNT(s)    ((s) & 0x3FFUL)
#define UART_TXCNT(s)    (((s) >> 16) & 0x3FFUL)

/* Disk = SPI flash 0x100000-0x400000 (Makefile DISK_OFF / DISK_KB). */
#define DISK_FLASH_OFF   0x100000UL
#define DISK_FLASH_SIZE  0x300000UL

/* WiFi (PLAT_WIFI): the WiFi libraries run from flash through the cache
 * (kmain.c esp32_cache_map; the Makefile writes drom.bin / irom.bin here).
 * IROM and DROM share one MMU table of 64KB pages (entry = address bits
 * 24-16), so DROM starts after the IROM pages. */
#define IROM_VADDR       0x42000000UL
#define IROM_FLASH_OFF   0x440000UL
#define IROM_FLASH_SIZE  0x100000UL    /* MMU entries 0-15 */
#define DROM_VADDR       0x3C100000UL
#define DROM_FLASH_OFF   0x400000UL
#define DROM_FLASH_SIZE  0x040000UL    /* MMU entries 16-19 */

/* Watchdogs.  The ROM leaves the RTC WDT, the TIMG0 MWDT and the super
 * watchdog (SWD) running on a flash boot. */
#define WDT_WKEY          0x50D83AA1UL
#define TIMG0_WDTCONFIG0  0x6001F048UL
#define TIMG0_WDTWPROTECT 0x6001F064UL
#define TIMG1_WDTCONFIG0  0x60020048UL
#define TIMG1_WDTWPROTECT 0x60020064UL
#define RTC_WDTCONFIG0    0x60008098UL
#define RTC_WDTWPROTECT   0x600080B0UL
#define RTC_SWD_CONF      0x600080B4UL
#define RTC_SWD_WPROTECT  0x600080B8UL
#define SWD_WKEY          0x8F1D312AUL
#define SWD_AUTO_FEED_EN  (1UL << 31)

/* ---- what this port is to the shared src/ (see arch/m68k-mega/include/plat.h) ---- */
#define PLAT_FLAT32       1
#define PLAT_NSLOT        6
#define PLAT_SLOT_ADDR(n) (PROC_DATA_BASE + ((unsigned long)(n) - 1UL) * PROC_DATA_SIZE)
#define PROC_SLOT_KB      32
#define PLAT_GPIODEV      1   /* /dev/gpio, /dev/gpio/N (src/gpiodev.c + gpio_hw.c) */
#define PLAT_DEVD         "esp32d" /* /dev/rgb: writes go to this driver process by mailbox (src/dev.c, #419) */

#define IRQ_OFF()  do { unsigned long _ps; \
                        __asm__ volatile ("rsil %0, 15" : "=r"(_ps) :: "memory"); } while (0)
#define IRQ_ON()   do { unsigned long _ps; \
                        __asm__ volatile ("rsil %0, 0" : "=r"(_ps) :: "memory"); } while (0)
/* Yield from a wait loop: syscall with number 0xFFFFFFFF (crt0.S exc_yield). */
#define KYIELD()   do { register unsigned long _f __asm__ ("a2") = 0xFFFFFFFFUL; \
                        __asm__ volatile ("syscall" : "+r"(_f) :: "memory"); } while (0)

/* WiFi (PLAT_WIFI, set by the Makefile when the S3 libraries are found).
 * Same as the ESP32 port: src/init.c PLAT_LATE_INIT (after the FAT mount,
 * before sh) reads /etc/wifi and starts connecting; the slot0 idle loop
 * (PLAT_IDLE) gives the WiFi threads their turn (../esp32-wroom-32e/net/wifi.c). */
#ifdef PLAT_WIFI
void plat_late_init(void);
void plat_idle(void);
#define PLAT_LATE_INIT()  plat_late_init()
#define PLAT_IDLE()       plat_idle()
/* TCP client syscalls (src/knet.h 36..41; net/knet.c, lwIP run by slot0) */
#define PLAT_NET 1
#endif

/* Porting shims for the shared src/ (SDCC-only attributes). */
#define __sdcccall(n)
#define __z88dk_fastcall
#define __z88dk_callee
#define __naked
#define __critical

#endif /* !__ASSEMBLER__ */

#endif
