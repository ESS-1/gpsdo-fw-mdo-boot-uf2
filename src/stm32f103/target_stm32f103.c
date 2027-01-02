/*
 * Copyright (c) 2016, Devan Lai
 * Copyright (c) 2026, Eugene Shelkovin
 *
 * Permission to use, copy, modify, and/or distribute this software
 * for any purpose with or without fee is hereby granted, provided
 * that the above copyright notice and this permission notice
 * appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL
 * WARRANTIES WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED
 * WARRANTIES OF MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE
 * AUTHOR BE LIABLE FOR ANY SPECIAL, DIRECT, INDIRECT, OR
 * CONSEQUENTIAL DAMAGES OR ANY DAMAGES WHATSOEVER RESULTING FROM
 * LOSS OF USE, DATA OR PROFITS, WHETHER IN AN ACTION OF CONTRACT,
 * NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF OR IN
 * CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */

/* Common STM32F103 target functions */

#include <libopencm3/stm32/rcc.h>
#include <libopencm3/stm32/gpio.h>
#include <libopencm3/stm32/spi.h>
#include <libopencm3/stm32/i2c.h>
#include <libopencm3/stm32/st_usbfs.h>
#include <libopencm3/stm32/flash.h>
#include <libopencm3/stm32/desig.h>
#include <libopencm3/stm32/crc.h>
#include <libopencm3/cm3/scb.h>
#include <string.h>

#include "target.h"
#include "config.h"
#include "boot_data.h"
#include "si5351.h"
#include "st7735.h"
#include "systick_hal.h"
#include "compressed_font.h"
#include "bootlog.h"
#include "flashmap.h"
#include "colors.h"
#include "section_metadata_defs.h"

_Static_assert((BOOTLOADER_SIZE + BOOTLOADER_DATA_SIZE + APP_SIZE + PLUGIN_MODULE_SIZE + EEPROM_SIZE == TOTAL_FLASH_SIZE), "Incompatible flash layout");


typedef enum {
    SECTION_STATUS_VALID,
    SECTION_STATUS_EMPTY,
    SECTION_STATUS_INVALID_HWID,
    SECTION_STATUS_CRC_ERROR,
} SectionStatus;

static SectionStatus g_sectionStatuses[G_SECTIONS_COUNT] = { 0 };
static bool g_allSectionsValid = false;
static bool g_bootloaderCrcError = false;


static void target_error_handler(void) __attribute__((noreturn));
static void target_error_handler(void) 
{
    __asm__("cpsid i"); // Disable IRQ
    while (1) {}
}

void target_gpio_enable(void) {
    if (USES_GPIOA) {
        rcc_periph_clock_enable(RCC_GPIOA);
    }
    if (USES_GPIOB) {
        rcc_periph_clock_enable(RCC_GPIOB);
    }
    if (USES_GPIOC) {
        rcc_periph_clock_enable(RCC_GPIOC);
    }
}

void target_gpio_disable(void) {
    if (USES_GPIOA) {
        rcc_periph_clock_disable(RCC_GPIOA);
    }
    if (USES_GPIOB) {
        rcc_periph_clock_disable(RCC_GPIOB);
    }
    if (USES_GPIOC) {
        rcc_periph_clock_disable(RCC_GPIOC);
    }
}

bool target_is_button_pressed(void) {
    // Setup the internal pull-up/pull-down for the button
    const uint8_t mode = GPIO_MODE_INPUT;
    const uint8_t conf = GPIO_CNF_INPUT_PULL_UPDOWN;
    gpio_set_mode(BUTTON_GPIO_PORT, mode, conf, BUTTON_GPIO_PIN);

    if (BUTTON_ACTIVE_HIGH) {
        gpio_clear(BUTTON_GPIO_PORT, BUTTON_GPIO_PIN);
    } else {
        gpio_set(BUTTON_GPIO_PORT, BUTTON_GPIO_PIN);
    }

    // Wait for voltage to settle
    {
        int t = 1024;
        while (--t) {
            __asm__ volatile("nop");
        }
    }

    // Check if the user button is held down
    bool btn = gpio_get(BUTTON_GPIO_PORT, BUTTON_GPIO_PIN);
    return BUTTON_ACTIVE_HIGH ? btn : !btn;
}

