#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Arduino_GFX_Library.h>
#include <SPIFFS.h>
#include <FS.h>
#include <SPI.h>
#include <XPT2046_Touchscreen.h>

const char *WIFI_FILE = "/wifi.json";
const char *STOCK_FILE = "/stock.json";
const char *THEME_FILE = "/theme.json";

// Default Wi-Fi that is auto-saved if no saved credentials exist
const char *DEFAULT_WIFI_SSID = "Shawfamily";
const char *DEFAULT_WIFI_PASS = "Carrot2022";

#define TFT_CS 15
#define TFT_DC 2
#define TFT_RST -1
#define TFT_BL 27
#define TFT_MOSI 13
#define TFT_MISO 12
#define TFT_SCLK 14

#define TOUCH_CS 33
#define TOUCH_IRQ 36

#define TOUCH_MIN_X 240
#define TOUCH_MAX_X 3860
#define TOUCH_MIN_Y 280
#define TOUCH_MAX_Y 3860

static const uint32_t REFRESH_INTERVAL_MS = 300000; // 5 minutes
static const char *YAHOO_URL = "https://query1.finance.yahoo.com/v8/finance/chart/";

Arduino_DataBus *bus = new Arduino_ESP32SPI(TFT_DC, TFT_CS, TFT_SCLK, TFT_MOSI, TFT_MISO);
Arduino_GFX *gfx = new Arduino_ILI9488_18bit(bus, TFT_RST, 1 /* rotation */, false /* IPS */);
XPT2046_Touchscreen touch(TOUCH_CS, TOUCH_IRQ);

struct Quote {
  float price = 0.0f;
  float change = 0.0f;
  float percent = 0.0f;
  String currency = "USD";
  bool valid = false;
};

struct WifiCredentials {
  String ssid;
  String password;
  bool valid = false;
};

struct TouchPoint {
  int16_t x = -1;
  int16_t y = -1;
  bool pressed = false;
};

struct Rect {
  int16_t x;
  int16_t y;
  int16_t w;
  int16_t h;
};

struct Theme {
  uint16_t background;
  uint16_t text;
  uint16_t textSecondary;
  uint16_t accent;
  uint16_t buttonPrimary;
  uint16_t buttonSecondary;
  uint16_t buttonDanger;
  uint16_t buttonWarning;
  uint16_t buttonKeys;
  uint16_t border;
  uint16_t success;
  uint16_t error;
  uint16_t cloudColor;
};

WifiCredentials wifiCredentials;
String stockSymbol = "PG";
bool darkMode = true;
Rect forgetButton = {0, 0, 0, 0};
Rect forgetStockButton = {0, 0, 0, 0};
Rect themeButton = {0, 0, 0, 0};

Theme darkTheme = {
    BLACK, WHITE, CYAN, YELLOW,
    0x2C40, 0x8000, 0x8000, 0xCA00, 0x2104,
    WHITE, 0x2C40, 0xF800, 0x4DFF};

Theme lightTheme = {
    WHITE, BLACK, BLUE, 0xFE80,
    GREEN, RED, RED, 0xFD20, 0xCE79,
    BLACK, GREEN, RED, 0x0016};

Theme currentTheme = darkTheme;

void logInfo(const String &message) { Serial.printf("[INFO  %10lu ms] %s\n", millis(), message.c_str()); }
void logError(const String &message) { Serial.printf("[ERROR %10lu ms] %s\n", millis(), message.c_str()); }

uint16_t invertColor(uint16_t color) { return color ^ 0xFFFF; }

