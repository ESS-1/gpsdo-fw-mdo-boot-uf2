#include "section_metadata_defs.h"

__attribute__((section(".rom_metadata"), used)) const section_metadata_t g_rom_metadata = {
    .hardware_id = BOARD_HWID,
    .version     = UF2_INFO_VERSION,
};

__attribute__((section(".boot_data_metadata"), used)) const section_metadata_t g_boot_data_metadata = {
    .hardware_id = BOARD_HWID,
    .version     = UF2_INFO_VERSION,
};