static void target_lcd_io_init(void)
{
    // Init GPIO
    gpio_set(LCD_RES_GPIO_PORT, LCD_RES_PIN);
    gpio_set(LCD_CS_GPIO_PORT, LCD_CS_PIN);
    gpio_set(LCD_DC_GPIO_PORT, LCD_DC_PIN);

    gpio_set_mode(LCD_RES_GPIO_PORT, GPIO_MODE_OUTPUT_2_MHZ, GPIO_CNF_OUTPUT_PUSHPULL, LCD_RES_PIN);
    gpio_set_mode(LCD_CS_GPIO_PORT, GPIO_MODE_OUTPUT_2_MHZ, GPIO_CNF_OUTPUT_PUSHPULL, LCD_CS_PIN);
    gpio_set_mode(LCD_DC_GPIO_PORT, GPIO_MODE_OUTPUT_50_MHZ, GPIO_CNF_OUTPUT_PUSHPULL, LCD_DC_PIN);
}

static void target_lcd_spi_init(void)
{
    // Enable SPI clock
    rcc_periph_clock_enable(LCD_SPI_RCC);
    spi_disable(LCD_SPI);

    // Configure SPI pins (SCK and MOSI) as Alternate Function Push-Pull (50MHz)
    gpio_set_mode(LCD_SPI_GPIO_PORT, GPIO_MODE_OUTPUT_50_MHZ, GPIO_CNF_OUTPUT_ALTFN_PUSHPULL, LCD_SPI_PINS);

    // Reset and init SPI
    spi_init_master(
        LCD_SPI,
        SPI_CR1_BAUDRATE_FPCLK_DIV_8,
        SPI_CR1_CPOL_CLK_TO_0_WHEN_IDLE,
        SPI_CR1_CPHA_CLK_TRANSITION_1,
        SPI_CR1_DFF_8BIT,
        SPI_CR1_MSBFIRST);

    spi_enable_software_slave_management(LCD_SPI);
    spi_set_nss_high(LCD_SPI);

    // Enable SPI
    spi_enable(LCD_SPI);
}

static void target_pll_i2c_init(void)
{
    // Enable peripheral clock for AFIO
    rcc_periph_clock_enable(RCC_AFIO);

    // Apply pin remapping if defined
#ifdef PLL_I2C_AFIO_MAPR
    gpio_primary_remap(0, PLL_I2C_AFIO_MAPR);
#endif

    // Configure I2C GPIO as Alternate Function Open-Drain (2 MHz)
    gpio_set_mode(PLL_I2C_GPIO_PORT, GPIO_MODE_OUTPUT_2_MHZ, GPIO_CNF_OUTPUT_ALTFN_OPENDRAIN, PLL_I2C_PINS);

    // Enable peripheral clock for I2C1
    rcc_periph_clock_enable(PLL_I2C_RCC);

    // Hardware reset I2C peripheral state machine
    rcc_periph_reset_pulse(PLL_I2C_RST);

    // Reset and configure I2C for 100 kHz standard mode (8 MHz APB1 clock)
    i2c_set_speed(PLL_I2C, i2c_speed_sm_100k, 8);
    i2c_peripheral_enable(PLL_I2C);
}

static void target_lcd_init(void)
{
    // Initialize the compressed font
    compressed_font_init();

    // Initialize the LCD GPIO and SPI
    target_lcd_io_init();
    target_lcd_spi_init();

    // Initialize and clear the LCD
    ST7735_Init();
    ST7735_FillScreen(COLOR_BG);
    ST7735_EnableDisplay(true);
}

static bool target_pll_primary_out_init(void)
{
    si5351_Init(0, SI5351_CRYSTAL_LOAD_6PF, false);

    // Init PLL A (VCO = 10M * 88 = 880M)
    si5351PLLConfig_t pll_config = { 0 };
    pll_config.mult  = 88;
    pll_config.num   = 0;
    pll_config.denom = 1;
    si5351_SetupPLL(SI5351_PLL_A, &pll_config);

    // CLK0: 880M / 110 = 8M
    si5351OutputConfig_t out_config = { 0 };
    out_config.allowIntegerMode = 1;
    out_config.div = 110;
    out_config.num = 0;
    out_config.denom = 1;
    out_config.rdiv  = SI5351_R_DIV_1;
    if (si5351_SetupChannel(0, SI5351_PLL_A, SI5351_DRIVE_STRENGTH_8MA, &out_config, 0) != 0) {
        return false;
    }

    si5351_ResetPLL(SI5351_PLL_A);
    return true;
}

