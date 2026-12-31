/* Linker script for STM32F103xB, 128K flash, 20K RAM. */

/* Validate section sizes */
ASSERT(
    (__BOOTLOADER_SIZE__ + __BOOTLOADER_DATA_SIZE__ + __APP_SIZE__ + __PLUGIN_MODULE_SIZE__ + __EEPROM_SIZE__) == __TOTAL_FLASH_SIZE__,
    "Error: Flash section sizes must sum to __TOTAL_FLASH_SIZE__"
);

/* Memory regions. */
MEMORY
{
    rom (rx)               : ORIGIN = 0x08000000, LENGTH = __BOOTLOADER_SIZE__ - __SECTION_METADATA_SIZE__
    rom_metadata (r)       : ORIGIN = 0x08000000 + (__BOOTLOADER_SIZE__ - __SECTION_METADATA_SIZE__), LENGTH = __SECTION_METADATA_SIZE__
    boot_data (rx)         : ORIGIN = 0x08000000 + __BOOTLOADER_SIZE__, LENGTH = __BOOTLOADER_DATA_SIZE__ - __SECTION_METADATA_SIZE__
    boot_data_metadata (r) : ORIGIN = 0x08000000 + (__BOOTLOADER_SIZE__ + __BOOTLOADER_DATA_SIZE__ - __SECTION_METADATA_SIZE__), LENGTH = __SECTION_METADATA_SIZE__
    ram (rwx)              : ORIGIN = 0x20000000, LENGTH = 20K
}

SECTIONS
{
    .rom_metadata :
    {
        . = ALIGN(4);
        KEEP(*(.rom_metadata))
        . = ALIGN(4);
    } > rom_metadata

    .rom_crc32 :
    {
        /* 4-byte placeholder for CRC32, patched by post-build script */
        LONG(0x00000000);
    } > rom_metadata

    ASSERT(SIZEOF(.rom_metadata) + SIZEOF(.rom_crc32) == __SECTION_METADATA_SIZE__,
           "Error: Invalid .rom_metadata size. Please verify that the metadata structure is defined and its size matches the allocated region.")

    .boot_data : ALIGN(4)
    {
        KEEP(*(.boot_data.header))
        KEEP(*(.boot_data))
        . = ALIGN(4);
    } > boot_data

    .boot_data_metadata :
    {
        . = ALIGN(4);
        KEEP(*(.boot_data_metadata))
        . = ALIGN(4);
    } > boot_data_metadata

    .boot_data_crc32 :
    {
        /* 4-byte placeholder for CRC32, patched by post-build script */
        LONG(0x00000000);
    } > boot_data_metadata

    ASSERT(SIZEOF(.boot_data_metadata) + SIZEOF(.boot_data_crc32) == __SECTION_METADATA_SIZE__,
           "Error: Invalid .boot_data_metadata size. Please verify that the metadata structure is defined and its size matches the allocated region.")
}

/* Include the common ld script. */
INCLUDE cortex-m-generic.ld
