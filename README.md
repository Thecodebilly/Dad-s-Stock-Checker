# ESP32 Cheap Yellow Display – Surf Forecast

Rebuilt from scratch for the ESP32 “Cheap Yellow Display” (2.8″ ILI9341). It pulls a surf forecast for a location you specify and renders wave height, period, and direction on the TFT with a simple smiley indicator.

## Hardware
- Board: ESP32 “Cheap Yellow Display” (ILI9341 TFT, commonly labeled ESP32-2432S028)
- Display: 320×240 ILI9341 (SPI)
- Touch: XPT2046 (not used in this sketch)

## Features
- Looks up a user-provided location and fetches a marine forecast every 30 minutes.
- Shows wave height, wave period, and wave direction.
- Smiley when surf is 1.0m+ and frowny when smaller.

## Setup
1. Install [PlatformIO](https://platformio.org/).
2. Clone this repo and open it in PlatformIO.
3. Edit `src/main.cpp`:
   - Set `WIFI_SSID` and `WIFI_PASS`.
   - Change `SURF_LOCATION` to the spot you want.
   - (Optional) Enter Wi-Fi credentials over the Serial Monitor at boot to override the defaults.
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
- Requires internet access for Open-Meteo (geocoding + marine forecast).
- The sketch uses HTTPS via `HTTPClient`; ensure your firmware is recent enough for TLS.
- Touch controller is unused; you can extend the app with buttons if desired.
