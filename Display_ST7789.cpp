#include "Display_ST7789.h"

// ────────────────────────────────────────────────────────────────────────────────
// Arduino_GFX Global Display Object
// ────────────────────────────────────────────────────────────────────────────────
Arduino_DataBus *bus = nullptr;
Arduino_GFX *gfx = nullptr;


// ────────────────────────────────────────────────────────────────────────────────
// BACKLIGHT — PWM on GPIO 23 (ESP32-C6)
// ────────────────────────────────────────────────────────────────────────────────
void Backlight_Init(void)
{
  // PWM: 1000Hz, 10-bit resolution (0-1023), channel on GPIO23
  ledcAttach(EXAMPLE_PIN_NUM_BK_LIGHT, 1000, 10);
  // Boot brightness: ~100% (1024/1024)
  ledcWrite(EXAMPLE_PIN_NUM_BK_LIGHT, 1024);
  Serial.println("[BL] Backlight initialised at 100%");
}

void Set_Backlight(uint8_t Light)
{
  if (Light > 100 || Light < 0) {
    Serial.println("[BL] ERROR: Light level must be 0-100%");
    return;
  }
  // Convert 0-100% to 0-1023
  uint16_t pwm_val = (Light * 1023) / 100;
  ledcWrite(EXAMPLE_PIN_NUM_BK_LIGHT, pwm_val);
  Serial.printf("[BL] Brightness set to %d%% (PWM=%d)\n", Light, pwm_val);
} 


// ────────────────────────────────────────────────────────────────────────────────
// LCD INITIALIZATION — Arduino_GFX
// ────────────────────────────────────────────────────────────────────────────────
void LCD_Init(void)
{
  Serial.println("[LCD] Initialising ST7789 via Arduino_GFX...");

  // ── SPI Bus — HWSPI with CS control
  // Parameters: DC pin, CS pin, SCK pin, MOSI pin
  bus = new Arduino_HWSPI(
    EXAMPLE_PIN_NUM_LCD_DC,   // DC   = GPIO 15
    EXAMPLE_PIN_NUM_LCD_CS,   // CS   = GPIO 14
    EXAMPLE_PIN_NUM_SCLK,     // SCK  = GPIO 1
    EXAMPLE_PIN_NUM_MOSI      // MOSI = GPIO 2
  );
  Serial.printf("  SPI Bus: DC=%d CS=%d SCK=%d MOSI=%d\n",
                EXAMPLE_PIN_NUM_LCD_DC, EXAMPLE_PIN_NUM_LCD_CS,
                EXAMPLE_PIN_NUM_SCLK, EXAMPLE_PIN_NUM_MOSI);

  // ── Display Driver — ST7789
  // Parameters: bus, RST pin, rotation, IPS mode, width, height, offset_x, offset_y, offset_x2, offset_y2
  gfx = new Arduino_ST7789(
    bus,
    EXAMPLE_PIN_NUM_LCD_RST,                // RST = GPIO 22
    4,                                      // rotation: 4 = 270°
    false,                                  // IPS: false
    LCD_WIDTH,                              // width = 172
    LCD_HEIGHT,                             // height = 320
    Offset_X,                               // offset_x = 34
    Offset_Y,                               // offset_y = 0
    Offset_X,                               // offset_x2 = 34 (for centering)
    Offset_Y                                // offset_y2 = 0
  );

  Serial.printf("  Display: ST7789 %dx%d with offsets (%d, %d)\n",
                LCD_WIDTH, LCD_HEIGHT, Offset_X, Offset_Y);

  // ── Begin — Initialises SPI and display controller
  if (!gfx->begin(80000000)) {  // 80 MHz SPI clock
    Serial.println("  ERROR: gfx->begin() failed!");
    return;
  }
  Serial.println("  gfx->begin() OK");

  // ── Set color format and fill screen
  gfx->fillScreen(BLACK);  // Fill with black, color depth already configured in constructor
  
  // ── Mirror horizontally (X-axis flip) to correct display orientation
  // gfx->mirror(true, false);  // true=flip horizontally, false=no vertical flip

  // ── Backlight
  Backlight_Init();

  Serial.println("[LCD] Initialisation complete ✓");
}

// ────────────────────────────────────────────────────────────────────────────────
// STUB FUNCTIONS — Maintained for API compatibility, but Arduino_GFX handles it
// ────────────────────────────────────────────────────────────────────────────────
void LCD_SetCursor(uint16_t Xstart, uint16_t Ystart, uint16_t Xend, uint16_t Yend)
{
  // Arduino_GFX handles cursor positioning internally in the draw functions
  // This is kept for API compatibility only — not called by LVGL_Driver
  (void)Xstart;
  (void)Ystart;
  (void)Xend;
  (void)Yend;
}

void LCD_addWindow(uint16_t Xstart, uint16_t Ystart, uint16_t Xend, uint16_t Yend, uint16_t *color)
{
  // Arduino_GFX handles window drawing internally in the display flush callback
  // This is kept for API compatibility only — not called by LVGL_Driver with Arduino_GFX
  (void)Xstart;
  (void)Ystart;
  (void)Xend;
  (void)Yend;
  (void)color;
}






// ────────────────────────────────────────────────────────────────────────────────
// COLOR DEFINITIONS for color bar testing
// ────────────────────────────────────────────────────────────────────────────────
// Standard RGB565 values (16-bit big-endian, R=5bits, G=6bits, B=5bits)
#define COLOR_BLACK    0x0000
#define COLOR_RED      0xF800
#define COLOR_GREEN    0x07E0
#define COLOR_BLUE     0x001F
#define COLOR_CYAN     0x07FF
#define COLOR_MAGENTA  0xF81F
#define COLOR_YELLOW   0xFFE0
#define COLOR_WHITE    0xFFFF

void drawColorBar(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color)
{
  // Simple bar drawing via Arduino_GFX
  if (gfx) gfx->fillRect(x, y, w, h, color);
}

void showColorBars(void)
{
  // Display 6 color bars for 10 seconds on startup for calibration
  if (!gfx) {
    Serial.println("[TEST] ERROR: Display not initialised!");
    return;
  }

  Serial.println("[TEST] Displaying color bars for 10 seconds...");

  const uint16_t bar_height = LCD_HEIGHT / 6;
  const uint16_t bar_width = LCD_WIDTH;
  const uint16_t base_y = 0;

  // RGB565 colors
  struct { uint16_t color; const char *name; } bars[] = {
    {COLOR_RED,    "RED"},
    {COLOR_GREEN,  "GREEN"},
    {COLOR_BLUE,   "BLUE"},
    {COLOR_WHITE,  "WHITE"},
    {COLOR_BLACK,  "BLACK"},
    {COLOR_YELLOW, "YELLOW"},
  };

  // Fill screen with bars
  for (int i = 0; i < 6; i++) {
    uint16_t y = base_y + i * bar_height;
    drawColorBar(0, y, bar_width, bar_height, bars[i].color);
  }

  Serial.println("[TEST] Color bar pattern:");
  for (int i = 0; i < 6; i++)
    Serial.printf("  Bar %d: %s (0x%04X)\n", i + 1, bars[i].name, bars[i].color);

  // Keep displayed for 10 seconds
  uint32_t start_time = millis();
  while (millis() - start_time < 10000) {
    delay(100);  // Avoid busy-loop
  }

  // Clear screen
  gfx->fillScreen(COLOR_BLACK);
  Serial.println("[TEST] Color bar test complete");
}