void applyTheme() {
  currentTheme = darkMode ? darkTheme : lightTheme;
  currentTheme.background = invertColor(currentTheme.background);
  currentTheme.text = invertColor(currentTheme.text);
  currentTheme.textSecondary = invertColor(currentTheme.textSecondary);
  currentTheme.accent = invertColor(currentTheme.accent);
  currentTheme.buttonPrimary = invertColor(currentTheme.buttonPrimary);
  currentTheme.buttonSecondary = invertColor(currentTheme.buttonSecondary);
  currentTheme.buttonDanger = invertColor(currentTheme.buttonDanger);
  currentTheme.buttonWarning = invertColor(currentTheme.buttonWarning);
  currentTheme.buttonKeys = invertColor(currentTheme.buttonKeys);
  currentTheme.border = invertColor(currentTheme.border);
  currentTheme.success = invertColor(currentTheme.success);
  currentTheme.error = invertColor(currentTheme.error);
  currentTheme.cloudColor = invertColor(currentTheme.cloudColor);
}

bool pointInRect(int16_t x, int16_t y, const Rect &r) {
  return x >= r.x && y >= r.y && x < (r.x + r.w) && y < (r.y + r.h);
}

TouchPoint getTouchPoint() {
  TouchPoint p;
  if (!touch.touched()) return p;
  TS_Point raw = touch.getPoint();
  p.x = map(raw.x, TOUCH_MIN_X, TOUCH_MAX_X, gfx->width(), 0);
  p.y = map(raw.y, TOUCH_MIN_Y, TOUCH_MAX_Y, gfx->height(), 0);
  p.x = constrain(p.x, 0, gfx->width() - 1);
  p.y = constrain(p.y, 0, gfx->height() - 1);
  p.pressed = true;
  return p;
}

void drawButton(const Rect &r, const String &label, uint16_t bg, uint16_t fg = BLACK, uint8_t textSize = 2) {
  gfx->fillRoundRect(r.x, r.y, r.w, r.h, 6, bg);
  gfx->drawRoundRect(r.x, r.y, r.w, r.h, 6, currentTheme.border);
  gfx->setTextColor(fg);
  gfx->setTextSize(textSize);
  gfx->setCursor(r.x + 8, r.y + (r.h / 2) - 8);
  gfx->println(label);
}

void showStatus(const String &line1, const String &line2 = "", uint16_t color = WHITE) {
  gfx->fillScreen(currentTheme.background);
  gfx->setTextColor(color);
  gfx->setTextSize(3);
  gfx->setCursor(12, 24);
  gfx->println(line1);
  if (!line2.isEmpty()) {
    gfx->setTextColor(currentTheme.text);
    gfx->setCursor(12, 66);
    gfx->println(line2);
  }
}

bool saveWifiCredentials(const WifiCredentials &creds) {
  DynamicJsonDocument doc(512);
  doc["ssid"] = creds.ssid;
  doc["password"] = creds.password;
  File f = SPIFFS.open(WIFI_FILE, FILE_WRITE);
  if (!f) return false;
  bool ok = serializeJson(doc, f) > 0;
  f.close();
  return ok;
}

WifiCredentials loadWifiCredentials() {
  WifiCredentials creds;
  if (!SPIFFS.exists(WIFI_FILE)) return creds;
  File f = SPIFFS.open(WIFI_FILE, FILE_READ);
  if (!f) return creds;
  DynamicJsonDocument doc(512);
  DeserializationError err = deserializeJson(doc, f);
  f.close();
  if (err) return creds;
  creds.ssid = doc["ssid"] | "";
  creds.password = doc["password"] | "";
  creds.valid = !creds.ssid.isEmpty();
  return creds;
}

void deleteWifiCredentials() {
  if (SPIFFS.exists(WIFI_FILE)) SPIFFS.remove(WIFI_FILE);
  wifiCredentials = WifiCredentials();
}

bool saveThemePreference(bool isDark) {
  DynamicJsonDocument doc(128);
  doc["darkMode"] = isDark;
  File f = SPIFFS.open(THEME_FILE, FILE_WRITE);
  if (!f) return false;
  bool ok = serializeJson(doc, f) > 0;
  f.close();
  return ok;
}

