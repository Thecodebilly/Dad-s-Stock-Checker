# ESP32 Cheap Yellow Display – Stock Ticker

Rebuilt from scratch for the ESP32 “Cheap Yellow Display” (2.8″ ILI9341). It pulls a stock price from Yahoo Finance and renders the price/change on the TFT with a simple happy/sad indicator.

## Hardware
- Board: ESP32 “Cheap Yellow Display” (ILI9341 TFT, commonly labeled ESP32-2432S028)
- Display: 320×240 ILI9341 (SPI)
- Touch: XPT2046 (not used in this sketch)

## Features
- Fetches a stock quote (default: `PG`) from Yahoo Finance every 5 minutes.
- Shows price, currency, day change, and percent change.
- Smiley when the stock is up, frowny when down.

## Setup
1. Install [PlatformIO](https://platformio.org/).
2. Clone this repo and open it in PlatformIO.
3. Edit `src/main.cpp`:
   - Set `WIFI_SSID` and `WIFI_PASS`.
   - Change `STOCK_SYMBOL` if you want a different ticker.
4. Build and flash:
   ```bash
   pio run -t upload
   pio device monitor
   ```

### Arduino IDE alternative
If you prefer Arduino IDE:
1. Install ESP32 board support via Boards Manager.
2. Install libraries: **TFT_eSPI** and **ArduinoJson**.
3. Copy `lib/TFT_eSPI/User_Setup.h` over the library’s `User_Setup.h` (or create a custom setup and select it in `User_Setup_Select.h`).
4. Open `src/main.cpp`, set Wi-Fi credentials, select **ESP32 Dev Module**, and upload at 115200 baud.

## Wiring (matches the bundled `User_Setup.h`)
| Signal | ESP32 Pin |
| ------ | --------- |
| TFT_MISO | 12 |
| TFT_MOSI | 13 |
| TFT_SCLK | 14 |
| TFT_CS | 15 |
| TFT_DC | 2 |
| TFT_RST | 4 |
| TOUCH_CS | 33 |
| TFT_BL | 21 |

## Notes
- Requires internet access for Yahoo Finance.
- The sketch uses HTTPS via `HTTPClient`; ensure your firmware is recent enough for TLS.
- Touch controller is unused; you can extend the app with buttons if desired.
