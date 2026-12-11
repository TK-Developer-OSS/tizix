/* arch/esp32-wroom-32e subcore.c - the second core (APP CPU) runs `tzsh -b` scripts (#421)
 *   (esp32-wroom-32e and esp32-s3; the S3 builds this file from here)
 *
 *   Core 0 keeps everything it has (kernel, shell, & processes, WiFi, esp32d).
 *   Core 1 runs one user program at a time, with no interrupts: the tzsh of
 *   `tzsh -b FILE`.  The program starts on core 0 as an ordinary process and
 *   hands itself over with syscall 60 (crt0.S exc_syscall -> subcore_take):
 *     - core 1 restores the program's syscall frame and goes on running it;
 *     - on core 0 the same slot goes on as a proxy (subcore_s.S proxy_loop):
 *       the syscalls the program makes on core 1 are posted in `subq` and the
 *       proxy makes them on core 0, as that slot (its cwd, redirection,
 *       children...).  So the kernel, FatFs, WiFi and esp32d are only ever
 *       touched by core 0, as before.
 *   Exit: core 1 posts exit(code) and goes back to waiting; the proxy reports
 *   (syscall 61 subcore_done) and exits the slot.  kill of the slot: core 1 is
 *   stalled and reset (it may be in a loop that makes no syscalls), then
 *   started again from c1_start.
 *
 *   ESP-IDF v5.5: esp_system/port/cpu_start.c (start_other_core),
 *   soc/esp32s3/include/soc/system_reg.h, soc/esp32/include/soc/dport_reg.h,
 *   esp_hw_support/cpu.c (esp_cpu_unstall).
 */
#include "kmem.h"
#include "io.h"
#include "kernel.h"

#define REG(a) (*(volatile unsigned long *)(a))
#define MEMW() __asm__ volatile ("memw" ::: "memory")

#ifdef ARCH_ESP32S3
#define SYSTEM_CORE_1_CONTROL_0  0x600C0000UL
#define CORE_1_RUNSTALL          (1UL << 0)
#define CORE_1_CLKGATE_EN        (1UL << 1)
#define CORE_1_RESETING          (1UL << 2)
#define C1_STALL()     (REG(SYSTEM_CORE_1_CONTROL_0) |= CORE_1_RUNSTALL)
#define C1_UNSTALL()   (REG(SYSTEM_CORE_1_CONTROL_0) &= ~CORE_1_RUNSTALL)
#define C1_CLOCK_ON()  (REG(SYSTEM_CORE_1_CONTROL_0) |= CORE_1_CLKGATE_EN)
#define C1_RESET()     do { REG(SYSTEM_CORE_1_CONTROL_0) |= CORE_1_RESETING; \
                            REG(SYSTEM_CORE_1_CONTROL_0) &= ~CORE_1_RESETING; } while (0)
/* The RTC's software stall of core 1 (esp_cpu_unstall). */
#define RTC_CNTL_OPTIONS0        0x60008000UL
#define RTC_CNTL_SW_CPU_STALL    0x600080BCUL
/* ROM (esp32s3.rom.ld); by address so that a build without WiFi (no ROM .ld) links too */
#define ets_set_appcpu_boot_addr ((void (*)(unsigned long))0x40000720UL)
#else
#define DPORT_APPCPU_CTRL_A      0x3FF0002CUL   /* bit 0: resetting */
#define DPORT_APPCPU_CTRL_B      0x3FF00030UL   /* bit 0: clock gate enable */
#define DPORT_APPCPU_CTRL_C      0x3FF00034UL   /* bit 0: run stall */
#define C1_STALL()     (REG(DPORT_APPCPU_CTRL_C) |= 1UL)
#define C1_UNSTALL()   (REG(DPORT_APPCPU_CTRL_C) &= ~1UL)
#define C1_CLOCK_ON()  (REG(DPORT_APPCPU_CTRL_B) |= 1UL)
#define C1_RESET()     do { REG(DPORT_APPCPU_CTRL_A) |= 1UL; REG(DPORT_APPCPU_CTRL_A) &= ~1UL; } while (0)
#define RTC_CNTL_OPTIONS0        0x3FF48000UL
#define RTC_CNTL_SW_CPU_STALL    0x3FF480ACUL
#define ets_set_appcpu_boot_addr ((void (*)(unsigned long))0x4000689CUL)
#endif
#define SW_STALL_APPCPU_C0       (3UL << 0)
#define SW_STALL_APPCPU_C1       (0x3FUL << 20)

extern void c1_start(void);                     /* subcore_s.S */
extern void proxy_loop(void);                   /* subcore_s.S */

/* The mailbox.  The offsets of the first words are used by proxy_loop
 * (subcore_s.S SQ_*): keep them. */