bool loadThemePreference() {
  if (!SPIFFS.exists(THEME_FILE)) return true;
  File f = SPIFFS.open(THEME_FILE, FILE_READ);
  if (!f) return true;
  DynamicJsonDocument doc(128);
  DeserializationError err = deserializeJson(doc, f);
  f.close();
  if (err) return true;
  return doc["darkMode"] | true;
}

bool saveStockSymbol(const String &symbol) {
  DynamicJsonDocument doc(256);
  doc["symbol"] = symbol;
  File f = SPIFFS.open(STOCK_FILE, FILE_WRITE);
  if (!f) return false;
  bool ok = serializeJson(doc, f) > 0;
  f.close();
  return ok;
}

String loadStockSymbol() {
  if (!SPIFFS.exists(STOCK_FILE)) return "";
  File f = SPIFFS.open(STOCK_FILE, FILE_READ);
  if (!f) return "";
  DynamicJsonDocument doc(256);
  DeserializationError err = deserializeJson(doc, f);
  f.close();
  if (err) return "";
  String symbol = doc["symbol"] | "";
  symbol.trim();
  symbol.toUpperCase();
  return symbol;
}

void deleteStockSymbol() {
  if (SPIFFS.exists(STOCK_FILE)) SPIFFS.remove(STOCK_FILE);
  stockSymbol = "";
}

bool connectWifi(const WifiCredentials &creds) {
  if (!creds.valid) return false;
  WiFi.mode(WIFI_STA);
  WiFi.begin(creds.ssid.c_str(), creds.password.c_str());
  showStatus("Connecting Wi-Fi", creds.ssid, currentTheme.textSecondary);
  for (uint8_t i = 0; i < 60; ++i) {
    if (WiFi.status() == WL_CONNECTED) {
      showStatus("Wi-Fi connected", WiFi.localIP().toString(), currentTheme.success);
      delay(900);
      return true;
    }
    delay(500);
  }
  showStatus("Wi-Fi failed", "Tap to re-enter", currentTheme.error);
  return false;
}

String touchKeyboardInput(const String &title, const String &initial, bool secret = false) {
  String value = initial;
  bool shiftOn = false;
  const char *rowsUpper[] = {"1234567890", "QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM.-_"};
  const char *rowsLower[] = {"1234567890", "qwertyuiop", "asdfghjkl", "zxcvbnm.-_"};
  Rect keyRects[44];
  String keyLabels[44];
  int keyCount = 0;

  while (true) {
    gfx->fillScreen(currentTheme.background);
    gfx->setTextColor(currentTheme.textSecondary);
    gfx->setTextSize(2);
    gfx->setCursor(8, 8);
    gfx->println(title);

    gfx->drawRect(8, 34, gfx->width() - 16, 28, currentTheme.border);
    gfx->setCursor(12, 42);
    gfx->setTextColor(currentTheme.text);
    String shown = value;
    if (secret) {
      shown = "";
      for (size_t i = 0; i < value.length(); ++i) shown += '*';
    }
    if (shown.length() > 38) shown = shown.substring(shown.length() - 38);
    gfx->println(shown);

    const char **rows = shiftOn ? rowsUpper : rowsLower;
    keyCount = 0;
    int y = 72;
    for (int r = 0; r < 4; ++r) {
      int len = strlen(rows[r]);
      int keyW = (gfx->width() - 16 - (len - 1) * 2) / len;
      for (int i = 0; i < len; ++i) {
        Rect kr = {int16_t(8 + i * (keyW + 2)), int16_t(y), int16_t(keyW), 24};
        String label = String(rows[r][i]);
        drawButton(kr, label, currentTheme.buttonKeys, currentTheme.text, 1);
        keyRects[keyCount] = kr;
        keyLabels[keyCount] = label;
        keyCount++;
      }
      y += 28;
    }

    Rect shift = {8, 186, 70, 26};
    Rect back = {84, 186, 70, 26};
    Rect clear = {160, 186, 70, 26};
    Rect space = {236, 186, 70, 26};
    Rect done = {312, 186, 70, 26};
    drawButton(shift, shiftOn ? "ABC" : "abc", currentTheme.buttonWarning, currentTheme.text, 1);
    drawButton(back, "<-", currentTheme.buttonWarning, currentTheme.text, 1);
    drawButton(clear, "CLR", currentTheme.buttonDanger, currentTheme.text, 1);
    drawButton(space, "SPC", currentTheme.buttonSecondary, currentTheme.text, 1);
    drawButton(done, "OK", currentTheme.buttonPrimary, currentTheme.text, 1);

    while (true) {
      TouchPoint p = getTouchPoint();
      if (!p.pressed) {
        delay(40);
        continue;
      }
      for (int i = 0; i < keyCount; ++i) {
        if (pointInRect(p.x, p.y, keyRects[i])) {
          value += keyLabels[i];
          while (touch.touched()) delay(20);
          goto redraw;
        }
      }
      if (pointInRect(p.x, p.y, shift)) {
        shiftOn = !shiftOn;
        while (touch.touched()) delay(20);
        goto redraw;
      }
      if (pointInRect(p.x, p.y, back) && !value.isEmpty()) {
        value.remove(value.length() - 1);
        while (touch.touched()) delay(20);
        goto redraw;
      }
      if (pointInRect(p.x, p.y, clear)) {
        value = "";
        while (touch.touched()) delay(20);
        goto redraw;
      }
      if (pointInRect(p.x, p.y, space)) {
        value += " ";
        while (touch.touched()) delay(20);
        goto redraw;
      }
      if (pointInRect(p.x, p.y, done)) {
        while (touch.touched()) delay(20);
        return value;
      }
      delay(20);
    }
  redraw:
    delay(20);
  }
}

