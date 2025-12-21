# Dad's Stock Checker

Python/MicroPython script to display Procter & Gamble (PG) stock data on an ESP32 with a 320×480 ST7789 screen. It also supports a console-only mode so you can test without hardware.

## How it works

- Fetches PG quotes from Yahoo Finance every five minutes.
- Calculates the day change and percent change.
- Shows a happy face when the stock is up and a sad face when it is down.
- Falls back to console output if the display driver is unavailable.

## Wiring and setup (ESP32 + ST7789)

The defaults in `main.py` expect the following pins (adjust them if your wiring differs):

| Signal | ESP32 Pin |
| ------ | --------- |
| SCK    | 14        |
| MOSI   | 13        |
| CS     | 5         |
| DC     | 2         |
| RESET  | 15        |

1. Flash MicroPython to your ESP32.
2. Copy `main.py` (and the VGA fonts if your firmware does not bundle them) to the board.
3. From the REPL, run `import main; main.run_loop()` to start continuous updates. Use `main.run_loop(iterations=1)` to fetch once for testing.

> The script tries to import `vga1_16x32` and `vga1_16x16` fonts. If they are missing, only the console fallback will render.

## Desktop testing

You can run a single fetch on a laptop/desktop without the display:

```bash
python main.py
```

The output looks like:

```
PG: 161.12 USD (+0.45, +0.28%) ▲ -> happy
```

## Configuration

- To change the stock symbol, edit the `SYMBOL` constant in `main.py`.
- Adjust `REFRESH_SECONDS` for a different polling interval.
- Update the pin numbers in `TftDisplay` if your wiring does not match the defaults.

## Notes

- Network connectivity is required so the ESP32 can reach Yahoo Finance.
- The display rendering is minimal and text-based to keep the script small and easy to adapt.
