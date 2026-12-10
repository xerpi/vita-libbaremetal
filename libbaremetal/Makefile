TARGET	= libbaremetal
SRCDIR	= src
INCDIR	= include
MBEDTLS	= external/mbedtls
OBJS	= libc.o utils.o timer.o pervasive.o cdram.o uart.o gpio.o i2c.o iftu.o dsi.o display.o spi.o spi_dbi.o \
	  syscon.o hdmi.o oled.o lcd.o ctrl.o sysroot.o msif.o sdif.o touch.o draw.o font.o \
	  tiny-printf.o font_data.o aes.o des.o
MBEDTLS_OBJS = $(addprefix mbedtls-,aes.o des.o platform.o platform_util.o)

ifneq ($(shell command -v arm-none-eabi-gcc),)
CROSS_COMPILE ?= arm-none-eabi-
else
CROSS_COMPILE ?= $(VITASDK)/bin/arm-vita-eabi-
endif

CC	= $(CROSS_COMPILE)gcc
AR	= $(CROSS_COMPILE)ar
# The compiler's own target directory, for example /usr/arm-none-eabi
PREFIX	?= $(abspath $(dir $(shell command -v $(CC)))../$(shell $(CC) -dumpmachine))

CFLAGS	= -std=c23 -I$(INCDIR) -I$(MBEDTLS)/include -Iconfig \
	  -DMBEDTLS_CONFIG_FILE='"baremetal_mbedtls_config.h"' \
	  -mcpu=cortex-a9 -mthumb -mfloat-abi=hard -mfpu=neon -mthumb-interwork \
	  -O2 -g3 -Wall -Wno-unused-const-variable -ffreestanding
ASFLAGS	=
DEPS	= $(OBJS:.o=.d) $(MBEDTLS_OBJS:.o=.d)

all: $(TARGET).a

$(TARGET).a: $(OBJS) $(MBEDTLS_OBJS)
	$(AR) rcs $@ $^

%.o: $(SRCDIR)/%.c
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

%.o: $(SRCDIR)/%.s
	$(CC) $(ASFLAGS) -MMD -MP -c $< -o $@

# GCC 15 sees an out of bounds read in the mbedtls_xor_no_simd() tail loop
# that the loop condition rules out
mbedtls-%.o: $(MBEDTLS)/library/%.c
	$(CC) $(CFLAGS) -Wno-array-bounds -MMD -MP -c $< -o $@

.PHONY: clean install

clean:
	@rm -f $(TARGET).a $(OBJS) $(MBEDTLS_OBJS) $(DEPS)

install: $(TARGET).a
	@mkdir -p $(DESTDIR)$(PREFIX)/lib
	cp $(TARGET).a $(DESTDIR)$(PREFIX)/lib
	@mkdir -p $(DESTDIR)$(PREFIX)/include/baremetal
	cp -r $(INCDIR)/. $(DESTDIR)$(PREFIX)/include/baremetal
	@echo "Installed to $(DESTDIR)$(PREFIX)"

-include $(DEPS)