WifiCredentials runWifiSetupTouch() {
  WifiCredentials creds;
  Rect ssidButton = {12, 64, int16_t(gfx->width() - 24), 36};
  Rect passButton = {12, 112, int16_t(gfx->width() - 24), 36};
  Rect connectButton = {12, 166, int16_t(gfx->width() - 24), 44};
  bool redraw = true;

  while (true) {
    if (redraw) {
      gfx->fillScreen(currentTheme.background);
      gfx->setTextColor(currentTheme.textSecondary);
      gfx->setTextSize(3);
      gfx->setCursor(12, 14);
      gfx->println("Wi-Fi Setup");
      drawButton(ssidButton, "SSID: " + (creds.ssid.isEmpty() ? String("<tap to set>") : creds.ssid), currentTheme.buttonSecondary, currentTheme.text, 1);
      String masked = "<tap to set>";
      if (!creds.password.isEmpty()) {
        masked = "";
        for (size_t i = 0; i < creds.password.length(); ++i) masked += '*';
      }
      drawButton(passButton, "PASS: " + masked, currentTheme.buttonSecondary, currentTheme.text, 1);
      drawButton(connectButton, "Save + Connect", currentTheme.buttonPrimary, currentTheme.text, 2);
      redraw = false;
    }

    TouchPoint p = getTouchPoint();
    if (!p.pressed) {
      delay(50);
      continue;
    }

    if (pointInRect(p.x, p.y, ssidButton)) {
      while (touch.touched()) delay(20);
      creds.ssid = touchKeyboardInput("Enter SSID", creds.ssid, false);
      redraw = true;
    } else if (pointInRect(p.x, p.y, passButton)) {
      while (touch.touched()) delay(20);
      creds.password = touchKeyboardInput("Enter Password", creds.password, true);
      redraw = true;
    } else if (pointInRect(p.x, p.y, connectButton) && !creds.ssid.isEmpty()) {
      while (touch.touched()) delay(20);
      creds.valid = true;
      saveWifiCredentials(creds);
      return creds;
    }
    while (touch.touched()) delay(20);
  }
}

