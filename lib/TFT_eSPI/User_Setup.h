// Minimal TFT_eSPI setup for the ESP32 "Cheap Yellow Display" (2.8" ILI9341)
// Pins are based on common CYD boards. Adjust if your board differs.

#define USER_SETUP_ID 991

#define ILI9341_DRIVER

#define TFT_MISO 12
#define TFT_MOSI 13
#define TFT_SCLK 14
#define TFT_CS   15
#define TFT_DC   2
#define TFT_RST  4

#define TOUCH_CS 33

#define TFT_BL   21  // Backlight (uses transistor on many CYD boards)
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
