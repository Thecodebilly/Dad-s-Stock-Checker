#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Arduino_GFX_Library.h>

// Utility to create 16-bit colors from RGB values
inline uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

// Palette tuned for a bright, dashboard-like look
static const uint16_t BG_TOP = rgb(12, 18, 34);
static const uint16_t BG_BOTTOM = rgb(26, 34, 54);
static const uint16_t CARD_BG = rgb(22, 30, 46);
static const uint16_t CARD_FRAME = rgb(50, 86, 160);
static const uint16_t ACCENT_UP = rgb(0, 200, 140);
static const uint16_t ACCENT_DOWN = rgb(230, 90, 70);
static const uint16_t SOFT_WHITE = rgb(230, 236, 245);
static const uint16_t SHADOW = rgb(0, 0, 0);

// ---------- User config ----------
const char *WIFI_SSID = "The neighbors wifi";
const char *WIFI_PASS = "Theneighborspassword";
const char *STOCK_SYMBOL = "PG"; // Procter & Gamble by default
// ----------------------------------

// ---------- Pin definitions for ESP32 + ILI9341 ----------
// ESP32-2432S028R (CYD 2.8") common pin configuration
#define TFT_CS    15
#define TFT_DC    2
#define TFT_RST   -1  // Use -1 if tied to ESP32 EN/reset
#define TFT_BL    27  // Backlight pin — try 21, 27, or -1
#define TFT_MOSI  13
#define TFT_MISO  12
#define TFT_SCLK  14
// ---------------------------------------------------------

static const uint32_t REFRESH_INTERVAL_MS = 300000; // 5 minutes
static const char *YAHOO_URL =
    "https://query1.finance.yahoo.com/v8/finance/chart/";

// Create display bus and GFX objects
// 3.5" 480x320 display - using ILI9488 driver (common for 3.5" CYD)
Arduino_DataBus *bus = new Arduino_ESP32SPI(TFT_DC, TFT_CS, TFT_SCLK, TFT_MOSI, TFT_MISO);
Arduino_GFX *gfx = new Arduino_ILI9488_18bit(bus, TFT_RST, 0 /* rotation */, false /* IPS */);

struct Quote {
  float price = 0.0f;
  float change = 0.0f;
  float percent = 0.0f;
  String currency = "USD";
  bool valid = false;
};

void logInfo(const String &message) {
  Serial.printf("[INFO  %10lu ms] %s\n", millis(), message.c_str());
}

void logError(const String &message) {
  Serial.printf("[ERROR %10lu ms] %s\n", millis(), message.c_str());
}

void showStatus(const String &line1, const String &line2 = "",
                uint16_t color = WHITE) {
  gfx->fillScreen(BLACK);
  gfx->setTextColor(color);
  gfx->setTextSize(3);
  gfx->setCursor(20, 40);
  gfx->println(line1);
  if (!line2.isEmpty()) {
    gfx->setCursor(20, 90);
    gfx->println(line2);
  }
}

void connectWifi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  showStatus("Connecting to Wi-Fi", WIFI_SSID, CYAN);
  logInfo("Connecting to Wi-Fi SSID: " + String(WIFI_SSID));
  uint8_t retries = 0;
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    ++retries;
    if (retries % 10 == 0) {
      logInfo("Still connecting... attempt " + String(retries));
      showStatus("Connecting...", "Attempt " + String(retries), CYAN);
    }
    if (retries >= 60) {
      logError("Wi-Fi connection failed after 60 attempts.");
      showStatus("Wi-Fi connection failed", "Check credentials", RED);
      return;
    }
  }
  logInfo("Wi-Fi connected. IP: " + WiFi.localIP().toString());
  showStatus("Wi-Fi connected", WiFi.localIP().toString(), GREEN);
}