String runStockSetupTouch() {
  String symbol = stockSymbol;
  Rect symbolButton = {12, 76, int16_t(gfx->width() - 24), 44};
  Rect saveButton = {12, 140, int16_t((gfx->width() - 36) / 2), 44};
  Rect defaultButton = {int16_t(24 + (gfx->width() - 36) / 2), 140, int16_t((gfx->width() - 36) / 2), 44};
  bool redraw = true;

  while (true) {
    if (redraw) {
      gfx->fillScreen(currentTheme.background);
      gfx->setTextColor(currentTheme.textSecondary);
      gfx->setTextSize(3);
      gfx->setCursor(10, 10);
      gfx->println("Stock Symbol");
      drawButton(symbolButton, symbol.isEmpty() ? "<tap to set>" : symbol, currentTheme.buttonSecondary, currentTheme.text, 2);
      drawButton(saveButton, "Save", currentTheme.buttonPrimary, currentTheme.text, 2);
      drawButton(defaultButton, "Default", currentTheme.buttonWarning, currentTheme.text, 2);
      redraw = false;
    }

    TouchPoint p = getTouchPoint();
    if (!p.pressed) {
      delay(50);
      continue;
    }

    if (pointInRect(p.x, p.y, symbolButton)) {
      while (touch.touched()) delay(20);
      symbol = touchKeyboardInput("Enter stock symbol", symbol, false);
      symbol.trim();
      symbol.toUpperCase();
      redraw = true;
    } else if (pointInRect(p.x, p.y, saveButton) && !symbol.isEmpty()) {
      while (touch.touched()) delay(20);
      saveStockSymbol(symbol);
      return symbol;
    } else if (pointInRect(p.x, p.y, defaultButton)) {
      while (touch.touched()) delay(20);
      symbol = "PG";
      saveStockSymbol(symbol);
      return symbol;
    }
    while (touch.touched()) delay(20);
  }
}

Quote fetchQuote(const String &symbol) {
  Quote quote;
  if (WiFi.status() != WL_CONNECTED) return quote;

  HTTPClient http;
  String url = String(YAHOO_URL) + symbol + "?interval=2m&range=1d";
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.addHeader("User-Agent", "DadStockChecker/2.0");
  http.addHeader("Accept-Encoding", "identity");
  http.begin(url);
  int code = http.GET();
  if (code != HTTP_CODE_OK) {
    http.end();
    return quote;
  }

  DynamicJsonDocument doc(16 * 1024);
  String payload = http.getString();
  http.end();
  if (deserializeJson(doc, payload)) return quote;

  JsonObject meta = doc["chart"]["result"][0]["meta"];
  float price = meta["regularMarketPrice"] | 0.0f;
  float prevClose = meta["previousClose"] | 0.0f;
  quote.price = price;
  quote.change = price - prevClose;
  if (prevClose != 0.0f) quote.percent = (quote.change / prevClose) * 100.0f;
  quote.currency = meta["currency"] | "USD";
  quote.valid = price > 0.0f;
  return quote;
}

void drawGoodGraphic(int16_t x, int16_t y, uint16_t color) {
  int16_t sunRadius = 30;
  for (int i = 0; i < 8; i++) {
    float angle = i * PI / 4.0;
    int16_t x1 = x + cos(angle) * (sunRadius + 5);
    int16_t y1 = y + sin(angle) * (sunRadius + 5);
    int16_t x2 = x + cos(angle) * (sunRadius + 18);
    int16_t y2 = y + sin(angle) * (sunRadius + 18);
    gfx->drawLine(x1, y1, x2, y2, color);
    gfx->drawLine(x1 + 1, y1, x2 + 1, y2, color);
    gfx->drawLine(x1, y1 + 1, x2, y2 + 1, color);
  }
  gfx->fillCircle(x, y, sunRadius, color);
  uint16_t faceColor = currentTheme.background;
  gfx->fillCircle(x - 10, y - 8, 4, faceColor);
  gfx->fillCircle(x + 10, y - 8, 4, faceColor);
  for (int i = -15; i <= 15; i++) {
    int16_t sx = x + i;
    int16_t sy = y + 8 + (int16_t)(sqrt(max(0, 225 - i * i)) / 2);
    gfx->drawPixel(sx, sy, faceColor);
    gfx->drawPixel(sx, sy + 1, faceColor);
  }
}