static void target_pll_init(void)
{
    // Enable OCXO
    gpio_set(OCXO_EN_GPIO_PORT, OCXO_EN_PIN);
    gpio_set_mode(OCXO_EN_GPIO_PORT, GPIO_MODE_OUTPUT_2_MHZ, GPIO_CNF_OUTPUT_PUSHPULL, OCXO_EN_PIN);

    // Wait for OCXO startup
    systick_delay(500);

    // Initialize I2C
    target_pll_i2c_init();

    // Init SI5351 PLL
    bootlog_add("Init PLL...", BOOTLOG_MSG_TYPE_INFO);
    if (!target_pll_primary_out_init()) {
        bootlog_add("PLL init failure!", BOOTLOG_MSG_TYPE_ERROR);

        // Turn off OCXO
        gpio_clear(OCXO_EN_GPIO_PORT, OCXO_EN_PIN);
        target_error_handler();
    }

    // Wait for PLL lock
    if (si5351_WaitPLLReady(SI5351_PLL_A, 2000)) {
        // Enable output
        si5351_EnableOutputs(1);
    }
    else {
        bootlog_add("PLL lock failure!", BOOTLOG_MSG_TYPE_ERROR);

        // Turn off OCXO
        gpio_clear(OCXO_EN_GPIO_PORT, OCXO_EN_PIN);
        target_error_handler();
    }

    // Switch to the normal operation mode
    bootlog_add("Done", BOOTLOG_MSG_TYPE_INFO);
    systick_delay(750);
}

static void target_clock_setup(void)
{
    // Enable HSE Bypass for external oscillator
    rcc_osc_bypass_enable(RCC_HSE);

    // Setup 72 MHz PLL clock from 8 MHz HSE input
    rcc_clock_setup_pll(&rcc_hse_configs[RCC_CLOCK_HSE8_72MHZ]);
}

static void target_get_flash_info_str(char *buf, size_t maxChars)
{
    if (buf == NULL || maxChars == 0) {
        return;
    }

    uint16_t flashKB = desig_get_flash_size();
    uint32_t pageKB  = target_get_flash_page_size() / 1024;

    char *p = buf;
    char *end = buf + maxChars - 1;

    // Write flash size in KB
    if (flashKB >= 1000 && p < end) { *p++ = '0' + (flashKB / 1000) % 10; }
    if (flashKB >= 100 && p < end)  { *p++ = '0' + (flashKB / 100) % 10; }
    if (flashKB >= 10 && p < end)   { *p++ = '0' + (flashKB / 10) % 10; }
    if (p < end) { *p++ = '0' + (flashKB % 10); }

    // Write "KB FLASH, "
    const char mid[] = "KB FLASH, ";
    for (uint8_t i = 0; mid[i] && p < end; i++) {
        *p++ = mid[i];
    }

    // Write page size in KB
    if (p < end) { *p++ = '0' + (pageKB % 10); }

    // Write "KB PAGE"
    const char tail[] = "KB PAGE";
    for (uint8_t i = 0; tail[i] && p < end; i++) {
        *p++ = tail[i];
    }

    *p = '\0';
}

static uint32_t target_calculate_crc(uint32_t startAddr, uint32_t endAddr) {
    // Enable the CRC peripheral clock and reset the CRC module
    rcc_periph_clock_enable(RCC_CRC);
    crc_reset();

    // Calculate the CRC32 of the requested flash region
    uint32_t crc = crc_calculate_block((uint32_t*)startAddr, (endAddr - startAddr) / sizeof(uint32_t));

    // Disable the CRC peripheral clock and reset the CRC module
    crc_reset();
    rcc_periph_clock_disable(RCC_CRC);

    // Return the calculated CRC value
    return crc;
}

static bool target_section_metadata_is_empty(uint32_t metadataAddr)
{
    const volatile uint8_t* metadata = (const volatile uint8_t*)metadataAddr;
    for (uint32_t i = 0; i < SECTION_METADATA_SIZE; ++i) {
        if (metadata[i] != 0xFF) {
            return false;
        }
    }
    return true;
}