Quote fetchQuote(const String &symbol) {
  Quote quote;
  if (WiFi.status() != WL_CONNECTED) {
    logError("Wi-Fi not connected.");
    return quote;
  }

  HTTPClient http;
  String url = YAHOO_URL + symbol + "?interval=2m&range=1d";
  logInfo("Requesting quote for " + symbol + " via " + url);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.addHeader("User-Agent", "DadStockChecker/1.0");
  http.addHeader("Accept-Encoding", "identity");
  http.begin(url);
  int code = http.GET();
  if (code != HTTP_CODE_OK) {
    logError("HTTP error code: " + String(code));
    http.end();
    return quote;
  }

  const size_t capacity = 16 * 1024;
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#endif
  DynamicJsonDocument doc(capacity);
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
  String payload = http.getString();
  http.end();
  if (payload.isEmpty()) {
    logError("Empty response payload.");
    return quote;
  }

  DeserializationError err = deserializeJson(doc, payload);
  if (err) {
    String preview = payload.substring(0, 120);
    logError("JSON parse failed: " + String(err.c_str()));
    logError("Response preview: " + preview);
    return quote;
  }

  JsonObject meta = doc["chart"]["result"][0]["meta"];
  float price = meta["regularMarketPrice"] | 0.0f;
  float prevClose = meta["previousClose"] | 0.0f;
  quote.price = price;
  quote.change = price - prevClose;
  if (prevClose != 0.0f) {
    quote.percent = (quote.change / prevClose) * 100.0f;
  }
  quote.currency = meta["currency"] | "USD";
  quote.valid = true;
  logInfo("Fetched price=" + String(quote.price, 2) + " change=" +
          String(quote.change, 2) + " (" + String(quote.percent, 2) +
          "%) " + quote.currency);
  return quote;
}

void drawBuddy(int16_t centerX, int16_t baseY, bool happy,
               uint16_t bodyColor, uint16_t accentColor, uint16_t panelColor,
               int16_t bobOffset) {
  int16_t y = baseY - bobOffset;
  int16_t bodyWidth = 90;
  int16_t bodyHeight = 120;

  // Clear drawing area
  gfx->fillRect(centerX - bodyWidth / 2 - 6, y - bodyHeight - 12,
                bodyWidth + 12, bodyHeight + 28, panelColor);

  // Drop shadow oval
  gfx->fillRoundRect(centerX - 40, baseY + 36, 80, 18, 9, SHADOW);

  // Body
  gfx->fillRoundRect(centerX - bodyWidth / 2, y - bodyHeight / 2,
                     bodyWidth, bodyHeight, 18, bodyColor);
  gfx->drawRoundRect(centerX - bodyWidth / 2, y - bodyHeight / 2,
                     bodyWidth, bodyHeight, 18, accentColor);

  // Head
  gfx->fillRoundRect(centerX - 42, y - bodyHeight / 2 - 30, 84, 60, 20, SOFT_WHITE);
  gfx->drawRoundRect(centerX - 42, y - bodyHeight / 2 - 30, 84, 60, 20, accentColor);

  // Eyes
  gfx->fillCircle(centerX - 16, y - bodyHeight / 2 - 10, 6, SHADOW);
  gfx->fillCircle(centerX + 16, y - bodyHeight / 2 - 10, 6, SHADOW);
  gfx->fillCircle(centerX - 16, y - bodyHeight / 2 - 10, 3, accentColor);
  gfx->fillCircle(centerX + 16, y - bodyHeight / 2 - 10, 3, accentColor);

  // Mouth
  if (happy) {
    gfx->drawLine(centerX - 16, y - bodyHeight / 2 + 8, centerX, y - bodyHeight / 2 + 16, accentColor);
    gfx->drawLine(centerX, y - bodyHeight / 2 + 16, centerX + 16, y - bodyHeight / 2 + 8, accentColor);
  } else {
    gfx->drawLine(centerX - 16, y - bodyHeight / 2 + 16, centerX, y - bodyHeight / 2 + 8, accentColor);
    gfx->drawLine(centerX, y - bodyHeight / 2 + 8, centerX + 16, y - bodyHeight / 2 + 16, accentColor);
  }

  // Badge
  gfx->fillRoundRect(centerX - 18, y + 6, 36, 26, 8, accentColor);
  gfx->setTextSize(2);
  gfx->setTextColor(SOFT_WHITE);
  gfx->setCursor(centerX - 12, y + 10);
  gfx->println("FX");

  // Sparkles
  gfx->fillCircle(centerX - 46, y - bodyHeight / 2 - 18, 3, accentColor);
  gfx->fillCircle(centerX + 50, y - bodyHeight / 2 - 6, 2, accentColor);
  gfx->fillCircle(centerX + 34, y - bodyHeight / 2 - 26, 3, SOFT_WHITE);
}

void animateBuddy(bool happy, int16_t centerX, int16_t baseY, uint16_t panelColor,
                  uint16_t bodyColor, uint16_t accentColor) {
  const int8_t bobOffsets[] = {0, 2, 5, 8, 10, 8, 5, 2, 0, -2, -4, -6, -4, -2};
  const uint8_t frames = sizeof(bobOffsets) / sizeof(bobOffsets[0]);

  for (uint8_t i = 0; i < frames; ++i) {
    drawBuddy(centerX, baseY, happy, bodyColor, accentColor, panelColor, bobOffsets[i]);
    delay(45);
  }
}

