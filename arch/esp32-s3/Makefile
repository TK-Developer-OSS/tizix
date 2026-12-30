# tizix arch/esp32-s3
#   ESP32-S3 bare-metal port.  Shares the CPU-level pieces with
#   arch/esp32-wroom-32e (crt0.S, loader.c, diskio.c, the command crt0 and
#   linker script, tools/mkcmd.py, tools/qrun.py); this directory only has
#   what differs on the S3: the memory map (include/plat.h, link-kernel.ld),
#   ROM addresses, watchdogs, UART registers.
#
#   Toolchain: xtensa-esp32s3-elf-gcc, esptool, qemu-system-xtensa (Espressif,
#   -machine esp32s3).
#   make -C arch/esp32-s3            build/arch/esp32-s3/obj/flash.bin (4MB)
#   make -C arch/esp32-s3 run        boot in QEMU (Ctrl-A x to quit)
#   make -C arch/esp32-s3 test       type commands in QEMU (tools/qrun.py)
#   make -C arch/esp32-s3 flash PORT=/dev/ttyACM0
#
#   Flash layout (4MB used, fine on larger chips):
#     0x000000  kernel.img  esptool image read by the ROM loader (the second-stage
#                           bootloader's place; 0x1000 on the ESP32, 0x0 on the S3)
#     0x100000  disk.img    FAT16 3MB (include/plat.h DISK_FLASH_OFF/SIZE)
#
#     0x400000  drom.bin    WiFi build only: library constants (DROM, 0x3C100000)
#     0x440000  irom.bin    WiFi build only: library code (IROM, 0x42000000)
#
#   The second core runs `tzsh -b` scripts (subcore.c, shared with the 32E).
#   Not yet on the S3: PSRAM, USB OTG.

CROSS   = xtensa-esp32s3-elf-
CC      = $(CROSS)gcc
ESPTOOL = esptool
QEMU    = qemu-system-xtensa
E32     = ../esp32-wroom-32e

OBJ  = ../../build/arch/esp32-s3/obj

TICK_HZ ?= 100
# CPU clock in MHz: 240 / 160 / 80 from the PLL (clock.c), 0 = stay on the ROM's 20MHz.
CPU_MHZ ?= 240

COMMONFLAGS = -ffreestanding -fno-builtin -fno-strict-aliasing \
           -fno-tree-loop-distribute-patterns -Os -Wall -Wextra
CFLAGS   = -mabi=windowed -mlongcalls $(COMMONFLAGS) -DARCH_ESP32 -DARCH_ESP32S3 -DTICK_HZ=$(TICK_HZ) -DCPU_MHZ=$(CPU_MHZ) $(KINC) -include include/plat.h
LDFLAGS  = -nostdlib -Wl,--gc-sections -T link-kernel.ld
KLIBS    = -lgcc
UCFLAGS  = -mabi=call0 $(COMMONFLAGS) -Wno-unused-function -Wno-comment \
           -DARCH_ESP32 -DARCH_ESP32S3 -DTICK_HZ=$(TICK_HZ) -Iinclude -include include/plat.h
# tzsh: the smaller tables (TOK_MAX 400, VAR_MAX 24, as on m68k).  With the
# full ones its stack was ~100 bytes short and an interrupt frame at the
# deepest point overwrote its argv ($1) now and then (#421).
UCFLAGS += -DTZSH_SMALL

FLASH_SIZE = 4MB
DISK_OFF   = 0x100000
DISK_IMG   = $(OBJ)/disk.img
DISK_KB    = 3072
MKFS_OPTS  = -s 1

.PHONY: all run test flash clean
all: $(OBJ)/flash.bin

# Network commands: the same as the ESP32 port (they call the kernel TCP,
# net/knet.c; without WiFi they say so and stop), and the MCP server mcpd.
ARCH_UCMDS = telnet nettest ifconfig netstat ping dig curl arp nc bigbss mcpd

# Peripheral commands (#112), as on the ESP32: the resident esp32d holds the
# hardware and esp32-* ask it through the mailbox.  Sources are the ESP32's
# cmd/; cmd/esp32io.h there picks arch/esp32-s3/cmd/esp32io.h for the S3.
E32CMDS = gpio pwm adc i2c spi rgb
ARCH_DIRBINS = $(foreach c,$(E32CMDS),$(OBJ)/bin/esp32-$(c).bin) $(OBJ)/bin/esp32d.bin

include ../common-gcc.mk

# arch-specific objects; crt0 / diskio / loader come from the ESP32 port
AOBJ = $(OBJ)/crt0.o $(OBJ)/kmain.o $(OBJ)/clock.o $(OBJ)/console.o $(OBJ)/diskio.o $(OBJ)/loader.o \
       $(OBJ)/gpio_hw.o $(OBJ)/gpiodev.o $(OBJ)/subcore.o $(OBJ)/subcore_s.o
