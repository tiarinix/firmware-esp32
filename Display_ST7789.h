#pragma once
#include <Arduino.h>
#include <SPI.h>
#include <Arduino_GFX_Library.h>

#define LCD_WIDTH   172 //LCD width
#define LCD_HEIGHT  320 //LCD height

#define BOARD_TYPE_NO_TOUCH 1
#define BOARD_TYPE_TOUCH 2
#define BOARD_TYPE BOARD_TYPE_TOUCH 

#define SPIFreq                        80000000
#if BOARD_TYPE == BOARD_TYPE_TOUCH && defined(ARDUINO_ESP32C6_DEV)

#define EXAMPLE_PIN_NUM_MISO           3
#define EXAMPLE_PIN_NUM_MOSI           2
#define EXAMPLE_PIN_NUM_SCLK           1
#define EXAMPLE_PIN_NUM_LCD_CS         14
#define EXAMPLE_PIN_NUM_LCD_DC         15
#define EXAMPLE_PIN_NUM_LCD_RST        22
#define EXAMPLE_PIN_NUM_BK_LIGHT       23

#elif BOARD_TYPE == BOARD_TYPE_TOUCH && defined(ARDUINO_ESP32C3_DEV)

#define EXAMPLE_PIN_NUM_MISO           3
#define EXAMPLE_PIN_NUM_MOSI           2
#define EXAMPLE_PIN_NUM_SCLK           1
#define EXAMPLE_PIN_NUM_LCD_CS         14
#define EXAMPLE_PIN_NUM_LCD_DC         15
#define EXAMPLE_PIN_NUM_LCD_RST        22
#define EXAMPLE_PIN_NUM_BK_LIGHT       23

#else

#define EXAMPLE_PIN_NUM_MISO           5
#define EXAMPLE_PIN_NUM_MOSI           6
#define EXAMPLE_PIN_NUM_SCLK           7
#define EXAMPLE_PIN_NUM_LCD_CS         14
#define EXAMPLE_PIN_NUM_LCD_DC         15
#define EXAMPLE_PIN_NUM_LCD_RST        21
#define EXAMPLE_PIN_NUM_BK_LIGHT       22

#endif

#define Frequency       1000     
#define Resolution      10       

#define VERTICAL   0
#define HORIZONTAL 1

#define Offset_X 34
#define Offset_Y 0


// Arduino_GFX global display object
extern Arduino_GFX *gfx;

void LCD_Init(void);
void LCD_SetCursor(uint16_t Xstart, uint16_t Ystart, uint16_t Xend, uint16_t Yend);
void LCD_addWindow(uint16_t Xstart, uint16_t Ystart, uint16_t Xend, uint16_t Yend, uint16_t* color);
void showColorBars(void);

void Backlight_Init(void);
void Set_Backlight(uint8_t Light);
