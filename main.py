"""
Stock checker for the ESP32 + 320x480 ST7789 display.

The script fetches Procter & Gamble (PG) stock data from Yahoo Finance
and draws the current price, day change, and a simple happy/sad face
based on the movement. It is written to work on MicroPython (ESP32)
and also has a console fallback so you can test it on a laptop.
"""

import time
import json

SYMBOL = "PG"
REFRESH_SECONDS = 300  # five minutes between checks


class StockQuote:
    def __init__(self, symbol, price, change, percent, currency="USD"):
        self.symbol = symbol
        self.price = price
        self.change = change
        self.percent = percent
        self.currency = currency


def _get_requests_module():
    try:
        import urequests as requests  # type: ignore
    except ImportError:  # running on CPython
        import requests  # type: ignore
    return requests


def fetch_quote(symbol=SYMBOL):
    """Return a StockQuote for the latest regular-market price."""
    requests = _get_requests_module()
    url = f"https://query1.finance.yahoo.com/v8/finance/chart/{symbol}"
    params = {"interval": "2m", "range": "1d"}
    response = requests.get(url, params=params, timeout=10)

    try:
        payload = response.json()
    except AttributeError:  # MicroPython urequests returns bytes
        payload = json.loads(response.text)

    result = payload["chart"]["result"][0]
    meta = result["meta"]
    price = float(meta["regularMarketPrice"])
    prev_close = float(meta["previousClose"])
    change = price - prev_close
    percent = (change / prev_close * 100.0) if prev_close else 0.0
    currency = meta.get("currency", "USD")

    return StockQuote(symbol, price, change, percent, currency)


class ConsoleDisplay:
    """Fallback renderer for local testing."""

    def render(self, quote: StockQuote, happy: bool):
        direction = "▲" if happy else "▼"
        status = "happy" if happy else "sad"
        print(
            f"{quote.symbol}: {quote.price:.2f} {quote.currency} "
            f"({quote.change:+.2f}, {quote.percent:+.2f}%) {direction} -> {status}"
        )


class TftDisplay:
    """ST7789 320x480 display wrapper.

    If the st7789 or font modules cannot be imported, the display is treated
    as unavailable and render() will return False so the console fallback
    can be used instead.
    """

    def __init__(self):
        try:
            import st7789
            from machine import Pin, SPI
        except ImportError:
            self.available = False
            self.tft = None
            self.st7789 = None
            self.font_large = None
            self.font_small = None
            return

        self.st7789 = st7789
        self.tft = st7789.ST7789(
            SPI(1, baudrate=40000000, sck=Pin(14), mosi=Pin(13)),
            320,
            480,
            reset=Pin(15, Pin.OUT),
            cs=Pin(5, Pin.OUT),
            dc=Pin(2, Pin.OUT),
            rotation=1,
        )
        self.tft.init()
        self.font_large = self._import_font("vga1_16x32")
        self.font_small = self._import_font("vga1_16x16")
        self.available = True

    def _import_font(self, name):
        try:
            return __import__(name)
        except ImportError:
            return None

    def render(self, quote: StockQuote, happy: bool):
        if not self.available:
            return False

        tft = self.tft
        st7789 = self.st7789
        face_color = st7789.color565(0, 200, 80) if happy else st7789.color565(200, 40, 40)
        text_color = st7789.color565(255, 255, 255)
        background = st7789.color565(15, 15, 30)
        accent = st7789.color565(40, 120, 255)

        tft.fill(background)

        if self.font_large:
            tft.text(self.font_large, f"{quote.symbol}", 12, 12, accent, background)
            tft.text(
                self.font_large,
                f"{quote.price:,.2f} {quote.currency}",
                12,
                52,
                text_color,
                background,
            )
        if self.font_small:
            tft.text(
                self.font_small,
                f"Change: {quote.change:+.2f} ({quote.percent:+.2f}%)",
                12,
                104,
                face_color,
                background,
            )
            mood = "Happy" if happy else "Sad"
            tft.text(self.font_small, f"Mood: {mood}", 12, 136, face_color, background)
            tft.text(self.font_small, "Source: Yahoo Finance", 12, 440, accent, background)

        # Face made of text so we avoid extra drawing primitives.
        if self.font_large:
            face = ":)" if happy else ":("
            tft.text(self.font_large, face, 240, 240, face_color, background)

        return True


def run_loop(refresh_seconds=REFRESH_SECONDS, iterations=None):
    display = TftDisplay()
    console = ConsoleDisplay()

    count = 0
    while True:
        try:
            quote = fetch_quote()
        except Exception as exc:  # network or parsing failure
            print(f"Failed to fetch quote: {exc}")
            quote = None

        happy = False
        if quote:
            happy = quote.change >= 0
            if not display.render(quote, happy):
                console.render(quote, happy)
        else:
            print("No quote available; will retry.")

        count += 1
        if iterations is not None and count >= iterations:
            break

        time.sleep(refresh_seconds)


if __name__ == "__main__":
    # For desktop testing we run a single iteration to avoid an infinite loop.
    run_loop(iterations=1)
