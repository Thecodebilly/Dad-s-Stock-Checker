// Minimal TFT_eSPI setup for ESP32 + ILI9341 display
// Using standard VSPI pins (most common for generic ESP32 + ILI9341 modules)

#define USER_SETUP_ID 991

#define ILI9341_DRIVER

// Standard VSPI pins for ESP32
#define TFT_MISO 19
#define TFT_MOSI 23
#define TFT_SCLK 18
#define TFT_CS   5
#define TFT_DC   2
#define TFT_RST  4

#define TOUCH_CS 21

#define TFT_BL   22  // Backlight — try 22, 21, or -1 if your board differs
#define TFT_BACKLIGHT_ON HIGH

#define LOAD_GLCD
#define LOAD_FONT2
#define LOAD_FONT4
#define LOAD_FONT6
#define LOAD_FONT7
#define LOAD_FONT8
#define LOAD_GFXFF

#define SMOOTH_FONT

#define SPI_FREQUENCY  40000000
#define SPI_READ_FREQUENCY 20000000
