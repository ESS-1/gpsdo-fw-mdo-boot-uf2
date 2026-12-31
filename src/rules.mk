##
## This file is derived from the libopencm3 project.
##
## Copyright (C) 2009 Uwe Hermann <uwe@hermann-uwe.de>
## Copyright (C) 2010 Piotr Esden-Tempski <piotr@esden.net>
## Copyright (C) 2013 Frantisek Burian <BuFran@seznam.cz>
## Copyright (C) 2016 Devan Lai
## Copyright (C) 2026 Eugene Shelkovin
##
## This library is free software: you can redistribute it and/or modify
## it under the terms of the GNU Lesser General Public License as published by
## the Free Software Foundation, either version 3 of the License, or
## (at your option) any later version.
##
## This library is distributed in the hope that it will be useful,
## but WITHOUT ANY WARRANTY; without even the implied warranty of
## MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
## GNU Lesser General Public License for more details.
##
## You should have received a copy of the GNU Lesser General Public License
## along with this library.  If not, see <http://www.gnu.org/licenses/>.
##

# Be silent per default, but 'make V=1' will show all compiler calls.
ifneq ($(V),1)
  Q           := @
  NULL        := 2>/dev/null
endif

####################################################################
# Target Architecture flags
ifeq ($(ARCH),STM32F1)
  LIBNAME      = opencm3_stm32f1
  LIB_TARGETS  = stm32/f1
  DEFS        += -DSTM32F1
  FP_FLAGS    ?= -msoft-float
  ARCH_FLAGS   = -mthumb -mcpu=cortex-m3 $(FP_FLAGS) -mfix-cortex-m3-ldrd
  OOCD_TARGET ?= target/stm32f1x.cfg
  FLASH_BASE  ?= 0x08000000
else
  $(error Target architecture $(ARCH) not supported)
endif

####################################################################
# OpenOCD specific variables

OOCD           ?= openocd
OOCD_INTERFACE ?= interface/stlink.cfg

####################################################################
# Executables

PREFIX         ?= arm-none-eabi

CC             := $(PREFIX)-gcc
LD             := $(PREFIX)-gcc
OBJCOPY        := $(PREFIX)-objcopy
OBJDUMP        := $(PREFIX)-objdump

####################################################################
# Picolibc

SRC_ABS_DIR             := $(shell pwd -W 2>/dev/null || pwd)
PICOLIBC_TOOLCHAIN      := picolibc-cortex-m3.cmake
PICOLIBC_BUILD_DIR      := build/picolibc-m3/build
PICOLIBC_INSTALL_DIR    := build/picolibc-m3/install
PICOLIBC_LIB            := $(PICOLIBC_INSTALL_DIR)/lib/libc.a

GCC_BUILTIN_INCLUDE_DIR := $(subst \,/,$(shell $(CC) -print-file-name=include))
GCC_FIXED_INCLUDE_DIR   := $(subst \,/,$(shell $(CC) -print-file-name=include-fixed))

PICOLIBC_INC_FLAGS := -nostdinc \
	-isystem "$(SRC_ABS_DIR)/$(PICOLIBC_INSTALL_DIR)/include" \
	-isystem "$(GCC_BUILTIN_INCLUDE_DIR)" \
	-isystem "$(GCC_FIXED_INCLUDE_DIR)"

####################################################################
# libopencm3 files

INCLUDE_DIR = $(OPENCM3_DIR)/include
LIB_DIR     = $(OPENCM3_DIR)/lib

####################################################################
# C flags

CFLAGS      += -Os -g -std=c23
CFLAGS      += -Wextra -Wshadow -Wimplicit-function-declaration
CFLAGS      += -Wredundant-decls -Wmissing-prototypes -Wstrict-prototypes
CFLAGS      += -fno-common -ffunction-sections -fdata-sections

ifeq ($(LTO),1)
  CFLAGS  += -flto
endif

####################################################################
# C preprocessor flags

CPPFLAGS    += -MD
CPPFLAGS    += -Wall -Wundef
CPPFLAGS    += $(PICOLIBC_INC_FLAGS)
CPPFLAGS    += -I$(INCLUDE_DIR) $(DEFS) -DNDEBUG

####################################################################
# Linker flags

LDFLAGS    += --static -nostartfiles -nostdlib
# Forbid heap usage at link time (no __wrap_* stubs provided, so any call breaks linking)
LDFLAGS    += -Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=free,--wrap=sbrk,--wrap=_sbrk
LDFLAGS    += -L$(LIB_DIR)
LDFLAGS    += -L$(LIB_DIR)/$(LIB_TARGETS)
LDFLAGS    += -T$(LDSCRIPT)
LDFLAGS    += -Wl,-Map=$(*).map
LDFLAGS    += -Wl,--gc-sections
LDFLAGS    += -Wl,--print-memory-usage

ifeq ($(LTO),1)
  LDFLAGS += -flto
endif

####################################################################
# Used libraries

LDLIBS     += -l$(LIBNAME)
LDLIBS     += -Wl,--start-group "$(PICOLIBC_LIB)" -lgcc -Wl,--end-group

####################################################################
####################################################################
####################################################################
.SECONDEXPANSION:
.SECONDARY:

elf: $(BUILD)/$(BINARY).elf
bin: $(BUILD)/$(BINARY).bin
hex: $(BUILD)/$(BINARY).hex
list: $(BUILD)/$(BINARY).list

images: $(BUILD)/$(BINARY).images

ifeq (,$(wildcard $(LDSCRIPT)))
  $(error Unable to find specified linker script: $(LDSCRIPT))
endif


