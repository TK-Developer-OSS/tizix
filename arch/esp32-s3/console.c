#include "plat.h"

/* arch/esp32-s3 console: UART0, polled for output, with a software ring in
 * front of the 128B receive FIFO (same design as arch/esp32-wroom-32e/console.c:
 * the timer tick, the flash code in diskio.c and the UART interrupt all move
 * the FIFO into the ring so nothing is lost while interrupts are masked).
 * Only the register layout differs on the S3 (10-bit counters, timeout
 * threshold in MEM_CONF, interrupt source 27). */

#define REG(a) (*(volatile unsigned long *)(a))

#define RXQ_SIZE 1024                     /* power of 2 */
static unsigned char rxq[RXQ_SIZE];
static volatile unsigned rxq_head, rxq_tail;

void con_poll_rx(void)
{
    while (UART_RXCNT(REG(UART0_STATUS)) != 0) {
        unsigned nh = (rxq_head + 1) & (RXQ_SIZE - 1);
        if (nh == rxq_tail)
            return;                       /* ring full: leave it in the FIFO */
        rxq[rxq_head] = (unsigned char)REG(UART0_FIFO);
        rxq_head = nh;
    }
}

#define UART_RX_INTS     ((1UL << 0) | (1UL << 8))   /* RXFIFO_FULL / RXFIFO_TOUT */
#define UART_INTNO       9                          /* CPU interrupt 9 (level 1) */
#define ETS_UART0_INTR_SOURCE 27
extern void intr_matrix_set(int cpu_no, unsigned long source, unsigned long intr_num);   /* ROM */
extern void esp32_set_isr(int n, void (*f)(void *), void *arg);                          /* kmain.c */
extern void esp32_ints_on(unsigned long mask);

static void uart_isr(void *arg)
{
    (void)arg;
    con_poll_rx();
    if (UART_RXCNT(REG(UART0_STATUS)) != 0)
        REG(UART0_INT_ENA) = 0;           /* ring full: mask until something is read */
    REG(UART0_INT_CLR) = UART_RX_INTS;
}

void con_init(void)
{
    unsigned long v;

    v = REG(UART0_CONF1);
    v &= ~0x3FFUL;
    v |= 64UL | (1UL << 23);              /* FULL at 64B, RX_TOUT_EN */
    REG(UART0_CONF1) = v;
    v = REG(UART0_MEM_CONF);
    v &= ~(0x3FFUL << 17);
    v |= 10UL << 17;                      /* TOUT after 10 idle characters */
    REG(UART0_MEM_CONF) = v;
    REG(UART0_INT_CLR) = 0xFFFFFFFFUL;
    REG(UART0_INT_ENA) = UART_RX_INTS;
    intr_matrix_set(0, ETS_UART0_INTR_SOURCE, UART_INTNO);
    esp32_set_isr(UART_INTNO, uart_isr, 0);
    esp32_ints_on(1UL << UART_INTNO);
}

void con_putc(char c)
{
    while (UART_TXCNT(REG(UART0_STATUS)) >= UART_FIFO_LEN - 2) {}
    REG(UART0_FIFO) = (unsigned char)c;
}

int con_rx_ready(void)
{
    return rxq_head != rxq_tail || UART_RXCNT(REG(UART0_STATUS)) != 0;
}

unsigned char con_getc(void)
{
    unsigned char c;

    if (rxq_head != rxq_tail) {
        c = rxq[rxq_tail];
        rxq_tail = (rxq_tail + 1) & (RXQ_SIZE - 1);
        REG(UART0_INT_ENA) = UART_RX_INTS;
        return c;
    }
    while (UART_RXCNT(REG(UART0_STATUS)) == 0) {}
    return (unsigned char)REG(UART0_FIFO);
}
