/* arch/esp32-s3 clock.c - CPU clock from the PLL (240/160/80 MHz)
 *
 *   The ROM leaves the CPU on XTAL/2 = 20MHz.  This does what ESP-IDF's
 *   rtc_clk_init + rtc_clk_cpu_freq_set_config do for the PLL case
 *   (components/esp_hw_support/port/esp32s3/rtc_clk.c, rtc_init.c, and
 *   hal/esp32s3 clk_tree_ll.h / regi2c_ctrl_ll.h, ESP-IDF v5.5), cut down to
 *   a 40MHz crystal and a single switch at boot:
 *     1. power up the BBPLL and set it to 480MHz (analog registers via the
 *        ROM's internal-I2C functions), wait for its calibration;
 *     2. for 240MHz raise the core voltage first, to the values calibrated in
 *        eFuse (same formula as ESP-IDF rtc_set_stored_dbias);
 *     3. switch the CPU to the PLL: APB becomes 80MHz;
 *     4. move UART0 to the crystal (40MHz) so the baud rate stays 115200
 *        whatever the CPU clock.
 *   Returns the CPU clock in MHz (the ROM's value if the PLL did not lock,
 *   e.g. in QEMU).
 */
#include "plat.h"

#define REG(a) (*(volatile unsigned long *)(a))
#define SET_FIELD(r, s, m, v) (REG(r) = (REG(r) & ~((unsigned long)(m) << (s))) | (((unsigned long)(v) & (m)) << (s)))

/* ROM (link-kernel.ld) */
extern unsigned char rom_i2c_writeReg(unsigned char block, unsigned char host, unsigned char reg, unsigned char data);
extern unsigned char rom_i2c_writeReg_Mask(unsigned char block, unsigned char host, unsigned char reg,
                                           unsigned char msb, unsigned char lsb, unsigned char data);
extern void ets_delay_us(unsigned long us);
extern void ets_update_cpu_frequency(unsigned long mhz);
extern unsigned long ets_get_cpu_frequency(void);
extern void uart_tx_wait_idle(unsigned char uart_no);

#define SYSTEM_CPU_PER_CONF   0x600C0010UL   /* bit1-0 CPUPERIOD_SEL (0/1/2 = 80/160/240), bit2 PLL_FREQ_SEL (1 = 480M) */
#define SYSTEM_SYSCLK_CONF    0x600C0060UL   /* bit9-0 PRE_DIV_CNT, bit11-10 SOC_CLK_SEL (0 XTAL / 1 PLL) */
#define RTC_CNTL_OPTIONS0     0x60008000UL
#define RTC_CNTL_DATE         0x600081FCUL   /* bit18-13 SLAVE_PD (LDO slaves) */
#define ANA_CONFIG            0x6000E044UL
#define I2C_MST_ANA_CONF0     0x6000E040UL
#define EFUSE_BLK1_W0         0x60007044UL   /* EFUSE_RD_MAC_SPI_SYS_0 */
#define EFUSE_BLK2_W0         0x6000705CUL   /* EFUSE_RD_SYS_PART1_DATA0 */

#define I2C_BBPLL   0x66
#define I2C_DIG_REG 0x6D
#define HOSTID      1

#define UART0_CLKDIV   (UART0_BASE + 0x14)
#define UART0_CLK_CONF (UART0_BASE + 0x78)

/* Bit field n..n+len-1 of an eFuse block read as a little-endian bit string. */
static unsigned long efuse_bits(unsigned long base, unsigned bit, unsigned len)
{
    unsigned long long w = REG(base + (bit / 32) * 4);

    if ((bit % 32) + len > 32)
        w |= (unsigned long long)REG(base + (bit / 32 + 1) * 4) << 32;
    return (unsigned long)(w >> (bit % 32)) & ((1UL << len) - 1);
}

static long sign7(unsigned long v) { return (v & 0x40) ? -(long)(v & 0x3F) : (long)v; }
static long sign8(unsigned long v) { return (v & 0x80) ? -(long)(v & 0x7F) : (long)v; }

/* Core voltage settings for 240MHz (ESP-IDF rtc_init.c).  Defaults when the
 * chip has no calibration in eFuse. */
