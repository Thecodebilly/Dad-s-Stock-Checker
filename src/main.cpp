#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Arduino_GFX_Library.h>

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

void drawQuote(const Quote &quote) {
  gfx->fillScreen(BLACK);
  
  int16_t w = gfx->width();   // 480 in landscape
  int16_t h = gfx->height();  // 320 in landscape

  // Symbol (top left)
  gfx->setTextColor(CYAN);
  gfx->setTextSize(3);
  gfx->setCursor(20, 20);
  gfx->println("Symbol");
  gfx->setTextColor(WHITE);
  gfx->setTextSize(5);
  gfx->setCursor(20, 55);
  gfx->println(STOCK_SYMBOL);

  // Price (center, large)
  gfx->setTextColor(YELLOW);
  gfx->setTextSize(3);
  gfx->setCursor(20, 130);
  gfx->println("Price");
  gfx->setTextColor(WHITE);
  gfx->setTextSize(6);
  gfx->setCursor(20, 170);
  String priceStr = String(quote.price, 2) + " " + quote.currency;
  gfx->println(priceStr);

  // Change (bottom)
  bool happy = quote.change >= 0.0f;
  uint16_t accent = happy ? GREEN : RED;
  gfx->setTextColor(WHITE);
  gfx->setTextSize(3);
  gfx->setCursor(20, 250);
  gfx->println("Change");
  gfx->setTextColor(accent);
  gfx->setTextSize(4);
  gfx->setCursor(20, 285);
  String changeStr = (quote.change >= 0.0f ? "+" : "") + String(quote.change, 2);
  changeStr += " (" + String(quote.percent, 2) + "%)";
  gfx->println(changeStr);

  // Large smiley (right side)
  gfx->setTextSize(8);
  gfx->setCursor(w - 120, 100);
  gfx->println(happy ? ":)" : ":(");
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
