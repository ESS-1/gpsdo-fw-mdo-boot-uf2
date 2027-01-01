// Copyright (c) 2026, Eugene Shelkovin

#include <stdint.h>
#include "flashmap.h"
#include "st7735.h"
#include "st7735_config.h"
#include "compressed_font.h"
#include "colors.h"
#include "config.h"
#include "uf2cfg.h"
#include "target.h"
#include "bootlog.h"

#define GRID_ROWS         4
#define GRID_COLUMNS      32
#define GRID_CELL_SIZE    3
#define GRID_WIDTH        (GRID_COLUMNS*GRID_CELL_SIZE + (GRID_COLUMNS+1))
#define GRID_HEIGHT       (GRID_ROWS   *GRID_CELL_SIZE + (GRID_ROWS   +1))
#define GRID_X            (ST7735_WIDTH -GRID_WIDTH)
#define GRID_Y            (ST7735_HEIGHT-GRID_HEIGHT)

#define BYTES_PER_CELL    (TOTAL_FLASH_SIZE / (GRID_ROWS * GRID_COLUMNS))


static void flashmap_draw_cell(int cell, uint16_t color)
{
    uint16_t row = cell / GRID_COLUMNS;
    uint16_t col = cell % GRID_COLUMNS;
    uint16_t x = GRID_X + 1 + col * (GRID_CELL_SIZE + 1);
    uint16_t y = GRID_Y + 1 + row * (GRID_CELL_SIZE + 1);
    ST7735_FillRectangle(x, y, GRID_CELL_SIZE, GRID_CELL_SIZE, color);
}

void flashmap_init(void)
{
    // Draw legend
    ST7735_WriteString(0,       GRID_Y,     "BL", CompressedFont_7x10, COLOR_FLASHMAP_BLOCK_BL,  COLOR_BG);
    ST7735_WriteString(2*7 + 3, GRID_Y,     "AP", CompressedFont_7x10, COLOR_FLASHMAP_BLOCK_APP, COLOR_BG);
    ST7735_WriteString(0,       GRID_Y + 9, "PL", CompressedFont_7x10, COLOR_FLASHMAP_BLOCK_PLG, COLOR_BG);
    ST7735_WriteString(2*7 + 3, GRID_Y + 9, "EE", CompressedFont_7x10, COLOR_FLASHMAP_BLOCK_EE,  COLOR_BG);

    // Draw horizontal gridlines
    int y = GRID_Y;
    for (int r = 0; r <= GRID_ROWS; ++r) {
        ST7735_FillRectangle(GRID_X, y, GRID_WIDTH, 1, COLOR_FLASHMAP_FRAME);
        y += (GRID_CELL_SIZE + 1);
    }

    // Draw vertical gridlines
    int x = GRID_X;
    for (int c = 0; c <= GRID_COLUMNS; ++c) {
        ST7735_FillRectangle(x, GRID_Y, 1, GRID_HEIGHT, COLOR_FLASHMAP_FRAME);
        x += (GRID_CELL_SIZE + 1);
    }

    // Draw cells
    for (uint32_t i = 0; i < GRID_ROWS * GRID_COLUMNS; ++i) {
        uint32_t flash_offset = i * BYTES_PER_CELL;

        uint16_t color;
        if (flash_offset < (BOOTLOADER_SIZE + BOOTLOADER_DATA_SIZE)) {
            color = COLOR_FLASHMAP_BLOCK_BL;
        } else if (flash_offset < (BOOTLOADER_SIZE + BOOTLOADER_DATA_SIZE + APP_SIZE)) {
            color = COLOR_FLASHMAP_BLOCK_APP;
        } else if (flash_offset < (BOOTLOADER_SIZE + BOOTLOADER_DATA_SIZE + APP_SIZE + PLUGIN_MODULE_SIZE)) {
            color = COLOR_FLASHMAP_BLOCK_PLG;
        } else {
            color = COLOR_FLASHMAP_BLOCK_EE;
        }

        flashmap_draw_cell(i, color);
    }
}

static void flashmap_draw_cell_changed(uint32_t flashOffset, uint16_t color)
{
    uint32_t blockSize = target_get_flash_page_size();
    uint32_t startCell = flashOffset / BYTES_PER_CELL;
    uint32_t endCell = (flashOffset +  blockSize - 1) / BYTES_PER_CELL;

    for (uint32_t cell = startCell; cell <= endCell; ++cell) {
        flashmap_draw_cell(cell, color);
    }
}

void flashmap_draw_cell_erased(uint32_t flashOffset)
{
    flashmap_draw_cell_changed(flashOffset, COLOR_FLASHMAP_ERASE);
}

void flashmap_draw_cell_written(uint32_t flashOffset, bool verified)
{
    flashmap_draw_cell_changed(flashOffset, verified ? COLOR_FLASHMAP_WRITTEN : COLOR_FLASHMAP_ERROR);
}
