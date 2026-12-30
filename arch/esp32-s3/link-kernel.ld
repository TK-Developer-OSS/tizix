/* arch/esp32-s3 link-kernel.ld
 * The ROM loader copies the esptool image segments here as they are.
 * Code on the instruction bus of SRAM1, data on the data bus; the two
 * ranges are different parts of the same SRAM (include/plat.h).
 * .bss is cleared by crt0.S.
 */
ENTRY(_start)

/* ROM functions.  Addresses from ESP-IDF v5.5
 * components/esp_rom/esp32s3/ld/esp32s3.rom.ld.  The tizix_ names are the
 * ones the shared diskio.c calls. */
tizix_rom_spiflash_read         = 0x40000a20;
tizix_rom_spiflash_write        = 0x40000a14;
tizix_rom_spiflash_erase_sector = 0x400009fc;
tizix_rom_spiflash_unlock       = 0x40000a2c;
PROVIDE ( uart_tx_wait_idle     = 0x4000069c );
PROVIDE ( intr_matrix_set       = 0x40001b54 );
PROVIDE ( ets_get_cpu_frequency = 0x40001a40 );
PROVIDE ( ets_update_cpu_frequency = 0x40001a4c );
PROVIDE ( ets_delay_us          = 0x40000600 );
PROVIDE ( rom_i2c_writeReg      = 0x40005d60 );
PROVIDE ( rom_i2c_writeReg_Mask = 0x40005d6c );
PROVIDE ( ROM_Boot_Cache_Init   = 0x40001668 );

MEMORY
{
    iram (rx)  : ORIGIN = 0x40378000, LENGTH = 0xC000    /* = DBUS 0x3FC88000 */
    dram (rw)  : ORIGIN = 0x3FC94000, LENGTH = 0x10000
    irom (rx)  : ORIGIN = 0x42000000, LENGTH = 0x100000  /* plat.h IROM_VADDR / IROM_FLASH_SIZE */
    drom (r)   : ORIGIN = 0x3C100000, LENGTH = 0x40000   /* plat.h DROM_VADDR / DROM_FLASH_SIZE */
}

SECTIONS
{
    /* WiFi (PLAT_WIFI): code and constants of the libraries (.a, except libgcc)
     * run from flash, as on the ESP32 port (arch/esp32-wroom-32e/link-kernel.ld).
     * The kernel's own objects and libgcc stay in IRAM: they run while the
     * cache is stopped for a flash write.  Empty without WiFi. */
    .flash.text : {
        *net/ktls.o(.literal .text .literal.* .text.*)
        *libc.a:*(.literal .text .literal.* .text.*)
        *libm.a:*(.literal .text .literal.* .text.*)
        *libnet80211.a:*(.literal .text .literal.* .text.* .iram1 .iram1.* .wifi0iram .wifi0iram.* .wifirxiram .wifirxiram.* .wifislpiram .wifislpiram.* .wifiorslpiram .wifiorslpiram.* .wifislprxiram .wifislprxiram.* .wifiextrairam .wifiextrairam.*)
        *lib[a-fh-z]*.a:*(.literal .text .literal.* .text.* .iram1 .iram1.* .phyiram .phyiram.* .wifi0iram .wifi0iram.* .wifirxiram .wifirxiram.* .wifislpiram .wifislpiram.* .wifiorslpiram .wifiorslpiram.* .wifislprxiram .wifislprxiram.* .wifiextrairam .wifiextrairam.*)
    } > irom

    .flash.rodata : {
        *lib[a-fh-z]*.a:*(.rodata .rodata.* .srodata .srodata.* .rodata_wlog*)
    } > drom

    .text : {
        /* Vector table first (VECBASE is 1KB aligned). */
        KEEP(*(.vectors))
        /* l32r only reaches backwards: literals before their users. */
        *(.literal.entry)
        *(.text.entry)
        *(.literal .text .literal.* .text.* .iram1 .iram1.*)
    } > iram

    .data : {
        *(.rodata .rodata.* .srodata .srodata.*)
        *(.data .data.* .sdata .sdata.* .dram1 .dram1.*)
        *(.rtc.data .rtc.data.* .rtc.force_slow .rtc.force_slow.* .rtc.force_fast .rtc.force_fast.* .rtc.rodata .rtc.rodata.*)
        . = ALIGN(4);
    } > dram

    .bss (NOLOAD) : {
        _bss_start = .;
        *(.bss .bss.* .sbss .sbss.*)
        *(COMMON)
        . = ALIGN(4);
        _bss_end = .;
    } > dram

    __stack_top = ORIGIN(dram) + LENGTH(dram);

    /* Heap for the WiFi libraries (net/osal.c _sbrk): after the process slots,
     * up to the ROM's reserved area (include/plat.h). */
    _heap_start = 0x3FCCC000;
    _heap_end   = 0x3FCE9700;

    /* The code must not run into the data through the alias. */
    ASSERT(ADDR(.text) + SIZEOF(.text) - 0x6F0000 <= ORIGIN(dram), "kernel code overlaps kernel data")

    /DISCARD/ : { *(.comment) *(.eh_frame) *(.xt.prop*) *(.xt.lit*) *(.xtensa.info) }
}
