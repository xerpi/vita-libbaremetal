# SPDX-License-Identifier: MIT
TARGET	= baremetal-sample
SRCDIR	= src
INCDIR	= include
OBJS	= start.o main.o sample_log.o screen.o cards.o volumes.o input.o tv.o uart_cmd.o status.o usb_host.o

ifneq ($(shell command -v arm-none-eabi-gcc),)
CROSS_COMPILE ?= arm-none-eabi-
else
CROSS_COMPILE ?= $(VITASDK)/bin/arm-vita-eabi-
endif

CC	= $(CROSS_COMPILE)gcc
AS	= $(CROSS_COMPILE)as
OBJCOPY	= $(CROSS_COMPILE)objcopy
CFLAGS	= -std=c23 -I$(INCDIR) -mcpu=cortex-a9 -mthumb -mfloat-abi=hard -mfpu=neon \
	  -mthumb-interwork -mno-unaligned-access \
	  -O2 -g3 -Wall -Wno-unused-const-variable -ffreestanding \
	  -ffunction-sections -fdata-sections
LDFLAGS	= -T linker.ld -nostartfiles -nostdlib -Wl,--gc-sections -lbaremetal -lm -lgcc
ASFLAGS	=
DEPS	= $(OBJS:.o=.d)

all: $(TARGET).bin

%.bin: %.elf
	$(OBJCOPY) -S -O binary $^ $@

$(TARGET).elf: $(OBJS)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS)

%.o: $(SRCDIR)/%.c
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

%.o: $(SRCDIR)/%.s
	$(CC) $(ASFLAGS) -MMD -MP -c $< -o $@

.PHONY: clean send

clean:
	@rm -f $(TARGET).bin $(TARGET).elf $(OBJS) $(DEPS)

send: $(TARGET).bin
	curl -T $(TARGET).bin ftp://$(PSVITAIP):1337/ux0:/baremetal/payload.bin
	@echo "Sent."

-include $(DEPS)