KOBJ = $(AOBJ) $(LOBJ) $(SOBJ) $(FSBACKEND)

$(OBJ)/crt0.o: $(E32)/crt0.S $(HDRS) | $(OBJ)
	$(CC) $(CFLAGS) -c -o $@ $<
$(OBJ)/diskio.o: $(E32)/diskio.c $(HDRS) | $(OBJ)
	$(CC) $(CFLAGS) -c -o $@ $<
$(OBJ)/loader.o: $(E32)/loader.c $(HDRS) | $(OBJ)
	$(CC) $(CFLAGS) -c -o $@ $<
$(OBJ)/subcore.o: $(E32)/subcore.c $(HDRS) | $(OBJ)
	$(CC) $(CFLAGS) -c -o $@ $<
$(OBJ)/subcore_s.o: $(E32)/subcore_s.S $(HDRS) | $(OBJ)
	$(CC) $(CFLAGS) -c -o $@ $<

# ---- WiFi (same code as the ESP32 port, ../esp32-wroom-32e/net) ----
#   Built with WiFi when the S3 libraries are in WIFI_BLOBS (Arduino-ESP32
#   3.3.2 esp32s3 libs: lib/, dio_qspi/ and ld/ hold the .a files); WIFI=0
#   leaves it out.  The libraries' code runs from flash (link-kernel.ld,
#   include/plat.h IROM_* / DROM_*), so the flash image grows to 8MB.
WIFI_BLOBS ?= $(HOME)/tools/esp32s3-wifi-blobs
WIFI ?= $(if $(wildcard $(WIFI_BLOBS)/lib/libnet80211.a),1,0)
KDEPS =
ifeq ($(WIFI),1)
FLASH_SIZE = 8MB
CFLAGS += -DPLAT_WIFI
NET = $(E32)/net
WINC  = -I$(WIFI_BLOBS)/dio_qspi/include \
        -I$(WIFI_BLOBS)/include/esp_rom/esp32s3/include/esp32s3 \
        -I$(WIFI_BLOBS)/include/freertos/config/include/freertos \
        -I$(WIFI_BLOBS)/include/freertos/config/xtensa/include/freertos \
        -I$(WIFI_BLOBS)/include/freertos/FreeRTOS-Kernel/portable/xtensa/include/freertos \
        -I$(WIFI_BLOBS)/include/freertos/FreeRTOS-Kernel/include/freertos \
        $(shell find $(WIFI_BLOBS)/include -type d \( -name include -o -name platform_include -o -path '*esp32s3/include' -o -path '*esp32s3/register' \) 2>/dev/null | grep -v -E 'esp32(c|h|p)|esp32s2|/esp32/|riscv|linux|/test|/include/lwip/' | sed 's/^/-I/')
