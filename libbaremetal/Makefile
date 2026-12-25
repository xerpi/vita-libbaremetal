# SPDX-License-Identifier: MIT
TARGET	= libbaremetal
SRCDIR	= src
INCDIR	= include
PRINTF	= external/printf/src
FATFS	= external/fatfs/source
OBJS	= libc.o utils.o timer.o pervasive.o cdram.o smc.o uart.o gpio.o i2c.o iftu.o dsi.o display.o spi.o spi_dbi.o \
	  syscon.o hdmi.o oled.o lcd.o ctrl.o sysroot.o board.o msif.o sdif.o part.o touch.o motion.o draw.o font.o \
	  printf.o font_data.o aes.o des.o cec.o clockgen.o udc.o usb_phy.o ehci.o ohci.o usb_bus.o usb_device.o \
	  usb_storage.o usb_hid.o cdc_acm.o log.o log_uart.o log_cdc_acm.o \
	  dmac.o i2s.o spdif.o wm8962.o audio.o \
	  fat.o ff.o ffunicode.o version.o

ifneq ($(shell command -v arm-none-eabi-gcc),)
CROSS_COMPILE ?= arm-none-eabi-
else
CROSS_COMPILE ?= $(VITASDK)/bin/arm-vita-eabi-
endif

CC	= $(CROSS_COMPILE)gcc
AR	= $(CROSS_COMPILE)ar
# The compiler's own target directory, for example /usr/arm-none-eabi
PREFIX	?= $(abspath $(dir $(shell command -v $(CC)))../$(shell $(CC) -dumpmachine))

CFLAGS	= -std=c23 -I$(INCDIR) \
	  -mcpu=cortex-a9 -mthumb -mfloat-abi=hard -mfpu=neon -mthumb-interwork \
	  -mno-unaligned-access \
	  -O2 -g3 -Wall -Wno-unused-const-variable -ffreestanding \
	  -ffunction-sections -fdata-sections
ASFLAGS	=
DEPS	= $(OBJS:.o=.d)
# The git describe of the library's own tree, a clone, submodule or
# worktree. A copy inside another project's tree or an archive gets unknown.
# The header is written only when the string changes.
VERSION	:= $(or $(if $(wildcard ../.git),$(shell git -C .. describe --always --dirty --abbrev=8)),unknown)
VERSION_H := version_string.h
HASH	:= \#
VERSION_LINE := $(HASH)define LIBBAREMETAL_VERSION "$(VERSION)"
ifneq ($(file < $(VERSION_H)),$(VERSION_LINE))
$(file > $(VERSION_H),$(VERSION_LINE))
endif

all: $(TARGET).a

$(TARGET).a: $(OBJS)
	$(AR) rcs $@ $^

%.o: $(SRCDIR)/%.c
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

printf.o: CFLAGS += -I$(PRINTF) -DPRINTF_ALIAS_STANDARD_FUNCTION_NAMES_HARD=1

%.o: $(PRINTF)/printf/%.c
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

fat.o ff.o ffunicode.o: CFLAGS += -I$(FATFS)

%.o: $(FATFS)/%.c
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

version.o: CFLAGS += -I.
version.o: $(VERSION_H)

# Again after a clean in the same run
$(VERSION_H):
	$(file > $@,$(VERSION_LINE))

%.o: $(SRCDIR)/%.s
	$(CC) $(ASFLAGS) -MMD -MP -c $< -o $@

.PHONY: clean install

clean:
	@rm -f $(TARGET).a $(OBJS) $(DEPS) $(VERSION_H)

install: $(TARGET).a
	@mkdir -p $(DESTDIR)$(PREFIX)/lib
	cp $(TARGET).a $(DESTDIR)$(PREFIX)/lib
	@mkdir -p $(DESTDIR)$(PREFIX)/include/baremetal
	cp -r $(INCDIR)/. $(DESTDIR)$(PREFIX)/include/baremetal
	cp $(FATFS)/ff.h $(FATFS)/ffconf.h $(DESTDIR)$(PREFIX)/include/baremetal
	@echo "Installed to $(DESTDIR)$(PREFIX)"

-include $(DEPS)