$(PICOLIBC_LIB): $(PICOLIBC_TOOLCHAIN)
	@printf "  CMAKE   picolibc\n"
	$(Q)cmake -G Ninja \
		-S "$(PICOLIBC_DIR)" \
		-B "$(PICOLIBC_BUILD_DIR)" \
		-DCMAKE_TOOLCHAIN_FILE="$(SRC_ABS_DIR)/$(PICOLIBC_TOOLCHAIN)" \
		-DCMAKE_C_COMPILER=$(CC) \
		-DCMAKE_BUILD_TYPE=MinSizeRel \
		-D__PREFER_SIZE_OVER_SPEED=ON \
		-DENABLE_MALLOC=OFF \
		-D__SINGLE_THREAD=ON \
		-D__THREAD_LOCAL_STORAGE=OFF \
		-D__GLOBAL_ERRNO=ON \
		-D__IO_DEFAULT=i \
		-D__IO_FLOAT=OFF \
		-D__IO_C99_FORMATS=ON \
		-D__IO_LONG_LONG=OFF \
		-DTESTS=OFF
	@printf "  BUILD   picolibc\n"
	$(Q)cmake --build "$(PICOLIBC_BUILD_DIR)"
	$(Q)cmake --install "$(PICOLIBC_BUILD_DIR)" --prefix "$(PICOLIBC_INSTALL_DIR)"

picolibc: $(PICOLIBC_LIB)

LIB_CFLAGS := $(PICOLIBC_INC_FLAGS) -DNDEBUG
LIB_CMD_PREFIX :=
ifeq ($(LTO),1)
  LIB_CFLAGS += -flto -ffat-lto-objects
  LIB_CMD_PREFIX := AR="arm-none-eabi-gcc-ar" RANLIB="arm-none-eabi-gcc-ranlib"
endif
LIB_CMD_PREFIX += CFLAGS='$(LIB_CFLAGS)'

$(LIB_DIR)/lib$(LIBNAME).a: $(PICOLIBC_LIB)
	$(Q)$(LIB_CMD_PREFIX) $(MAKE) -C $(OPENCM3_DIR) TARGETS="$(LIB_TARGETS)"

# Generate QR code artifacts from FIRMWARE_URL at build time
OBJS += $(BUILD)/url_qr_data.o

$(BUILD)/url_qr_data.c $(BUILD)/url_qr_data.h &: $(LIB_ST7735_DIR)/generate_qr.py
	@printf "  GEN_QR  $@\n"
	$(Q)python3 $< --url "$(FIRMWARE_URL)" --out-prefix $(BUILD)/url_qr_data --symbol g_url_qr --section ".boot_data"

$(OBJS): | $(BUILD)/url_qr_data.h $(PICOLIBC_LIB)
CPPFLAGS += -I$(BUILD)

locm3: $(LIB_DIR)/lib$(LIBNAME).a

%.images: %.bin %.hex %.list %.map
	@printf "*** $* images generated ***\n"

CRC_SCRIPT := $(LIB_MDO1A_CONFIG_DIR)/tools/update_crc.py

%.bin: %.elf $(CRC_SCRIPT)
	@printf "  OBJCOPY $(*).bin\n"
	$(Q)$(OBJCOPY) -Obinary --gap-fill 0xff --pad-to=$$(($(FLASH_BASE) + $(BOOTLOADER_SIZE) + $(BOOTLOADER_DATA_SIZE))) $(*).elf $(*).bin
	@printf "  CRC32   $(*).bin (.rom_crc32)\n"
	$(Q)python3 $(CRC_SCRIPT) .rom_crc32 $(*).bin $(*).elf --start-addr $(FLASH_BASE) --bin-base $(FLASH_BASE)
	@printf "  CRC32   $(*).bin (.boot_data_crc32)\n"
	$(Q)python3 $(CRC_SCRIPT) .boot_data_crc32 $(*).bin $(*).elf --start-section .boot_data --bin-base $(FLASH_BASE)

%.hex: %.bin
	@printf "  OBJCOPY $(*).hex\n"
	$(Q)$(OBJCOPY) -Oihex $(*).elf $(*).hex

%.list: %.bin
	@printf "  OBJDUMP $(*).list\n"
	$(Q)$(OBJDUMP) -S $(*).elf > $(*).list

%.elf %.map: $(OBJS) $(LDSCRIPT) $(LIB_DIR)/lib$(LIBNAME).a $(PICOLIBC_LIB)
	@printf "  LD      $(*).elf\n"
	$(Q)$(LD) $(LDFLAGS) $(ARCH_FLAGS) $(OBJS) $(LDLIBS) -o $(*).elf

$(BUILD)/%.o: %.c $(LIB_DIR)/lib$(LIBNAME).a
	@printf "  CC      $(*).c\n"
	@mkdir -p $(dir $@)
	$(Q)$(CC) $(CFLAGS) $(CPPFLAGS) $(ARCH_FLAGS) $(VER_FLAGS) -o $@ -c $(*).c

# Rule to compile C files generated inside the build directory
$(BUILD)/%.o: $(BUILD)/%.c
	@printf "  CC      $<\n"
	@mkdir -p $(dir $@)
	$(Q)$(CC) $(CFLAGS) $(CPPFLAGS) $(ARCH_FLAGS) $(VER_FLAGS) -o $@ -c $<

clean::
	@printf "  CLEAN   libopencm3\n"
	$(Q)$(MAKE) -C $(OPENCM3_DIR) clean TARGETS="$(LIB_TARGETS)"

.PHONY: images clean elf bin hex list locm3 picolibc

-include $(OBJS:.o=.d)
