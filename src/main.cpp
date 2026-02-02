#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>

// Fix Arduino_GFX macro redefinition warnings
#ifdef SPI_MAX_PIXELS_AT_ONCE
  #undef SPI_MAX_PIXELS_AT_ONCE
#endif
#define SPI_MAX_PIXELS_AT_ONCE 1024

#include <Arduino_GFX_Library.h>

// ---------- User config ----------
const char *WIFI_SSID = "Billy";
const char *WIFI_PASS = "Carrabas";

static const float LAT = 30.398f;
static const float LON = -81.428f;
const char *SPOT_NAME = "Mayport";
// ----------------------------------

static const uint32_t REFRESH_INTERVAL_MS = 300000; // 5 minutes
static const char *OPEN_METEO_URL = "https://marine-api.open-meteo.com/v1/marine";

// ---------- Pin definitions for ESP32 + CYD ----------
#define TFT_CS    15
#define TFT_DC    2
#define TFT_RST   -1
#define TFT_BL    27
#define TFT_MOSI  13
#define TFT_MISO  12
#define TFT_SCLK  14
// -----------------------------------------------------

Arduino_DataBus *bus = new Arduino_ESP32SPI(TFT_DC, TFT_CS, TFT_SCLK, TFT_MOSI, TFT_MISO);
// CYD "2.8 inch" is commonly ILI9341, but many 3.5" are ILI9488.
// If your screen is wrong colors / blank, swap driver to Arduino_ILI9341.
Arduino_GFX *gfx = new Arduino_ILI9488_18bit(bus, TFT_RST, 0 /* rotation */, false /* IPS */);

struct SurfNow {
  float wave_ft = NAN;        // significant wave height (ft) when length_unit=imperial
  float period_s = NAN;       // wave period (s)
  float dir_deg = NAN;        // wave direction (deg)
  float sst_c = NAN;          // sea surface temp (C)
  float sea_level_ft = NAN;   // sea level height MSL incl tides (ft) when length_unit=imperial
  bool valid = false;
};

static inline float c_to_f(float c) { return (c * 9.0f / 5.0f) + 32.0f; }

void logInfo(const String &message) {
  Serial.printf("[INFO  %10lu ms] %s\n", millis(), message.c_str());
}
void logError(const String &message) {
  Serial.printf("[ERROR %10lu ms] %s\n", millis(), message.c_str());
}

void showStatus(const String &line1, const String &line2 = "", uint16_t color = WHITE) {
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
  showStatus("Connecting Wi-Fi", WIFI_SSID, CYAN);
  logInfo("Connecting to Wi-Fi SSID: " + String(WIFI_SSID));

  uint8_t retries = 0;
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    ++retries;
    if (retries % 10 == 0) {
      showStatus("Connecting...", "Attempt " + String(retries), CYAN);
      logInfo("Still connecting... attempt " + String(retries));
    }
    if (retries >= 60) {
      logError("Wi-Fi connection failed after 60 attempts.");
      showStatus("Wi-Fi failed", "Check credentials", RED);
      return;
    }
  }

  logInfo("Wi-Fi connected. IP: " + WiFi.localIP().toString());
  showStatus("Wi-Fi OK", WiFi.localIP().toString(), GREEN);
}