NOBJ  = $(addprefix $(OBJ)/net/, osal.o osi.o stubs.o wifi.o ctx.o netif_wifi.o knet.o kquery.o ktls.o)
LWIP_DIR ?= $(HOME)/tools/lwip-2.2.0
LWINC = -I$(NET)/lwip-port -I$(LWIP_DIR)/src/include
LWSRC = $(wildcard $(LWIP_DIR)/src/core/*.c) $(wildcard $(LWIP_DIR)/src/core/ipv4/*.c) $(LWIP_DIR)/src/netif/ethernet.c \
        $(LWIP_DIR)/src/apps/sntp/sntp.c
LWOBJ = $(patsubst $(LWIP_DIR)/src/%.c,$(OBJ)/lwip/%.o,$(LWSRC))
LWHDR = $(NET)/lwip-port/lwipopts.h $(NET)/lwip-port/arch/cc.h
$(OBJ)/lwip/%.o: $(LWIP_DIR)/src/%.c $(LWHDR) | $(OBJ)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -Wno-unused-parameter -Wno-sign-compare -Wno-address $(LWINC) -c -o $@ $<
$(OBJ)/liblwip.a: $(LWOBJ)
	rm -f $@
	$(CROSS)ar rcs $@ $^
MBEDCFG = -DMBEDTLS_CONFIG_FILE='"mbedtls/esp_config.h"'
$(OBJ)/net/netif_wifi.o $(OBJ)/net/knet.o $(OBJ)/net/kquery.o $(OBJ)/net/ktls.o: $(OBJ)/net/%.o: $(NET)/%.c $(NET)/osal.h $(LWHDR) $(HDRS) | $(OBJ)
	mkdir -p $(OBJ)/net
	$(CC) $(CFLAGS) $(LWINC) $(WINC) $(MBEDCFG) -Wno-unused-parameter -c -o $@ $<
$(OBJ)/net/%.o: $(NET)/%.c $(NET)/osal.h $(HDRS) | $(OBJ)
	mkdir -p $(OBJ)/net
	$(CC) $(CFLAGS) $(WINC) -Wno-unused-parameter -Wno-cast-function-type -Wno-missing-field-initializers -Wno-sign-compare -c -o $@ $<
$(OBJ)/net/%.o: $(NET)/%.S | $(OBJ)
	mkdir -p $(OBJ)/net
	$(CC) $(CFLAGS) -c -o $@ $<
# The .a files are spread over three directories in the Arduino package.
WLIBNAMES = libnet80211.a libpp.a libcore.a libphy.a libesp_phy.a libbtbb.a \
          libesp_wifi.a libesp_hw_support.a libsoc.a libhal.a libesp_rom.a liblog.a libesp_common.a \
          libefuse.a libesp_security.a libwpa_supplicant.a libmbedcrypto.a libmbedtls.a libmbedx509.a libmbedtls_2.a
WLIBS = $(foreach l,$(WLIBNAMES),$(firstword $(wildcard $(WIFI_BLOBS)/lib/$(l) $(WIFI_BLOBS)/dio_qspi/$(l) $(WIFI_BLOBS)/ld/$(l))))
KOBJ += $(NOBJ) $(OBJ)/net_s3.o
$(OBJ)/net_s3.o: net_s3.c $(NET)/osal.h $(HDRS) | $(OBJ)
	$(CC) $(CFLAGS) -I$(NET) -c -o $@ $<
KLIBS = -Wl,--start-group $(OBJ)/liblwip.a $(WLIBS) -lc -lgcc -Wl,--end-group
KDEPS = $(OBJ)/liblwip.a
# memcpy / memset to peripheral registers by words (net/stubs.c __wrap_memcpy)
KLIBS += -Wl,--wrap=memcpy -Wl,--wrap=memset
LDFLAGS += -L$(WIFI_BLOBS)/ld -T esp32s3.rom.ld -T esp32s3.rom.api.ld -T esp32s3.rom.libgcc.ld -T esp32s3.peripherals.ld
endif

$(OBJ)/kernel.elf: $(KOBJ) $(KDEPS) link-kernel.ld
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(KOBJ) $(KLIBS) -Wl,-Map,$(OBJ)/kernel.map
	$(CROSS)size -A $@ | grep -E '^\.(text|data|bss|flash)'

# The ROM loader gets the RAM part; the flash part (.flash.*) is written raw
# at DROM_OFF / IROM_OFF (include/plat.h).
$(OBJ)/kernel.img: $(OBJ)/kernel.elf
	$(CROSS)objcopy -R .flash.text -R .flash.rodata $< $(OBJ)/kernel.ram.elf 2>/dev/null
	$(ESPTOOL) --chip esp32s3 elf2image --flash-mode dio --flash-freq 40m \
	    --flash-size $(FLASH_SIZE) -o $@ $(OBJ)/kernel.ram.elf
	$(CROSS)objcopy -O binary -j .flash.rodata $< $(OBJ)/drom.bin
	$(CROSS)objcopy -O binary -j .flash.text $< $(OBJ)/irom.bin
DROM_OFF = 0x400000
IROM_OFF = 0x440000
ifeq ($(WIFI),1)
FLASHPARTS = $(DROM_OFF) $(OBJ)/drom.bin $(IROM_OFF) $(OBJ)/irom.bin
endif

# ---- external commands (same scheme as the ESP32 port: link 3 times at
#      shifted addresses, tools/mkcmd.py builds the relocation table).
#      UTBASE / UDBASE = slot 1 (include/plat.h PROC_TEXT_BASE / PROC_DATA_BASE).
UTBASE  = 0x40394000
UDBASE  = 0x3FCB8000
UTSIZE  = 0x10000
UDSIZE  = 0x10000
UTSHIFT = 0x00100000
UDSHIFT = 0x00200000

ULINK   = $(CC) -mabi=call0 -nostdlib -Wl,-T,$(E32)/user/cmd.ld
UCRT    = $(OBJ)/crt0cmd.o

$(OBJ)/crt0cmd.o: $(E32)/user/crt0cmd.S | $(OBJ)
	$(CC) $(UCFLAGS) -c -o $@ $<

$(OBJ)/%.bin: $(OBJ)/ucmd_%.o $(UCRT) $(E32)/user/cmd.ld $(E32)/tools/mkcmd.py
	$(ULINK) -Wl,--defsym=TBASE=$(UTBASE) -Wl,--defsym=DBASE=$(UDBASE) \
	    -o $(OBJ)/$*.elf $(UCRT) $<
	$(ULINK) -Wl,--defsym=TBASE=$(UTBASE)+$(UTSHIFT) -Wl,--defsym=DBASE=$(UDBASE) \
	    -o $(OBJ)/$*.t.elf $(UCRT) $<
	$(ULINK) -Wl,--defsym=TBASE=$(UTBASE) -Wl,--defsym=DBASE=$(UDBASE)+$(UDSHIFT) \
	    -o $(OBJ)/$*.d.elf $(UCRT) $<
	python3 $(E32)/tools/mkcmd.py $(OBJ)/$*.elf $(OBJ)/$*.t.elf $(OBJ)/$*.d.elf $@ \
	    $(UTSHIFT) $(UDSHIFT) $(UTSIZE) $(UDSIZE)

.SECONDARY:

# ---- esp32d and esp32-* (sources in $(E32)/cmd) ----
define LINK3
	$(ULINK) -Wl,--defsym=TBASE=$(UTBASE) -Wl,--defsym=DBASE=$(UDBASE) \
	    -o $(OBJ)/$(1).elf $(UCRT) $(2)
	$(ULINK) -Wl,--defsym=TBASE=$(UTBASE)+$(UTSHIFT) -Wl,--defsym=DBASE=$(UDBASE) \
	    -o $(OBJ)/$(1).t.elf $(UCRT) $(2)
	$(ULINK) -Wl,--defsym=TBASE=$(UTBASE) -Wl,--defsym=DBASE=$(UDBASE)+$(UDSHIFT) \
	    -o $(OBJ)/$(1).d.elf $(UCRT) $(2)
	python3 $(E32)/tools/mkcmd.py $(OBJ)/$(1).elf $(OBJ)/$(1).t.elf $(OBJ)/$(1).d.elf $@ \
	    $(UTSHIFT) $(UDSHIFT) $(UTSIZE) $(UDSIZE)
endef

E32HDRS = $(E32)/cmd/esp32io.h $(E32)/cmd/esp32d.h cmd/esp32io.h $(UHDRS)
$(OBJ)/e32_%.o: $(E32)/cmd/%.c $(E32HDRS) | $(OBJ)
	$(CC) $(UCFLAGS) -I$(TZSRC) -I$(E32)/cmd -c -o $@ $<
E32DOBJ = $(OBJ)/e32_esp32d.o $(foreach c,$(E32CMDS),$(OBJ)/e32_$(c).o) $(OBJ)/romcall.o
$(OBJ)/romcall.o: cmd/romcall.S | $(OBJ)
	$(CC) $(UCFLAGS) -c -o $@ $<
$(OBJ)/bin/esp32d.bin: $(E32DOBJ) $(UCRT) $(E32)/user/cmd.ld $(E32)/tools/mkcmd.py
	@mkdir -p $(dir $@)
	$(call LINK3,e32_esp32d,$(E32DOBJ))
$(OBJ)/e32c_%.o: $(E32)/cmd/client.c $(E32HDRS) | $(OBJ)
	$(CC) $(UCFLAGS) -I$(TZSRC) -I$(E32)/cmd -DDEV='"$*"' -c -o $@ $<
$(OBJ)/bin/esp32-%.bin: $(OBJ)/e32c_%.o $(UCRT) $(E32)/user/cmd.ld $(E32)/tools/mkcmd.py
	@mkdir -p $(dir $@)
	$(call LINK3,e32c_$*,$<)

$(OBJ)/flash.bin: $(OBJ)/kernel.img $(DISK_IMG)
	$(ESPTOOL) --chip esp32s3 merge-bin --pad-to-size $(FLASH_SIZE) -o $@ \
	    0x0 $(OBJ)/kernel.img $(DISK_OFF) $(DISK_IMG) $(FLASHPARTS)

run: $(OBJ)/flash.bin
	cp $< $<.run
	$(QEMU) -nographic -machine esp32s3 -drive file=$<.run,if=mtd,format=raw

CMDS ?= 'ls /' 'echo hello | cat' ps free
test: $(OBJ)/flash.bin
	QEMU_MACHINE=esp32s3 python3 -u $(E32)/tools/qrun.py $< $(CMDS)

PORT ?= /dev/ttyACM0
flash: $(OBJ)/kernel.img $(DISK_IMG)
	$(ESPTOOL) --chip esp32s3 -p $(PORT) -b 921600 write-flash --flash-mode dio --flash-freq 40m \
	    --flash-size $(FLASH_SIZE) 0x0 $(OBJ)/kernel.img $(DISK_OFF) $(DISK_IMG) $(FLASHPARTS)

clean:
	rm -rf $(OBJ)
