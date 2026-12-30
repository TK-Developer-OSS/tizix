/* arch/esp32-s3 net_s3.c - what the S3 WiFi / crypto libraries need on top
 * of ../esp32-wroom-32e/net (osal.c, osi.c, stubs.c), built with PLAT_WIFI.
 *
 *   On the S3 the prebuilt mbedtls drives the AES / SHA / RSA engines with
 *   GDMA and completion interrupts, and allocates those interrupts through
 *   ESP-IDF's intr_alloc.c (libesp_hw_support.a).  intr_alloc.c is linked as
 *   it is; the FreeRTOS-port hooks it calls (xt_*) are answered here from the
 *   kernel's own interrupt table (kmain.c), so the CPU interrupts the kernel
 *   uses (timer 6, UART 9, WiFi) are seen as taken.
 *   The PHY's PLL tracking wants esp_timer: done with the osal timers.
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include "osal.h"

extern void esp32_set_isr(int n, void (*f)(void *), void *arg);   /* kmain.c */
extern int  esp32_has_isr(int n);
extern void esp32_ints_on(unsigned long mask);
extern void esp32_ints_off(unsigned long mask);

#define RSR_INTENABLE() ({ unsigned long _v; __asm__ volatile ("rsr.intenable %0" : "=r"(_v)); _v; })

/* ---- xt_* (FreeRTOS Xtensa port) for intr_alloc.c ---- */
typedef void (*xt_handler)(void *);
static struct { xt_handler f; void *arg; } xt_tab[32];

static void xt_wrap(void *p)
{
    int n = (int)p;
    os_isr_enter();
    if (xt_tab[n].f) xt_tab[n].f(xt_tab[n].arg);
    os_isr_leave();
}

xt_handler xt_set_interrupt_handler(int n, xt_handler f, void *arg)
{
    xt_handler old;
    if (n < 0 || n >= 32) return 0;
    old = xt_tab[n].f;
    xt_tab[n].f = f;
    xt_tab[n].arg = arg;
    esp32_set_isr(n, f ? xt_wrap : 0, (void *)n);
    return old;
}

int xt_int_has_handler(int n, int cpu)
{
    (void)cpu;
    return n >= 0 && n < 32 && esp32_has_isr(n);
}

unsigned int xt_ints_on(unsigned int mask)
{
    unsigned int old = RSR_INTENABLE();
    esp32_ints_on(mask);
    return old;
}

unsigned int xt_ints_off(unsigned int mask)
{
    unsigned int old = RSR_INTENABLE();
    esp32_ints_off(mask);
    return old;
}

int xTaskGetCoreID(void *task) { (void)task; return 0; }
int esp_ipc_call_blocking(int cpu, void (*f)(void *), void *arg) { (void)cpu; f(arg); return 0; }
void _frxt_setup_switch(void) { }      /* portYIELD_FROM_ISR: nothing to switch to */

/* ---- FreeRTOS semaphores used from the crypto completion interrupts ---- */
extern void *xQueueGenericCreate(uint32_t len, uint32_t size, uint8_t type);   /* net/stubs.c */
extern int xQueueGenericSend(void *h, const void *item, uint32_t ticks, int pos);
void *xQueueGenericCreateStatic(uint32_t len, uint32_t size, uint8_t *storage, void *sq, uint8_t type)
{
    (void)storage; (void)sq;
    return xQueueGenericCreate(len, size, type);
}
int xQueueGiveFromISR(void *h, int *woken)
{
    if (woken) *woken = 0;
    return xQueueGenericSend(h, 0, 0, 0);
}

/* ---- memory: everything is internal SRAM, not behind a cache ---- */
void *heap_caps_aligned_alloc(size_t align, size_t size, uint32_t caps)
{
    (void)caps;
    return memalign(align, size);
}
void *heap_caps_aligned_calloc(size_t align, size_t n, size_t size, uint32_t caps)
{
    void *p;
    (void)caps;
    if (size && n > (size_t)-1 / size) return 0;
    p = memalign(align, n * size);
    if (p) memset(p, 0, n * size);
    return p;
}
int esp_cache_get_alignment(uint32_t caps, size_t *align) { (void)caps; *align = 0; return 0; }
int esp_cache_msync(void *addr, size_t size, int flags) { (void)addr; (void)size; (void)flags; return 0; }
int esp_psram_check_ptr_addr(const void *p) { (void)p; return 0; }
int esp_flash_encryption_enabled(void) { return 0; }

/* ---- esp_timer on the osal timers (net/osal.c; the ETSTimer layout) ---- */
typedef struct {
    void (*callback)(void *);
    void *arg;
    int dispatch_method;
    const char *name;
    int skip_unhandled_events;
} esp_timer_create_args_t;

int esp_timer_create(const esp_timer_create_args_t *a, void **out)
{
    void *t = calloc(1, 32);       /* struct ets_timer is 20 bytes */
    if (!t) return 0x101;          /* ESP_ERR_NO_MEM */
    os_timer_setfn(t, (void *)a->callback, a->arg);
    *out = t;
    return 0;
}
int esp_timer_start_periodic(void *t, uint64_t us) { os_timer_arm_ms(t, (uint32_t)((us + 999) / 1000), 1); return 0; }
int esp_timer_start_once(void *t, uint64_t us) { os_timer_arm_ms(t, (uint32_t)((us + 999) / 1000), 0); return 0; }
int esp_timer_stop(void *t) { os_timer_disarm(t); return 0; }
int esp_timer_delete(void *t) { os_timer_disarm(t); free(t); return 0; }
