#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <TFT_eSPI.h>

// ---------- User config ----------
const char *WIFI_SSID = "The neighbors wifi";
const char *WIFI_PASS = "Theneighborspassword";
const char *STOCK_SYMBOL = "PG"; // Procter & Gamble by default
// ----------------------------------

static const uint32_t REFRESH_INTERVAL_MS = 300000; // 5 minutes
static const char *YAHOO_URL =
    "https://query1.finance.yahoo.com/v8/finance/chart/";

TFT_eSPI tft = TFT_eSPI();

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

void connectWifi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  logInfo("Connecting to Wi-Fi SSID: " + String(WIFI_SSID));
  uint8_t retries = 0;
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    ++retries;
    if (retries % 10 == 0) {
      logInfo("Still connecting... attempt " + String(retries));
    }
    if (retries >= 60) {
      logError("Wi-Fi connection failed after 60 attempts.");
      return;
    }
  }
  logInfo("Wi-Fi connected. IP: " + WiFi.localIP().toString());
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
  http.addHeader("Accept-Encoding", "identity"); // Avoid gzip that ArduinoJson can't parse
  http.begin(url);
  int code = http.GET();
  if (code != HTTP_CODE_OK) {
    logError("HTTP error code: " + String(code));
    http.end();
    return quote;
  }

  const size_t capacity = 16 * 1024; // enough for this small payload
  DynamicJsonDocument doc(capacity);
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
  tft.fillScreen(TFT_BLACK);

  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(TFT_CYAN, TFT_BLACK);
  tft.drawString("Symbol:", 10, 10, 2);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString(STOCK_SYMBOL, 90, 10, 4);

  tft.setTextColor(TFT_YELLOW, TFT_BLACK);
  tft.drawString("Price", 10, 50, 2);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString(String(quote.price, 2) + " " + quote.currency, 10, 80, 4);

  bool happy = quote.change >= 0.0f;
  uint16_t accent = happy ? TFT_GREEN : TFT_RED;
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  String changeStr = (quote.change >= 0.0f ? "+" : "") + String(quote.change, 2);
  changeStr += " (" + String(quote.percent, 2) + "%)";
  tft.drawString("Change", 10, 130, 2);
  tft.setTextColor(accent, TFT_BLACK);
  tft.drawString(changeStr, 10, 160, 4);

  tft.setTextColor(accent, TFT_BLACK);
  tft.drawString(happy ? ":)" : ":(", 200, 120, 6);
}

void showError(const String &message) {
  tft.fillScreen(TFT_BLACK);
  tft.setTextColor(TFT_RED, TFT_BLACK);
  tft.setTextDatum(TL_DATUM);
  tft.drawString("Error:", 10, 10, 2);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString(message, 10, 40, 2);
}

void setupTft() {
  tft.init();
  tft.setRotation(1); // landscape
  tft.fillScreen(TFT_BLACK);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextDatum(TL_DATUM);
  tft.drawString("Booting...", 10, 10, 2);
}

void setup() {
  Serial.begin(115200);
  delay(200);
  setupTft();
  connectWifi();
}

void loop() {
  Quote quote = fetchQuote(STOCK_SYMBOL);
  if (quote.valid) {
    drawQuote(quote);
  } else {
    logError("Fetch failed; will retry after delay.");
    showError("Fetch failed; retrying.");
  }
  delay(REFRESH_INTERVAL_MS);
}
