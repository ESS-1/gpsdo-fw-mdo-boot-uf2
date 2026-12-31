## Copyright (c) 2016, Devan Lai
## Copyright (c) 2026, Eugene Shelkovin
##
## Permission to use, copy, modify, and/or distribute this software
## for any purpose with or without fee is hereby granted, provided
## that the above copyright notice and this permission notice
## appear in all copies.
##
## THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL
## WARRANTIES WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED
## WARRANTIES OF MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE
## AUTHOR BE LIABLE FOR ANY SPECIAL, DIRECT, INDIRECT, OR
## CONSEQUENTIAL DAMAGES OR ANY DAMAGES WHATSOEVER RESULTING FROM
## LOSS OF USE, DATA OR PROFITS, WHETHER IN AN ACTION OF CONTRACT,
## NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF OR IN
## CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.

-include local.mk

# Ignore chip IDCODE in 'erase' and 'program' targets
IGNORE_IDCODE ?= 0

# Build with Link-Time Optimization
LTO ?= 1


PICOLIBC_DIR := ../lib/picolibc
OPENCM3_DIR  := ../libopencm3

include version.mk

UF2_VERSION_BASE = $(shell git describe --dirty --always --tags)
VER_FLAGS = -DUF2_VERSION='"$(UF2_VERSION_BASE)"' -DUF2_INFO_VERSION='"$(UF2_INFO_VERSION)"'

TARGET ?= MDO1A
BINARY := $(TARGET)-bootloader-v$(UF2_INFO_VERSION)

include targets.mk

SRCS := $(wildcard *.c)
SRCS += $(wildcard $(TARGET_COMMON_DIR)/*.c)
SRCS += $(wildcard $(TARGET_SPEC_DIR)/*.c)
SRCS += $(wildcard $(HAL_SHIM_DIR)/*.c)

# Add MDO-1A configuration include directory
LIB_MDO1A_CONFIG_DIR = ../lib/mdo-1a-config

# Add ST7735 lib
LIB_ST7735_DIR = ../lib/st7735
SRCS += $(wildcard $(LIB_ST7735_DIR)/*.c)

# Add SI5351 lib
LIB_SI5351_DIR = ../lib/si5351
SRCS += $(wildcard $(LIB_SI5351_DIR)/*.c)

BUILD = build/$(TARGET)

OBJS += $(addprefix $(BUILD)/,$(SRCS:.c=.o))
DEPS  = $(addprefix $(BUILD)/,$(SRCS:.c=.d))

ELF = $(BUILD)/$(BINARY).elf

all: $(BUILD)/$(BINARY).bin

clean::
	rm -rf build/

include rules.mk

ifeq ($(IGNORE_IDCODE),1)
  OOCD_CPUTAPID := -c "set CPUTAPID 0"
endif

erase:
	$(OOCD) -f $(OOCD_INTERFACE) $(OOCD_CPUTAPID) -f $(OOCD_TARGET) \
            -c "init" -c "reset init" \
            -c "stm32f1x unlock 0; reset halt" \
            -c "flash erase_sector 0 0 last" -c "reset" -c "shutdown"

program: $(BUILD)/$(BINARY).bin
	$(OOCD) -f $(OOCD_INTERFACE) $(OOCD_CPUTAPID) -f $(OOCD_TARGET) \
            -c "program $(ELF) verify reset exit"

.PHONY: all clean erase program

OBJS := $(sort $(OBJS))

# Add the base directory to the header search path
CPPFLAGS += -I.

# Add MDO-1A configuration include directory to the header search path
CPPFLAGS += -I$(LIB_MDO1A_CONFIG_DIR)/include

# Add ST7735 lib directory to the header search path
CPPFLAGS += -I$(LIB_ST7735_DIR)

# Add SI5351 lib directory to the header search path
CPPFLAGS += -I$(LIB_SI5351_DIR)

# Add HAL shim  directory to the header search path
CPPFLAGS += -I$(HAL_SHIM_DIR)/

# Add target config directory to the header search path
CPPFLAGS += -I$(TARGET_COMMON_DIR)/
CPPFLAGS += -I$(TARGET_SPEC_DIR)/

# Add BOOTLOADER_SIZE and BOOTLOADER_DATA_SIZE to the preprocessor definitions and linker flags
ifndef BOOTLOADER_SIZE
  $(error [ERROR] BOOTLOADER_SIZE is not defined in targets.mk for TARGET=$(TARGET))
endif
CPPFLAGS += -DBOOTLOADER_SIZE=$(BOOTLOADER_SIZE)
LDFLAGS += -Wl,--defsym=__BOOTLOADER_SIZE__=$(BOOTLOADER_SIZE)

ifndef BOOTLOADER_DATA_SIZE
  $(error [ERROR] BOOTLOADER_DATA_SIZE is not defined in targets.mk for TARGET=$(TARGET))
endif
CPPFLAGS += -DBOOTLOADER_DATA_SIZE=$(BOOTLOADER_DATA_SIZE)
LDFLAGS += -Wl,--defsym=__BOOTLOADER_DATA_SIZE__=$(BOOTLOADER_DATA_SIZE)

# Add TOTAL_FLASH_SIZE, APP_SIZE, PLUGIN_MODULE_SIZE, and EEPROM_SIZE to the preprocessor definitions
CPPFLAGS += -DTOTAL_FLASH_SIZE=$(TOTAL_FLASH_SIZE)
CPPFLAGS += -DAPP_SIZE=$(APP_SIZE)
CPPFLAGS += -DPLUGIN_MODULE_SIZE=$(PLUGIN_MODULE_SIZE)
CPPFLAGS += -DEEPROM_SIZE=$(EEPROM_SIZE)

# Add SECTION_METADATA_SIZE to the preprocessor definitions
CPPFLAGS += -DSECTION_METADATA_SIZE=$(SECTION_METADATA_SIZE)
LDFLAGS  += -Wl,--defsym=__SECTION_METADATA_SIZE__=$(SECTION_METADATA_SIZE)

# Add UF2_FAMILY, BOARD_MODEL, BOARD_HWID, and FIRMWARE_URL to the preprocessor definitions
CPPFLAGS += -DUF2_FAMILY=$(UF2_FAMILY)
CPPFLAGS += -DBOARD_MODEL='"$(BOARD_MODEL)"'
CPPFLAGS += -DBOARD_HWID='"$(BOARD_HWID)"'
CPPFLAGS += -DFIRMWARE_URL='"$(FIRMWARE_URL)"'
