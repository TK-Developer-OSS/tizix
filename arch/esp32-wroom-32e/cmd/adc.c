/* esp32-adc(esp32d の中の処理、#112。コマンド esp32-adc は cmd/client.c が依頼を出すだけ): ADC1 を 1 回読む(12 ビット)。
 *
 *   esp32-adc PIN [N]     PIN は 32〜39(ADC1。S3 は 1〜10)。N 回読んで平均(既定 1)。減衰は 11dB(〜約 3.3V)
 *   esp32-adc             ADC1 の 8 本を全部 1 回ずつ
 *
 *   ADC2(GPIO0/2/4/12-15/25-27)は WiFi が使うので扱わない。
 *   表示の mV は校正なしの目安(raw * 3300 / 4095)。
 *   レジスタは ESP-IDF の soc/esp32/register/soc/sens_reg.h と rtc_io_reg.h で確かめた値。
 */
#include "esp32d.h"
#include "../cmd/esp32io.h"

#ifdef ARCH_ESP32S3
/* ESP32-S3: ADC1 = GPIO1-10 (channel = GPIO - 1), read by the RTC controller.
 * Steps from ESP-IDF v5.5 hal/esp32s3 adc_ll.h (adc_ll_set_controller RTC,
 * adc_oneshot_ll_*), registers from soc/esp32s3 sens_reg.h / rtc_io_reg.h /
 * apb_saradc_reg.h / regi2c_defs.h. No calibration code is written, so the
 * values are uncalibrated, as on the ESP32. */
#define ADC_FIRST           1
#define ADC_LAST            10
#define ADC_PINS            "1..10"

#define SENS_BASE           0x60008800UL
#define SAR_READER1_CTRL    (SENS_BASE + 0x00)
#define SAR_MEAS1_CTRL2     (SENS_BASE + 0x0C)
#define SAR_MEAS1_MUX       (SENS_BASE + 0x10)
#define SAR_ATTEN1          (SENS_BASE + 0x14)
#define SAR_POWER_XPD_SAR   (SENS_BASE + 0x3C)
#define SAR_SLAVE_ADDR1     (SENS_BASE + 0x40)
#define SAR_PERI_CLK_GATE   (SENS_BASE + 0x104)
#define RTC_CNTL_ANA_CONF   0x60008034UL
#define ANA_CONFIG          0x6000E044UL
#define ANA_CONFIG2         0x6000E048UL
#define APB_SARADC_CTRL     0x60040000UL
#define SYS_PERIP_CLK_EN0   0x600C0018UL
#define SYS_PERIP_RST_EN0   0x600C0020UL

#define SAR1_DATA_INV       (1UL << 28)
#define SAR1_DIG_FORCE      (1UL << 31)
#define SAR1_EN_PAD_FORCE   (1UL << 31)
#define SAR1_EN_PAD_MASK    (0x3FFUL << 19)
#define MEAS1_START_FORCE   (1UL << 18)
#define MEAS1_START_SAR     (1UL << 17)
#define MEAS1_DONE_SAR      (1UL << 16)

static int adc1_ch(unsigned p)
{
    return (p >= ADC_FIRST && p <= ADC_LAST) ? (int)p - 1 : -1;
}

/* RTC_IO TOUCH_PADn (n = GPIO): MUX_SEL = 1 (RTC), FUN_SEL = 0, no digital
 * input, no pulls */
static void pad_analog(unsigned p)
{
    unsigned long a = RTCIO_TOUCH_PAD(p);
    REG(a) = (REG(a) & ~(3UL << 17) & ~(1UL << 13) & ~(1UL << 27) & ~(1UL << 28)) | (1UL << 19);
}

static void adc1_setup(void)
{
    if (!(REG(SYS_PERIP_CLK_EN0) & (1UL << 28))) {               /* APB_SARADC clock on, reset off */
        REG(SYS_PERIP_CLK_EN0) |= 1UL << 28;
        REG(SYS_PERIP_RST_EN0) &= ~(1UL << 28);
    }
    REG(APB_SARADC_CTRL) = (REG(APB_SARADC_CTRL) & ~(3UL << 27)) | (3UL << 27) | (1UL << 6);  /* power on, clock */
    REG(SAR_PERI_CLK_GATE) |= 1UL << 30;                         /* SARADC_CLK_EN */
    REG(SAR_POWER_XPD_SAR) |= 3UL << 29;                         /* FORCE_XPD_SAR: power up */
    REG(RTC_CNTL_ANA_CONF) |= 1UL << 22;                         /* SAR_I2C_PU */
    REG(ANA_CONFIG) &= ~(1UL << 18);                             /* I2C_SAR on */
    REG(ANA_CONFIG2) |= 1UL << 16;                               /* ANA_SAR_CFG2 */
    REG(SAR_READER1_CTRL) &= ~SAR1_DATA_INV;                     /* not inverted (S3 default) */
    REG(SAR_MEAS1_MUX) &= ~SAR1_DIG_FORCE;                       /* RTC controller */
    REG(SAR_MEAS1_CTRL2) |= MEAS1_START_FORCE | SAR1_EN_PAD_FORCE;
}