static void dbias_240(unsigned long *dig, unsigned long *rtc)
{
    unsigned long major = efuse_bits(EFUSE_BLK2_W0, 128, 2);
    unsigned long minor = efuse_bits(EFUSE_BLK1_W0, 120, 3);
    unsigned long hvt, d, r, d13;
    long k_rtc, k_dig, v_rtc20, v_dig20, vd;

    *dig = 28;
    *rtc = 28;
    if (!((major <= 1 && minor == 1) || major > 1 || (major == 1 && minor >= 2)))
        return;
    hvt = efuse_bits(EFUSE_BLK1_W0, 171, 5);
    if (hvt == 0)
        return;
    k_rtc   = 198 + sign7(efuse_bits(EFUSE_BLK1_W0, 141, 7));
    k_dig   = 211 + sign7(efuse_bits(EFUSE_BLK1_W0, 148, 7));
    v_rtc20 = 10181 + sign8(efuse_bits(EFUSE_BLK1_W0, 155, 8)) * 10000 / 500;
    v_dig20 = 10841 + sign8(efuse_bits(EFUSE_BLK1_W0, 163, 8)) * 10000 / 500;
    for (d13 = 15; d13 < 31; d13++)                  /* highest allowed: 1.3V */
        if (v_dig20 + k_dig * ((long)d13 - 20) >= 13000)
            break;
    d = hvt + 3 < d13 ? hvt + 3 : d13;
    vd = v_dig20 + k_dig * ((long)d - 20);
    for (r = 15; r < 31; r++)
        if (v_rtc20 + k_rtc * ((long)r - 20) >= vd - 250)
            break;
    *dig = d;
    *rtc = r;
}

unsigned long esp32s3_clock_pll(unsigned long mhz)
{
    unsigned long sel, t;

    if (mhz == 240)      sel = 2;
    else if (mhz == 160) sel = 1;
    else if (mhz == 80)  sel = 0;
    else                 return ets_get_cpu_frequency();

    uart_tx_wait_idle(0);

    /* BBPLL: power, internal I2C, 480MHz from a 40MHz crystal */
    REG(RTC_CNTL_OPTIONS0) &= ~((1UL << 6) | (1UL << 8) | (1UL << 10));
    REG(ANA_CONFIG) |= 0x3FFUL << 8;              /* reset the internal I2C slaves */
    REG(ANA_CONFIG) &= ~(1UL << 17);              /* enable the BBPLL one */
    SET_FIELD(SYSTEM_CPU_PER_CONF, 2, 1, 1);      /* PLL_FREQ_SEL = 480M */
    REG(I2C_MST_ANA_CONF0) &= ~(1UL << 2);        /* calibration start */
    REG(I2C_MST_ANA_CONF0) |= 1UL << 3;
    rom_i2c_writeReg(I2C_BBPLL, HOSTID, 4, 0x6B);                         /* MODE_HF */
    rom_i2c_writeReg(I2C_BBPLL, HOSTID, 2, (5 << 4) | 0);                 /* OC_REF_DIV: dchgp 5, div_ref 0 */
    rom_i2c_writeReg(I2C_BBPLL, HOSTID, 3, 8);                            /* OC_DIV_7_0 */
    rom_i2c_writeReg_Mask(I2C_BBPLL, HOSTID, 5, 2, 0, 0);                 /* OC_DR1 */
    rom_i2c_writeReg_Mask(I2C_BBPLL, HOSTID, 5, 6, 4, 0);                 /* OC_DR3 */
    rom_i2c_writeReg(I2C_BBPLL, HOSTID, 6, (1 << 6) | (3 << 4) | 3);      /* OC_DCUR */
    rom_i2c_writeReg_Mask(I2C_BBPLL, HOSTID, 9, 1, 0, 3);                 /* OC_VCO_DBIAS */
    for (t = 0; !(REG(I2C_MST_ANA_CONF0) & (1UL << 24)); t++)
        if (t > 1000000)
            return ets_get_cpu_frequency();      /* no lock (QEMU): stay on the ROM clock */
    ets_delay_us(10);
    REG(I2C_MST_ANA_CONF0) &= ~(1UL << 3);        /* calibration stop */
    REG(I2C_MST_ANA_CONF0) |= 1UL << 2;

    /* Voltage up before the clock (rtc_clk_cpu_freq_to_pll_mhz) */
    if (mhz == 240) {
        unsigned long dig, rtc;
        dbias_240(&dig, &rtc);
        rom_i2c_writeReg_Mask(I2C_DIG_REG, HOSTID, 4, 4, 0, (unsigned char)rtc);   /* EXT_RTC_DREG */
        rom_i2c_writeReg_Mask(I2C_DIG_REG, HOSTID, 6, 4, 0, (unsigned char)dig);   /* EXT_DIG_DREG */
        ets_delay_us(40);
    }
    SET_FIELD(RTC_CNTL_DATE, 13, 0x3F, 0x7 >> (mhz / 80));   /* LDO slaves */

    /* CPU onto the PLL */
    SET_FIELD(SYSTEM_CPU_PER_CONF, 0, 3, sel);
    SET_FIELD(SYSTEM_SYSCLK_CONF, 0, 0x3FF, 0);   /* divider 1 */
    SET_FIELD(SYSTEM_SYSCLK_CONF, 10, 3, 1);      /* SOC_CLK_SEL = PLL */
    ets_update_cpu_frequency(mhz);

    /* UART0 from the crystal: 40MHz / 115200 = 347 + 3/16 */
    REG(UART0_CLK_CONF) = (REG(UART0_CLK_CONF) & ~((3UL << 20) | (0xFFUL << 12) | 0xFFFUL)) | (3UL << 20);
    REG(UART0_CLKDIV) = 347UL | (3UL << 20);
    return mhz;
}
