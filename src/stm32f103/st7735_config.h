#ifndef __ST7735_H_CONFIG__
#define __ST7735_H_CONFIG__

#include "config.h"
#include "systick_hal.h"
#include "spi.h"
#include "boot_data.h"

__attribute__((weak)) SPI_HandleTypeDef h_lcd_spi = { .instance = LCD_SPI };
#define ST7735_SPI_PORT                 h_lcd_spi

#define ST7735_RES_Pin       LCD_RES_PIN
#define ST7735_RES_GPIO_Port LCD_RES_GPIO_PORT
#define ST7735_CS_Pin        LCD_CS_PIN
#define ST7735_CS_GPIO_Port  LCD_CS_GPIO_PORT
#define ST7735_DC_Pin        LCD_DC_PIN
#define ST7735_DC_GPIO_Port  LCD_DC_GPIO_PORT

#define ST7735_INIT_CMDS     lcd_init_commands

// Total GRAM gate lines for hardware scrolling
#define ST7735_GRAM_HEIGHT  160

// 160x80 with ST7735S (no color inversion), rotate left
#define ST7735_XSTART 0
#define ST7735_YSTART 24
#define ST7735_WIDTH  160
#define ST7735_HEIGHT 80
#define ST7735_ROTATION (ST7735_MADCTL_MX | ST7735_MADCTL_MV | ST7735_MADCTL_BGR)

#endif // __ST7735_H_CONFIG__