/* Analog I2C (regi2c) writes through the ROM: rom_i2c_writeReg_Mask(block,
 * host, reg, msb, lsb, data), called through romcall (cmd/romcall.S). */
extern unsigned long romcall(unsigned long fn, const unsigned long *args);
#define ROM_I2C_WRITEREG_MASK   0x40005d6cUL    /* esp32s3.rom.ld */
#define I2C_SAR_ADC             0x69
static void sar_i2c(unsigned reg, unsigned msb, unsigned lsb, unsigned data)
{
    unsigned long a[6];
    a[0] = I2C_SAR_ADC; a[1] = 1; a[2] = reg; a[3] = msb; a[4] = lsb; a[5] = data;
    romcall(ROM_I2C_WRITEREG_MASK, a);
}
static void set_init_code(unsigned code)
{
    sar_i2c(0x1, 3, 0, code >> 8);                  /* ADC_SAR1_INITIAL_CODE_HIGH */
    sar_i2c(0x0, 7, 0, code & 0xFF);                /* ADC_SAR1_INITIAL_CODE_LOW */
}

static unsigned raw_read(int ch);

/* The S3's SAR needs an initial code, found as ESP-IDF's adc_hal_self_calibration
 * does: input tied to the internal GND, binary search for the smallest code
 * that reads 0; a few rounds, averaged.  Once per run of esp32d (11dB only). */
static void adc1_calibrate(int ch)
{
    static int done;
    unsigned r, lo, hi, mid, sum = 0;

    if (done)
        return;
    done = 1;
    sar_i2c(0x2, 6, 4, 4);                          /* ADC_SAR1_DREF = 4 */
    sar_i2c(0x7, 5, 5, 1);                          /* ENCAL_GND on */
    for (r = 0; r < 4; r++) {
        lo = 0; hi = 4096;
        while (hi - lo > 1) {
            mid = (lo + hi) / 2;
            set_init_code(mid);
            if (raw_read(ch) > 0) lo = mid; else hi = mid;
        }
        sum += hi;
    }
    sar_i2c(0x7, 5, 5, 0);                          /* ENCAL_GND off */
    set_init_code(sum / 4);
}

static unsigned adc1_read(int ch)
{
    REG(SAR_ATTEN1) = (REG(SAR_ATTEN1) & ~(3UL << (2 * ch))) | (3UL << (2 * ch));   /* 11dB (12dB) */
    adc1_calibrate(ch);
    return raw_read(ch);
}

static unsigned raw_read(int ch)
{
    unsigned long v;
    unsigned spin = 0;

    while ((REG(SAR_SLAVE_ADDR1) >> 22) & 0xFF)                  /* MEAS_STATUS: wait until idle */
        if (++spin > 1000000) return 0xFFFF;
    v = REG(SAR_MEAS1_CTRL2) & ~SAR1_EN_PAD_MASK & ~MEAS1_START_SAR;
    REG(SAR_MEAS1_CTRL2) = v | (1UL << (19 + ch));
    REG(SAR_MEAS1_CTRL2) = v | (1UL << (19 + ch)) | MEAS1_START_SAR;
    spin = 0;
    while (!(REG(SAR_MEAS1_CTRL2) & MEAS1_DONE_SAR))
        if (++spin > 1000000) return 0xFFFF;
    return (unsigned)(REG(SAR_MEAS1_CTRL2) & 0xFFFF);
}
#else
#define ADC_FIRST           32
#define ADC_LAST            39
#define ADC_PINS            "32..39"

#define SENS_BASE           0x3FF48800UL
#define SAR_READ_CTRL       (SENS_BASE + 0x00)
#define SAR_MEAS_WAIT2      (SENS_BASE + 0x0C)
#define SAR_START_FORCE     (SENS_BASE + 0x2C)
#define SAR_ATTEN1          (SENS_BASE + 0x34)
#define SAR_MEAS_START1     (SENS_BASE + 0x54)
#define SAR_TOUCH_CTRL1     (SENS_BASE + 0x58)

#define SAR1_DATA_INV       (1UL << 28)
#define SAR1_DIG_FORCE      (1UL << 27)
#define SAR1_EN_PAD_FORCE   (1UL << 31)
#define MEAS1_START_FORCE   (1UL << 18)
#define MEAS1_START_SAR     (1UL << 17)
#define MEAS1_DONE_SAR      (1UL << 16)

#define RTCIO_BASE          0x3FF48400UL

