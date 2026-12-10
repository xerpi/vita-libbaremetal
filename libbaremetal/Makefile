TARGET	= libbaremetal
SRCDIR	= src
INCDIR	= include
MBEDTLS	= external/mbedtls
OBJS	= libc.o utils.o timer.o pervasive.o cdram.o uart.o gpio.o i2c.o iftu.o dsi.o display.o spi.o spi_dbi.o \
	  syscon.o hdmi.o oled.o lcd.o ctrl.o sysroot.o msif.o sdif.o touch.o draw.o font.o \
	  tiny-printf.o font_data.o dsi_data.o pervasive_data.o display_data.o lcd_data.o oled_data.o hdmi_data.o
MBEDTLS_OBJS = $(addprefix mbedtls-,aes.o des.o platform.o platform_util.o)

VITASDK_PREFIX  ?= $(VITASDK)/arm-vita-eabi

PREFIX	= arm-vita-eabi
CC	= $(PREFIX)-gcc
AR	= $(PREFIX)-ar
CFLAGS	= -std=c23 -I$(INCDIR) -I$(MBEDTLS)/include -Iconfig \
	  -DMBEDTLS_CONFIG_FILE='"baremetal_mbedtls_config.h"' -mcpu=cortex-a9 -mthumb-interwork \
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

mbedtls-%.o: $(MBEDTLS)/library/%.c
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

.PHONY: clean install

clean:
	@rm -f $(TARGET).a $(OBJS) $(MBEDTLS_OBJS) $(DEPS)

install: $(TARGET).a
	@mkdir -p $(DESTDIR)$(VITASDK_PREFIX)/lib
	cp $(TARGET).a $(DESTDIR)$(VITASDK_PREFIX)/lib
	@mkdir -p $(DESTDIR)$(VITASDK_PREFIX)/include/baremetal
	cp -r $(INCDIR)/. $(DESTDIR)$(VITASDK_PREFIX)/include/baremetal
	@echo "Installed to $(DESTDIR)$(VITASDK_PREFIX)"

-include $(DEPS)