bool target_read_sections(void) {
    const char expectedHwid[HARDWARE_ID_SIZE] __attribute__((nonstring)) = BOARD_HWID;

    g_bootloaderCrcError = false;
    g_allSectionsValid = true;

    for (uint32_t i = 0; i < G_SECTIONS_COUNT; ++i) {
        const section_ref_t* section = &g_sections[i];
        const bool hasMetadata = (section->flags & SECTION_FLAGS_METADATA) != 0;
        const bool isOptional = (section->flags & SECTION_FLAGS_OPTIONAL) != 0;
        SectionStatus status = SECTION_STATUS_VALID;

        // Get the section status based on the metadata and CRC checks
        if (hasMetadata) {
            if (section->size < SECTION_METADATA_SIZE) {
                // Normally, this should never happen since the section sizes are defined in g_sections, but we check just in case
                status = SECTION_STATUS_EMPTY;
            } else {
                // Check the section metadata is not empty
                const uint32_t metadataAddr = section->base_addr + section->size - SECTION_METADATA_SIZE;
                if (target_section_metadata_is_empty(metadataAddr)) {
                    status = SECTION_STATUS_EMPTY;
                } else {
                    // Read the section metadata
                    const section_metadata_t* metadata = (const section_metadata_t*)metadataAddr;

                    // Check the hardware ID (not null-terminated!)
                    if (memcmp(metadata->hardware_id, expectedHwid, HARDWARE_ID_SIZE) != 0) {
                        status = SECTION_STATUS_INVALID_HWID;
                    } else {
                        // Check the application CRC
                        const uint32_t crcAddr = section->base_addr + section->size - SECTION_CRC_SIZE;
                        const uint32_t expectedCrc = *(const volatile uint32_t*)crcAddr;
                        if (target_calculate_crc(section->base_addr, crcAddr) != expectedCrc) {
                            status = SECTION_STATUS_CRC_ERROR;
                        }
                    }
                }
            }
        }

        // Store the section status and update the overall validity
        g_sectionStatuses[i] = status;
        const bool sectionValid = (status == SECTION_STATUS_VALID) ||
                                  ((status == SECTION_STATUS_EMPTY) && isOptional);
        if (!sectionValid) {
            g_allSectionsValid = false;

            // If the bootloader or bootloader data section is invalid, set the bootloader CRC error flag
            if (section->type == SECTION_TYPE_BOOTLOADER ||
                section->type == SECTION_TYPE_BOOTLOADER_DATA) {
                g_bootloaderCrcError = true;
            }
        }
    }

    return g_allSectionsValid;
}

static const char* target_section_name(section_type_t type)
{
    switch (type) {
        case SECTION_TYPE_BOOTLOADER:      return "BOOTLDR:";
        case SECTION_TYPE_BOOTLOADER_DATA: return "BOOTDAT:";
        case SECTION_TYPE_APPLICATION:     return "APP:";
        case SECTION_TYPE_PLUGIN_MODULE:   return "PLUGIN:";
        case SECTION_TYPE_EEPROM:          return "EEPROM:";
        default:                           return "*UNKN*:";
    }
}