void drawBadGraphic(int16_t x, int16_t y, uint16_t color) {
  gfx->fillCircle(x - 20, y, 18, currentTheme.cloudColor);
  gfx->fillCircle(x, y - 10, 22, currentTheme.cloudColor);
  gfx->fillCircle(x + 20, y, 18, currentTheme.cloudColor);
  gfx->fillRect(x - 35, y, 70, 15, currentTheme.cloudColor);
  for (int i = 0; i < 5; i++) {
    int16_t rx = x - 25 + i * 12;
    int16_t ry = y + 18;
    gfx->drawLine(rx, ry, rx + 3, ry + 10, color);
    gfx->drawLine(rx + 1, ry + 14, rx + 4, ry + 22, color);
  }
  uint16_t faceColor = currentTheme.background;
  gfx->fillCircle(x - 10, y - 5, 3, faceColor);
  gfx->fillCircle(x + 10, y - 5, 3, faceColor);
  for (int i = -12; i <= 12; i++) {
    int16_t sx = x + i;
    int16_t sy = y + 10 - (int16_t)(sqrt(max(0, 144 - i * i)) / 2.5);
    gfx->drawPixel(sx, sy, faceColor);
    gfx->drawPixel(sx, sy - 1, faceColor);
  }
}

void drawTopButtons() {
  int btnW = 76;
  int btnH = 22;
  int gap = 3;
  int startX = gfx->width() - (btnW * 3 + gap * 2) - 6;
  int startY = 4;

  forgetButton = {int16_t(startX), int16_t(startY), int16_t(btnW), int16_t(btnH)};
  themeButton = {int16_t(startX + btnW + gap), int16_t(startY), int16_t(btnW), int16_t(btnH)};
  forgetStockButton = {int16_t(startX + (btnW + gap) * 2), int16_t(startY), int16_t(btnW), int16_t(btnH)};

  drawButton(forgetButton, "WiFi", currentTheme.buttonPrimary, currentTheme.text, 1);
  drawButton(themeButton, darkMode ? "Light" : "Dark", currentTheme.buttonWarning, currentTheme.text, 1);
  drawButton(forgetStockButton, "Stock", currentTheme.buttonDanger, currentTheme.text, 1);
}

void drawQuote(const String &symbol, const Quote &quote) {
  gfx->fillScreen(currentTheme.background);
  int16_t w = gfx->width();

  gfx->setTextColor(currentTheme.textSecondary);
  gfx->setTextSize(3);
  gfx->setCursor(12, 14);
  gfx->println("Stock Checker");

  gfx->setTextColor(currentTheme.text);
  gfx->setTextSize(5);
  gfx->setCursor(12, 52);
  gfx->println(symbol);

  gfx->setTextColor(currentTheme.accent);
  gfx->setTextSize(3);
  gfx->setCursor(12, 100);
  gfx->println("Price");

  gfx->setTextColor(currentTheme.text);
  gfx->setTextSize(6);
  gfx->setCursor(12, 134);
  gfx->println(String(quote.price, 2) + " " + quote.currency);

  bool happy = quote.change >= 0.0f;
  uint16_t sentimentColor = happy ? currentTheme.success : currentTheme.error;
  gfx->setTextColor(currentTheme.textSecondary);
  gfx->setTextSize(3);
  gfx->setCursor(12, 210);
  gfx->println("Change");
  gfx->setTextColor(sentimentColor);
  gfx->setTextSize(4);
  gfx->setCursor(12, 244);
  String changeStr = (quote.change >= 0.0f ? "+" : "") + String(quote.change, 2) + " (" + String(quote.percent, 2) + "%)";
  gfx->println(changeStr);

  if (happy) drawGoodGraphic(w - 90, 150, currentTheme.accent);
  else drawBadGraphic(w - 90, 150, sentimentColor);

  drawTopButtons();
}

