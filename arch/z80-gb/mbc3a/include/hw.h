#ifndef _GB_HW_H
#define _GB_HW_H

/* Game Boy (DMG / CGB in DMG mode) I/O registers and the MBC3 of the cartridge
 * (MouseBiteLabs MBC3 Type A board with a donor MBC3A, see task #390). */

#define GB_REG(a)   (*(volatile unsigned char *)(a))

#define P1      GB_REG(0xFF00)  /* joypad: write 0x20 = d-pad rows, 0x10 = buttons; low nibble 0 = pressed */
#define SB      GB_REG(0xFF01)  /* serial data (link port) */
#define SC      GB_REG(0xFF02)  /* serial control */
#define DIV     GB_REG(0xFF04)
#define TIMA    GB_REG(0xFF05)
#define TMA     GB_REG(0xFF06)
#define TAC     GB_REG(0xFF07)
#define IF      GB_REG(0xFF0F)
#define LCDC    GB_REG(0xFF40)
#define STAT    GB_REG(0xFF41)
#define SCY     GB_REG(0xFF42)
#define SCX     GB_REG(0xFF43)
#define LY      GB_REG(0xFF44)
#define BGP     GB_REG(0xFF47)
#define WY      GB_REG(0xFF4A)
#define WX      GB_REG(0xFF4B)
#define IE      GB_REG(0xFFFF)

#define IRQ_VBLANK  0x01
#define IRQ_STAT    0x02
#define IRQ_TIMER   0x04
#define IRQ_SERIAL  0x08
#define IRQ_JOYPAD  0x10

/* LCDC bits */
#define LCDC_ON         0x80
#define LCDC_WIN_9C00   0x40
#define LCDC_WIN_ON     0x20
#define LCDC_TILE_8000  0x10
#define LCDC_BG_9C00    0x08
#define LCDC_OBJ_16     0x04
#define LCDC_OBJ_ON     0x02
#define LCDC_BG_ON      0x01

#define VRAM_TILES  0x8000
#define VRAM_BGMAP  0x9800      /* console: 32 x 32 tiles, used as a ring of 32 rows */
#define VRAM_WINMAP 0x9C00      /* soft keyboard */

/* joypad bits after gb_pad() (1 = pressed) */
#define PAD_RIGHT   0x01
#define PAD_LEFT    0x02
#define PAD_UP      0x04
#define PAD_DOWN    0x08
#define PAD_A       0x10
#define PAD_B       0x20
#define PAD_SELECT  0x40
#define PAD_START   0x80

/* MBC3 */
#define MBC3_RAMEN      GB_REG(0x0000)  /* 0x0A = enable RAM and RTC */
#define MBC3_ROMBANK    GB_REG(0x2000)  /* 1-127 at 0x4000-0x7FFF */
#define MBC3_RAMBANK    GB_REG(0x4000)  /* 0-3 = RAM bank at 0xA000, 0x08-0x0C = RTC register */
#define MBC3_LATCH      GB_REG(0x6000)  /* write 0 then 1 to latch the RTC */
#define CART_RAM        0xA000

#endif