static void target_log_section_statuses(void)
{
    for (uint32_t i = 0; i < G_SECTIONS_COUNT; ++i) {
        const section_ref_t* section = &g_sections[i];
        const SectionStatus status = g_sectionStatuses[i];

        const uint32_t metadataAddr = section->base_addr + section->size - SECTION_METADATA_SIZE;
        const section_metadata_t* metadata = (const section_metadata_t*)metadataAddr;

        const char* name = target_section_name(section->type);
        const char* statusMsg = NULL;

        char version[SECTION_VERSION_SIZE + 1] = { 0 };
        char details[MAX_MSG_LENGTH] = { 0 };
        BootlogMsgType messageType = BOOTLOG_MSG_TYPE_ERROR;

        // Get the section status message based on the status
        switch (status) {
            case SECTION_STATUS_VALID:
                if (section->flags & SECTION_FLAGS_METADATA) {
                    memcpy(version, metadata->version, SECTION_VERSION_SIZE);
                    statusMsg = version;
                    messageType = BOOTLOG_MSG_TYPE_HIGHLIGHTED;
                } else {
                    statusMsg = "OK";
                    messageType = BOOTLOG_MSG_TYPE_INFO;
                }
                break;

            case SECTION_STATUS_EMPTY:
                if (section->flags & SECTION_FLAGS_OPTIONAL) {
                    statusMsg = "EMPTY";
                    messageType = BOOTLOG_MSG_TYPE_INFO;
                }
                else {
                    statusMsg = "MISSING";
                }
                break;

            case SECTION_STATUS_INVALID_HWID:
                statusMsg = "HWID MISMATCH";

                // Copy the section hardware ID to the details
                {
                    // Use memcpy instead of strncpy to save a few bytes of flash
                    char sectionHwId[HARDWARE_ID_SIZE + 1] = { 0 };
                    memcpy(sectionHwId, metadata->hardware_id, HARDWARE_ID_SIZE);
                    size_t sectionHwIdLen = strlen(sectionHwId);

                    if (sectionHwIdLen > 0) {
                        size_t offset = 0;
                        if (sectionHwIdLen < MAX_MSG_LENGTH) {
                            offset = MAX_MSG_LENGTH - sectionHwIdLen - 1;
                        } else {
                            sectionHwIdLen = MAX_MSG_LENGTH - 1;
                        }

                        // Right-align the hardware ID
                        memset(details, (int)' ', MAX_MSG_LENGTH - 1);
                        memcpy(details + offset, sectionHwId, sectionHwIdLen);
                    }
                }

                break;

            case SECTION_STATUS_CRC_ERROR:
                statusMsg = "CRC ERR";
                break;

            default:
                statusMsg = "*UNKN*";
                break;
        }

        // Format the message with the section name and statusMsg
        if (statusMsg != NULL) {
            char message[MAX_MSG_LENGTH] = { 0 };

            size_t nameLen = strlen(name);
            size_t statusMsgLen = strlen(statusMsg);

            // Ensure the name length does not exceed the maximum message length
            if (nameLen >= MAX_MSG_LENGTH) {
                nameLen = MAX_MSG_LENGTH - 1;
            }

            // If the combined length exceeds the maximum, truncate the statusMsg
            if (statusMsgLen >= MAX_MSG_LENGTH - nameLen) {
                statusMsgLen = MAX_MSG_LENGTH - nameLen - 1;
            }

            // Copy name and statusMsg into the message buffer
            memset(message, (int)' ', MAX_MSG_LENGTH - 1);
            memcpy(message, name, nameLen);
            memcpy(message + MAX_MSG_LENGTH - statusMsgLen - 1, statusMsg, statusMsgLen);

            bootlog_add(message, messageType);

            // Log additional details
            if (details[0] != '\0') {
                bootlog_add(details, messageType);
            }
        }
    }
}

void target_init(void)
{
    // Init systick for 8MHz HSI and 8MHz SYSCLK
    systick_init(8000000);

    // Enable GPIO
    target_gpio_enable();

    // Init LCD
    target_lcd_init();

    // Log bootloader info
    bootlog_add("BOOT MODE", BOOTLOG_MSG_TYPE_HIGHLIGHTED);
    bootlog_add("Ver. " UF2_INFO_VERSION "-" UF2_VERSION, BOOTLOG_MSG_TYPE_INFO);
    bootlog_add("HW ID: " BOARD_HWID, BOOTLOG_MSG_TYPE_INFO);

    // Show error and stop if bootloader or bootloader data section is invalid
    if (g_bootloaderCrcError) {
        bootlog_add("Bootloader CRC error!", BOOTLOG_MSG_TYPE_ERROR);
        target_error_handler();
    }

    // Log flash info
    char flashInfo[23] = { '\0' };
    target_get_flash_info_str(flashInfo, sizeof(flashInfo) / sizeof(flashInfo[0]));
    bootlog_add(flashInfo, BOOTLOG_MSG_TYPE_INFO);

    // Delay to allow the user to read the messages
    systick_delay(1000);
    // Show section statuses last so all of them remain visible on the boot screen
    target_log_section_statuses();

    // Wait for contact bounce to settle before turning the OCXO on and also to allow the user to read the messages
    systick_delay(1000);
    // Setup OCXO clock
    target_pll_init();
    target_clock_setup();

    // Reconfigure systick for 72MHz SYSCLK
    systick_init(72000000);

    // Draw flash map
    flashmap_init();
}