SurfNow fetchSurfNow(float lat, float lon) {
  SurfNow s;
  if (WiFi.status() != WL_CONNECTED) {
    logError("Wi-Fi not connected.");
    return s;
  }

  // Open-Meteo Marine API:
  // Use the correct sea level variable: sea_level_height_msl
  // Use imperial output so wave/sea level come back in feet.
  String url = String(OPEN_METEO_URL)
    + "?latitude=" + String(lat, 6)
    + "&longitude=" + String(lon, 6)
    + "&current=wave_height,wave_period,wave_direction,sea_surface_temperature,sea_level_height_msl"
    + "&timezone=auto"
    + "&cell_selection=sea"
    + "&length_unit=imperial";

  logInfo("Requesting surf now: " + url);

  HTTPClient http;
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.addHeader("User-Agent", "CYD-SurfNow/1.0");
  http.addHeader("Accept-Encoding", "identity");

  if (!http.begin(url)) {
    logError("http.begin() failed");
    return s;
  }

  int code = http.GET();
  if (code != HTTP_CODE_OK) {
    logError("HTTP error code: " + String(code));
    String errBody = http.getString();
    if (!errBody.isEmpty()) logError("Body: " + errBody.substring(0, 220));
    http.end();
    return s;
  }

  String payload = http.getString();
  http.end();

  if (payload.isEmpty()) {
    logError("Empty response payload.");
    return s;
  }

  StaticJsonDocument<8192> doc;
  DeserializationError err = deserializeJson(doc, payload);
  if (err) {
    logError("JSON parse failed: " + String(err.c_str()));
    logError("Preview: " + payload.substring(0, 220));
    return s;
  }

  JsonObject cur = doc["current"];
  if (cur.isNull()) {
    logError("Missing 'current' in response.");
    return s;
  }

  // With length_unit=imperial, these are FEET already:
  s.wave_ft = cur["wave_height"] | NAN;
  s.period_s = cur["wave_period"] | NAN;
  s.dir_deg = cur["wave_direction"] | NAN;
  s.sst_c = cur["sea_surface_temperature"] | NAN;
  s.sea_level_ft = cur["sea_level_height_msl"] | NAN;

  s.valid = isfinite(s.wave_ft) && isfinite(s.period_s);

  logInfo("Parsed: wave=" + String(s.wave_ft, 2) + "ft period=" + String(s.period_s, 1) +
          "s dir=" + String(s.dir_deg, 0) + " sst=" + String(s.sst_c, 1) +
          "C sea_level=" + String(s.sea_level_ft, 2) + "ft");

  return s;
}

void drawSurf(const SurfNow &s) {
  gfx->fillScreen(BLACK);

  int16_t w = gfx->width();
  (void)w;

  // Header
  gfx->setTextColor(CYAN);
  gfx->setTextSize(3);
  gfx->setCursor(20, 15);
  gfx->println("Surf Now");

  gfx->setTextColor(WHITE);
  gfx->setTextSize(4);
  gfx->setCursor(20, 50);
  gfx->println(SPOT_NAME);

  // Wave Height (big)
  gfx->setTextColor(YELLOW);
  gfx->setTextSize(3);
  gfx->setCursor(20, 105);
  gfx->println("Wave Height");

  gfx->setTextColor(WHITE);
  gfx->setTextSize(6);
  gfx->setCursor(20, 140);
  gfx->println(String(s.wave_ft, 1) + " ft");

  // Period / Direction / Water temp / Tide
  gfx->setTextColor(WHITE);
  gfx->setTextSize(3);

  gfx->setCursor(20, 225);
  gfx->print("Period: ");
  gfx->setTextColor(GREEN);
  gfx->print(String(s.period_s, 1));
  gfx->setTextColor(WHITE);
  gfx->println(" s");

  gfx->setCursor(20, 255);
  gfx->print("Dir: ");
  gfx->setTextColor(GREEN);
  gfx->print(String(s.dir_deg, 0));
  gfx->setTextColor(WHITE);
  gfx->println(" deg");

  gfx->setCursor(20, 285);
  gfx->print("Water: ");
  gfx->setTextColor(GREEN);
  gfx->print(String(c_to_f(s.sst_c), 0));
  gfx->setTextColor(WHITE);
  gfx->print("F  Tide: ");
  gfx->setTextColor(GREEN);
  gfx->print(String(s.sea_level_ft, 1));
  gfx->setTextColor(WHITE);
  gfx->println(" ft");

  // Simple indicator on right
  bool happy = s.wave_ft >= 2.0f; // tweak threshold
  gfx->setTextSize(8);
  gfx->setTextColor(happy ? GREEN : RED);
  gfx->setCursor(360, 130);
  gfx->println(happy ? ":)" : ":(");
}

void showError(const String &message) {
  logError(message);
  showStatus("Error:", message, RED);
}

void setupDisplay() {
  logInfo("Display init starting...");

#if TFT_BL >= 0
  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, HIGH);
#endif

  if (!gfx->begin()) {
    logError("gfx->begin() failed!");
    return;
  }

  // LANDSCAPE:
  // Rotation 1 is landscape for most CYD setups.
  // If yours is still portrait, try 3.
  gfx->setRotation(1);

  logInfo("Display init done. Width=" + String(gfx->width()) + " Height=" + String(gfx->height()));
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
  showStatus("Fetching surf", SPOT_NAME, CYAN);

  SurfNow s = fetchSurfNow(LAT, LON);
  if (s.valid) {
    drawSurf(s);
  } else {
    showError("Surf fetch failed");
  }

  delay(REFRESH_INTERVAL_MS);
}