struct subq {
    unsigned long req;          /*  0: 0 none / 1 posted by core 1 / 2 answered by core 0 */
    unsigned long num;          /*  4: syscall number (0 = exit) */
    unsigned long a[4];         /*  8: arguments */
    unsigned long ret;          /* 24: result */
    unsigned long *job;         /* 28: frame for core 1 to take */
    unsigned long ready;        /* 32: core 1 is waiting for a job */
    unsigned long running;      /* 36: core 1 is running a program */
    unsigned long owner;        /* 40: slot of the program (0 = none) */
    unsigned long fcause, fpc, fvaddr;   /* a fault on core 1 */
};
volatile struct subq subq;

#define PROXY_STK 4096          /* the proxy's syscalls run the kernel (FatFs ...) on it */
static unsigned long proxy_stk[PROXY_STK / 4] __attribute__((aligned(16)));

static void core1_reset(void)
{
    C1_STALL();
    C1_RESET();
    subq.job = 0;
    subq.req = 0;
    subq.running = 0;
    subq.ready = 0;
    MEMW();
    ets_set_appcpu_boot_addr((unsigned long)c1_start);
    C1_UNSTALL();
}

void subcore_init(void)
{
    REG(RTC_CNTL_SW_CPU_STALL) &= ~SW_STALL_APPCPU_C1;
    REG(RTC_CNTL_OPTIONS0) &= ~SW_STALL_APPCPU_C0;
    C1_CLOCK_ON();
    core1_reset();
}

/* ---- core 0 ---- */

/* syscall 60, from crt0.S with the caller's frame: give the program to core 1
 * (it gets 0) and go on with the proxy's frame; or -1 if core 1 is not free. */
unsigned long *subcore_take(unsigned long *f)
{
    unsigned long *p;
    unsigned i;

    MEMW();
    if (!subq.ready || subq.owner) {
        f[CTX_A(2) / 4] = (unsigned long)-1;
        return f;
    }
    f[CTX_A(2) / 4] = 0;
    p = (unsigned long *)((unsigned long)proxy_stk + PROXY_STK - CTX_SIZE);
    for (i = 0; i < CTX_SIZE / 4; i++)
        p[i] = 0;
    p[CTX_PC / 4] = (unsigned long)proxy_loop;
    p[CTX_PS / 4] = f[CTX_PS / 4];
    subq.owner = *(volatile unsigned char *)KW_CURRENT;
    subq.fcause = 0;
    subq.req = 0;
    subq.ready = 0;
    subq.running = 1;
    MEMW();
    subq.job = f;
    return p;
}

/* syscall 61, from the proxy when core 1 has posted exit. */
void subcore_done(void)
{
    if (subq.fcause)
        kprintf("tzsh -b: fault on core 1: cause %u pc %x addr %x\n",
                (unsigned)subq.fcause, (unsigned)subq.fpc, (unsigned)subq.fvaddr);
    subq.req = 0;
    subq.owner = 0;
    MEMW();
}

/* From proc_release / the pipe's kill: the slot is going away.  If core 1 is
 * still running its program, stop it before the slot's memory is reused. */
void subcore_kill(unsigned char n)
{
    MEMW();
    if (n == 0 || subq.owner != n)
        return;
    if (subq.running)
        core1_reset();
    subq.req = 0;
    subq.owner = 0;
    MEMW();
}

/* ---- core 1 ---- */

/* From c1_start: wait for a job, return its frame (crt0.S restores it). */
unsigned long *subcore_main(void)
{
    unsigned long *f;

    subq.running = 0;
    MEMW();
    subq.ready = 1;
    for (;;) {
        MEMW();
        f = subq.job;
        if (f) {
            subq.job = 0;
            MEMW();
            return f;
        }
    }
}

static void post_exit(unsigned long code)
{
    subq.num = 0;
    subq.a[0] = code;
    subq.running = 0;
    MEMW();
    subq.req = 1;
    MEMW();
}

/* From crt0.S exc_entry on core 1, with the program's frame.
 * 0 = go back to the program (exc_restore) / 1 = it is over (c1_start). */
unsigned long subcore_exc(unsigned long *f)
{
    unsigned long cause = f[CTX_CAUSE / 4], num;

    if (cause != 1) {                       /* not a syscall: a fault */
        subq.fpc = f[CTX_PC / 4];
        subq.fvaddr = f[CTX_VADDR / 4];
        subq.fcause = cause;
        post_exit(139);
        return 1;
    }
    f[CTX_PC / 4] += 3;                     /* past the syscall instruction */
    num = f[CTX_A(2) / 4];
    if (num == 0) {
        post_exit(f[CTX_A(3) / 4]);
        return 1;
    }
    if (num == 0xFFFFFFFFUL)                /* yield: nothing else runs here */
        return 0;
    subq.num = num;
    subq.a[0] = f[CTX_A(3) / 4];
    subq.a[1] = f[CTX_A(4) / 4];
    subq.a[2] = f[CTX_A(5) / 4];
    subq.a[3] = f[CTX_A(6) / 4];
    MEMW();
    subq.req = 1;
    do
        MEMW();
    while (subq.req != 2);
    f[CTX_A(2) / 4] = subq.ret;
    subq.req = 0;
    MEMW();
    return 0;
}