const usbd_driver* target_usb_init(void) {
    rcc_periph_reset_pulse(RST_USB);

    const uint8_t mode = GPIO_MODE_OUTPUT_2_MHZ;
    const uint8_t conf = (USB_PULLUP_OPEN_DRAIN ? GPIO_CNF_OUTPUT_OPENDRAIN
                                                : GPIO_CNF_OUTPUT_PUSHPULL);
    gpio_set_mode(USB_PULLUP_GPIO_PORT, mode, conf, USB_PULLUP_GPIO_PIN);

    return &st_usbfs_v1_usb_driver;
}

void target_usb_pullup_enable(bool enable) {
    if ((USB_PULLUP_ACTIVE_HIGH != 0) == enable) {
        gpio_set(USB_PULLUP_GPIO_PORT, USB_PULLUP_GPIO_PIN);
    }
    else {
        gpio_clear(USB_PULLUP_GPIO_PORT, USB_PULLUP_GPIO_PIN);
    }
}

void target_get_serial_number(char* dest, size_t dest_len) {
    if (dest_len == 0) {
        return;
    }

    uint32_t uid[3] = { 0 };
    desig_get_unique_id(uid);

    --dest_len;
    if (dest_len > sizeof(uid) * 2) {
        dest_len = sizeof(uid) * 2;
    }

    uint8_t* uid_bytes = (uint8_t*)uid;

    for (uint32_t i = 0; i < dest_len; ++i) {
        uint8_t b = uid_bytes[i >> 1];
        uint8_t nibble = (i & 1) ? (b & 0x0F) : (b >> 4);

        dest[i] = nibble + (nibble < 10 ? '0' : 'A' - 10);
    }

    dest[dest_len] = '\0';
}

void target_relocate_vector_table(void) {
    SCB_VTOR = (FLASH_BASE + BOOTLOADER_SIZE + BOOTLOADER_DATA_SIZE) & 0xFFFF;
}

void target_flash_unlock(void) {
    flash_unlock();
}

void target_flash_lock(void) {
    flash_lock();
}

static uint16_t* get_flash_end(void) {
    return (uint16_t*)(FLASH_BASE + TOTAL_FLASH_SIZE);
}

static inline uint16_t* get_flash_page_address(uint16_t* dest) {
    uint32_t pageSize = target_get_flash_page_size();
    return (uint16_t*)(((uint32_t)dest / pageSize) * pageSize);
}

uint32_t target_get_flash_page_size(void) {
    return (desig_get_flash_size() > 128) ? TARGET_FLASH_PAGE_SIZE_2K : TARGET_FLASH_PAGE_SIZE_1K;
}

bool target_flash_program_array(uint16_t* dest, const uint16_t* data, size_t half_word_count) {
    bool verified = true;

    uint32_t write_start = (uint32_t)dest;

    /* Remember the bounds of erased data in the current page */
    static uint16_t* erase_start = NULL;
    static uint16_t* erase_end   = NULL;

    const uint16_t* flash_end = get_flash_end();
    while (half_word_count > 0) {
        /* Avoid writing past the end of flash */
        if (dest >= flash_end) {
            verified = false;
            break;
        }

        if (dest >= erase_end || dest < erase_start) {
            erase_start = get_flash_page_address(dest);
            erase_end = erase_start + (target_get_flash_page_size())/sizeof(uint16_t);
            flashmap_draw_cell_erased((uint32_t)erase_start - FLASH_BASE);
            flash_erase_page((uint32_t)erase_start);
        }
        flash_program_half_word((uint32_t)dest, *data);
        erase_start = dest + 1;
        if (*(volatile uint16_t*)dest != *data) {
            verified = false;
            break;
        }
        dest++;
        data++;
        half_word_count--;
    }

    flashmap_draw_cell_written(write_start - FLASH_BASE, verified);

    return verified;
}

void target_on_fw_update_completed(void)
{
    bootlog_add("Firmware updated", BOOTLOG_MSG_TYPE_HIGHLIGHTED);
    bootlog_add("Restarting...", BOOTLOG_MSG_TYPE_INFO);

    // Disable USB pullup to disconnect
    target_usb_pullup_enable(false);

    // Reset the device
    systick_delay(3500);
    scb_reset_system();
    while (1) {}
}