int handleMainScreenTouch() {
  TouchPoint p = getTouchPoint();
  if (!p.pressed) return 0;

  if (pointInRect(p.x, p.y, forgetButton)) {
    deleteWifiCredentials();
    WiFi.disconnect(true, true);
    showStatus("Wi-Fi cleared", "Re-enter credentials", currentTheme.buttonWarning);
    delay(1200);
    return 1;
  }
  if (pointInRect(p.x, p.y, forgetStockButton)) {
    deleteStockSymbol();
    showStatus("Stock cleared", "Choose symbol", currentTheme.buttonWarning);
    delay(1200);
    return 2;
  }
  if (pointInRect(p.x, p.y, themeButton)) {
    darkMode = !darkMode;
    applyTheme();
    saveThemePreference(darkMode);
    while (touch.touched()) delay(20);
    return 3;
  }
  return 0;
}

void ensureWifiConnected() {
  wifiCredentials = loadWifiCredentials();

  // Auto-save defaults once when no Wi-Fi has been saved yet.
  if (!wifiCredentials.valid && strlen(DEFAULT_WIFI_SSID) > 0) {
    wifiCredentials.ssid = DEFAULT_WIFI_SSID;
    wifiCredentials.password = DEFAULT_WIFI_PASS;
    wifiCredentials.valid = true;
    if (saveWifiCredentials(wifiCredentials)) {
      logInfo("Saved default Wi-Fi credentials.");
    } else {
      logError("Failed to save default Wi-Fi credentials.");
    }
  }

  if (!wifiCredentials.valid || !connectWifi(wifiCredentials)) {
    while (true) {
      wifiCredentials = runWifiSetupTouch();
      if (connectWifi(wifiCredentials)) break;
    }
  }
}

void ensureStockSymbol() {
  if (stockSymbol.isEmpty()) stockSymbol = loadStockSymbol();
  if (stockSymbol.isEmpty()) stockSymbol = runStockSetupTouch();
}

void setupDisplay() {
#if TFT_BL >= 0
  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, LOW);
#endif
  gfx->begin();
  gfx->fillScreen(currentTheme.background);
#if TFT_BL >= 0
  digitalWrite(TFT_BL, HIGH);
#endif
}

void setupTouch() {
  SPI.begin(TFT_SCLK, TFT_MISO, TFT_MOSI, TOUCH_CS);
  touch.begin();
}

void setup() {
  Serial.begin(115200);
  delay(200);
  if (!SPIFFS.begin(true)) {
    Serial.println("SPIFFS failed");
    while (true) delay(1000);
  }

  darkMode = loadThemePreference();
  applyTheme();
  setupDisplay();
  setupTouch();

  ensureWifiConnected();
  stockSymbol = loadStockSymbol();
  ensureStockSymbol();
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) ensureWifiConnected();
  ensureStockSymbol();

  showStatus("Fetching quote", stockSymbol, currentTheme.textSecondary);
  Quote quote = fetchQuote(stockSymbol);
  if (!quote.valid) {
    showStatus("Fetch failed", "Retrying...", currentTheme.error);
    delay(3000);
    return;
  }

  drawQuote(stockSymbol, quote);

  uint32_t start = millis();
  while (millis() - start < REFRESH_INTERVAL_MS) {
    int touchResult = handleMainScreenTouch();
    if (touchResult == 1) {
      ensureWifiConnected();
      break;
    }
    if (touchResult == 2) {
      ensureStockSymbol();
      break;
    }
    if (touchResult == 3) {
      drawQuote(stockSymbol, quote);
    }
    delay(50);
  }
}