/* ADC1 のチャネル番号(ピン 32〜39) */
static int adc1_ch(unsigned p)
{
    static const signed char ch[8] = { 4, 5, 6, 7, 0, 1, 2, 3 };   /* 32,33,34,35,36,37,38,39 */
    return (p >= 32 && p <= 39) ? ch[p - 32] : -1;
}

/* パッドを RTC 側(アナログ)に切り替える: MUX_SEL = 1、FUN_SEL = 0、デジタル入力は切る */
static void pad_analog(unsigned p)
{
    unsigned long reg, mux, fs, ie;

    switch (p) {
    case 36: reg = 0x7C; mux = 1UL << 27; fs = 22; ie = 1UL << 19; break;   /* SENSE1 */
    case 37: reg = 0x7C; mux = 1UL << 26; fs = 17; ie = 1UL << 14; break;   /* SENSE2 */
    case 38: reg = 0x7C; mux = 1UL << 25; fs = 12; ie = 1UL << 9;  break;   /* SENSE3 */
    case 39: reg = 0x7C; mux = 1UL << 24; fs = 7;  ie = 1UL << 4;  break;   /* SENSE4 */
    case 34: reg = 0x80; mux = 1UL << 29; fs = 26; ie = 1UL << 23; break;   /* ADC1 pad */
    case 35: reg = 0x80; mux = 1UL << 28; fs = 21; ie = 1UL << 18; break;   /* ADC2 pad */
    case 32: reg = 0x8C; mux = 1UL << 17; fs = 9;  ie = 1UL << 5;  break;   /* X32P */
    case 33: reg = 0x8C; mux = 1UL << 18; fs = 15; ie = 1UL << 11; break;   /* X32N */
    default: return;
    }
    REG(RTCIO_BASE + reg) = (REG(RTCIO_BASE + reg) & ~(3UL << fs) & ~ie) | mux;
}

static void adc1_setup(void)
{
    REG(SAR_READ_CTRL) = (REG(SAR_READ_CTRL) & ~SAR1_DIG_FORCE & ~(3UL << 16))
                         | SAR1_DATA_INV | (3UL << 16);          /* RTC 側で読む、12 ビット */
    REG(SAR_START_FORCE) = (REG(SAR_START_FORCE) & ~3UL) | 3UL;  /* SAR1_BIT_WIDTH = 12 ビット */
    REG(SAR_MEAS_WAIT2) |= 3UL << 18;                            /* FORCE_XPD_SAR: 電源を入れる */
    REG(SAR_TOUCH_CTRL1) |= (1UL << 26) | (1UL << 27);           /* ホールセンサを外す */
    REG(SAR_MEAS_START1) |= MEAS1_START_FORCE | SAR1_EN_PAD_FORCE;
}

static unsigned adc1_read(int ch)
{
    unsigned long v;
    unsigned spin = 0;

    REG(SAR_ATTEN1) = (REG(SAR_ATTEN1) & ~(3UL << (2 * ch))) | (3UL << (2 * ch));   /* 11dB */
    v = REG(SAR_MEAS_START1) & ~(0xFFFUL << 19) & ~MEAS1_START_SAR;
    REG(SAR_MEAS_START1) = v | (1UL << (19 + ch));
    REG(SAR_MEAS_START1) = v | (1UL << (19 + ch)) | MEAS1_START_SAR;
    while (!(REG(SAR_MEAS_START1) & MEAS1_DONE_SAR))
        if (++spin > 1000000) return 0xFFFF;
    return (unsigned)(REG(SAR_MEAS_START1) & 0xFFFF);
}

#endif

static void show(unsigned p, unsigned n)
{
    unsigned long sum = 0;
    unsigned i, v;
    int ch = adc1_ch(p);

    pad_analog(p);
    for (i = 0; i < n; i++) {
        v = adc1_read(ch);
        if (v == 0xFFFF) { printf("GPIO%u: timeout\n", p); return; }
        sum += v;
    }
    v = (unsigned)(sum / n);
    printf("GPIO%u (ADC1_CH%d): %u  (~%u mV)\n", p, ch, v, (unsigned)((unsigned long)v * 3300 / 4095));
}

int dev_adc(int argc, char **argv)
{
    unsigned p, n = 1;

    adc1_setup();
    if (argc == 0) {
        for (p = ADC_FIRST; p <= ADC_LAST; p++)
            show(p, 1);
        return 0;
    }
    if (!isnum(argv[0]) || adc1_ch((unsigned)num(argv[0])) < 0) {
        printf("esp32-adc: PIN must be " ADC_PINS " (ADC1)\n");
        return 1;
    }
    p = (unsigned)num(argv[0]);
    if (argc >= 2 && isnum(argv[1]))
        n = (unsigned)num(argv[1]);
    if (n == 0 || n > 1000) n = 1;
    show(p, n);
    return 0;
}