void drawQuote(const Quote &quote) {
  gfx->fillScreen(BG_TOP);
  
  int16_t w = gfx->width();   // 480 in landscape
  int16_t h = gfx->height();  // 320 in landscape
  bool happy = quote.change >= 0.0f;
  uint16_t accent = happy ? ACCENT_UP : ACCENT_DOWN;

  // Gradient-like background using two halves
  gfx->fillRect(0, h / 2, w, h / 2, BG_BOTTOM);

  // Card container
  gfx->fillRoundRect(10, 10, w - 20, h - 20, 18, CARD_BG);
  gfx->drawRoundRect(10, 10, w - 20, h - 20, 18, CARD_FRAME);
  gfx->fillRect(10, 58, w - 20, 4, CARD_FRAME);

  // Header
  gfx->setTextColor(SOFT_WHITE);
  gfx->setTextSize(3);
  gfx->setCursor(24, 24);
  gfx->println("Stock Mood");
  gfx->setTextSize(2);
  gfx->setTextColor(CARD_FRAME);
  gfx->setCursor(24, 50);
  gfx->println("Live glance at today's action");

  // Symbol (top left block)
  gfx->setTextColor(CYAN);
  gfx->setTextSize(3);
  gfx->setCursor(24, 100);
  gfx->println("Symbol");
  gfx->setTextColor(SOFT_WHITE);
  gfx->setTextSize(5);
  gfx->setCursor(24, 140);
  gfx->println(STOCK_SYMBOL);

  // Price (center, large)
  gfx->setTextColor(YELLOW);
  gfx->setTextSize(3);
  gfx->setCursor(24, 210);
  gfx->println("Price");
  gfx->setTextColor(SOFT_WHITE);
  gfx->setTextSize(6);
  gfx->setCursor(24, 250);
  String priceStr = String(quote.price, 2) + " " + quote.currency;
  gfx->println(priceStr);

  // Change (bottom)
  gfx->setTextColor(SOFT_WHITE);
  gfx->setTextSize(3);
  gfx->setCursor(260, 210);
  gfx->println("Change");
  gfx->setTextColor(accent);
  gfx->setTextSize(4);
  gfx->setCursor(260, 245);
  String changeStr = (quote.change >= 0.0f ? "+" : "") + String(quote.change, 2);
  changeStr += " (" + String(quote.percent, 2) + "%)";
  gfx->println(changeStr);

  // Character: animated "ticker buddy"
  int16_t buddyX = w - 110;
  int16_t buddyY = 200;
  animateBuddy(happy, buddyX, buddyY, CARD_BG, CARD_FRAME, accent);
}

void showError(const String &message) {
  logError(message);
  showStatus("Error:", message, RED);
}

void setupDisplay() {
  logInfo("Display init starting...");
  
  // Initialize backlight
#if TFT_BL >= 0
  logInfo("Backlight pin TFT_BL=" + String(TFT_BL));
  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, HIGH);
  logInfo("Backlight set HIGH");
#endif

  if (!gfx->begin()) {
    logError("gfx->begin() failed!");
    return;
  }
  logInfo("Display init done. Width=" + String(gfx->width()) + " Height=" + String(gfx->height()));
  
  gfx->setRotation(1); // landscape
  logInfo("Rotation set to 1 (landscape). Width=" + String(gfx->width()) + " Height=" + String(gfx->height()));

  // ---------- Diagnostic color cycle ----------
  logInfo("Running display color diagnostics...");
  const uint16_t testColors[] = {RED, GREEN, BLUE, WHITE, BLACK};
  const char* colorNames[] = {"RED", "GREEN", "BLUE", "WHITE", "BLACK"};
  for (int i = 0; i < 5; ++i) {
    gfx->fillScreen(testColors[i]);
    logInfo(String("Screen filled: ") + colorNames[i]);
    delay(400);
  }
  logInfo("Color diagnostics done.");
  // --------------------------------------------

  gfx->fillScreen(BLACK);
  gfx->setTextColor(WHITE);
  gfx->setTextSize(2);
  gfx->setCursor(10, 10);
  gfx->println("Booting...");
}

void setup() {
  Serial.begin(115200);
  delay(200);
  setupDisplay();
  connectWifi();
}

void loop() {
  showStatus("Fetching quote", STOCK_SYMBOL, CYAN);
  Quote quote = fetchQuote(STOCK_SYMBOL);
  if (quote.valid) {
    drawQuote(quote);
  } else {
    showError("Fetch failed; retrying.");
  }
  delay(REFRESH_INTERVAL_MS);
}
