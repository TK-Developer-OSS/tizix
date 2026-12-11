/* arch/esp32-wroom-32e gpio_hw.c - hooks for /dev/gpio (src/gpiodev.h)
 *
 *   The register work is the one esp32d uses (cmd/esp32io.h): pulled in here
 *   under other names so the ESP32 pin knowledge lives in one place.
 *   /dev/gpio and esp32-gpio talk to the same pins with the same words.
 */
#pragma GCC diagnostic ignored "-Wunused-function"
#define pin_check      e32_pin_check
#define pin_output     e32_pin_output
#define pin_set        e32_pin_set
#define pin_get        e32_pin_get
#define pin_is_output  e32_pin_is_output
#define pin_pull       e32_pin_pull
#include "cmd/esp32io.h"
#undef pin_check
#undef pin_output
#undef pin_set
#undef pin_get
#undef pin_is_output
#undef pin_pull
#include "gpiodev.h"

unsigned gpio_npins(void) { return 40; }

const char *pin_check(unsigned p, int out) { return e32_pin_check(p, out); }
void pin_output(unsigned p, int on)         { e32_pin_output(p, on); }
void pin_set(unsigned p, int v)             { e32_pin_set(p, v); }
int  pin_is_output(unsigned p)              { return e32_pin_is_output(p); }
void pin_pull(unsigned p, int pull)         { e32_pin_pull(p, pull); }

/* Outputs report the value being driven (as on the pico, so toggle works
 * from the output latch).  Inputs read the pad.  Only the input enable is
 * set here, never the pin function: the listing reads every pin, and pins
 * esp32d drives as PWM / I2C / SPI must keep their function. */
int pin_get(unsigned p)
{
    if (e32_pin_is_output(p))
        return p < 32 ? (int)((REG(GPIO_OUT) >> p) & 1) : (int)((REG(GPIO_OUT1) >> (p - 32)) & 1);
    REG(IO_MUX_BASE + iomux_off[p]) |= MUX_IE;
    return e32_pin_get(p);
}
