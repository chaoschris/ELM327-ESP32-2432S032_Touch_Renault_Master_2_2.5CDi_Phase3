#include <SPI.h>
#include <Preferences.h>
#include <BluetoothSerial.h>
#include <Arduino_GFX_Library.h>
#include <bb_captouch.h>
#include "ELMduino.h"
#include "config.h"
#include "logo.h"

// --- Farbdefinitionen (RGB565) ---
#define BLACK     0x0000
#define WHITE     0xFFFF
#define RED       0xF800
#define GREEN     0x07E0
#define CYAN      0x07FF
#define YELLOW    0xFFE0
#define ORANGE    0xFD20
#define DARKGREY  0x7BEF
#define LIGHTGREY 0xC618

// --- Anzahl der Kacheln (exakt 10 verfügbare Werte) ---
#define TILE_COUNT 10

// --- Globale Objekte ---
BluetoothSerial SerialBT;
ELM327 myELM327;
Preferences prefs;

// Display (HSPI) - ST7789 IPS für ESP32-2432S032C
SPIClass displaySPI(HSPI);
Arduino_DataBus *bus = new Arduino_HWSPI(TFT_DC, TFT_CS, TFT_SCK, TFT_MOSI, TFT_MISO, &displaySPI, false);
Arduino_GFX *gfx = new Arduino_ST7789(bus, GFX_NOT_DEFINED, TFT_ROTATION, true /* IPS */);

// Kapazitiver Touchscreen (GT911 über I2C)
BBCapTouch bbct;
TOUCHINFO ti;

struct GaugeTile {
  int x;
  int y;
  int w;
  int h;
  SensorType sensor;
  const char* title;
  const char* unit;
  int decimals;
  float lastValue;
  unsigned long lastPollMs;
};

// 5 Spalten x 2 Zeilen = 10 Kacheln (je 60x112 Pixel auf 320x240)
GaugeTile tiles[TILE_COUNT] = {
  // Reihe 1 (y = 5)
  { 4,   5,   60, 112, SENS_RPM, "", "", 0, -999, 0 },
  { 67,  5,   60, 112, SENS_RPM, "", "", 0, -999, 0 },
  { 130, 5,   60, 112, SENS_RPM, "", "", 0, -999, 0 },
  { 193, 5,   60, 112, SENS_RPM, "", "", 0, -999, 0 },
  { 256, 5,   60, 112, SENS_RPM, "", "", 0, -999, 0 },
  // Reihe 2 (y = 123)
  { 4,   123, 60, 112, SENS_RPM, "", "", 0, -999, 0 },
  { 67,  123, 60, 112, SENS_RPM, "", "", 0, -999, 0 },
  { 130, 123, 60, 112, SENS_RPM, "", "", 0, -999, 0 },
  { 193, 123, 60, 112, SENS_RPM, "", "", 0, -999, 0 },
  { 256, 123, 60, 112, SENS_RPM, "", "", 0, -999, 0 }
};

int activeTileIndex = 0;
unsigned long lastTouchTime = 0;
bool isDemoMode = (DEMO_MODE == 1);

// Cache für gemeinsamen MAP-Sensor (verhindert doppelte CAN-Abfrage für Ladedruck & Ansaugdruck)
float cachedMapKpa = 100.0;
unsigned long lastMapPollMs = 0;

// --- Variablen für den Verbindungs-Countdown ---
volatile bool countdownActive = false;
volatile int countdownSeconds = 0;
volatile int currentAttempt = 1;

// --- Onboard RGB-LED per PWM ansteuern (Low-aktiv: 255 = AUS, 0 = MAX) ---
void setRgbLed(bool r, bool g, bool b) {
  int pct = constrain(RGB_LED_BRIGHTNESS, 0, 100);
  int gPct = (r && g) ? (pct * constrain(RGB_YELLOW_GREEN_RATIO, 0, 100) / 100) : pct;

  uint8_t dutyR = 255 - map(pct, 0, 100, 0, 255);
  uint8_t dutyG = 255 - map(gPct, 0, 100, 0, 255);
  uint8_t dutyB = 255 - map(pct, 0, 100, 0, 255);

  analogWrite(RGB_LED_R, r ? dutyR : 255);
  analogWrite(RGB_LED_G, g ? dutyG : 255);
  analogWrite(RGB_LED_B, b ? dutyB : 255);
}

// --- Onboard RGB-LED anhand der Motordrehzahl schalten ---
void updateRpmLed(float rpm) {
  if (rpm <= 0) {
    setRgbLed(false, false, false);
  } else if (rpm <= RPM_LED_LOW_MAX) {
    setRgbLed(true, true, false);
  } else if (rpm <= RPM_LED_OPT_MAX) {
    setRgbLed(false, true, false);
  } else if (rpm <= RPM_LED_MID_MAX) {
    setRgbLed(true, true, false);
  } else {
    setRgbLed(true, false, false);
  }
}

// Background-Task auf Core 1 für den sichtbaren Sekunden-Zähler
void countdownTask(void *parameter) {
  int lastShownSec = -1;
  int lastShownAttempt = -1;

  while (countdownActive) {
    if (countdownSeconds != lastShownSec || currentAttempt != lastShownAttempt) {
      lastShownSec = countdownSeconds;
      lastShownAttempt = currentAttempt;

      gfx->fillRect(15, 60, 290, 55, BLACK);
      gfx->setTextSize(2);
      gfx->setTextColor(YELLOW);
      gfx->setCursor(15, 60);
      gfx->printf("Versuch %d/%d", currentAttempt, BT_CONNECT_RETRIES);

      gfx->setTextColor(CYAN);
      gfx->setCursor(15, 88);
      gfx->printf("Timeout in: %2d s", countdownSeconds);
    }

    vTaskDelay(pdMS_TO_TICKS(1000));
    if (countdownSeconds > 0) {
      countdownSeconds--;
    }
  }
  vTaskDelete(NULL);
}

// --- Start-Logo anzeigen (3 Sekunden) & Reset-Hinweis einblenden ---
void showSplashLogo() {
  gfx->fillScreen(BLACK);
  int x = (320 - LOGO_WIDTH) / 2;
  int y = (240 - LOGO_HEIGHT) / 2 - 10;
  gfx->drawBitmap(x, y, oelprinz_logo, LOGO_WIDTH, LOGO_HEIGHT, WHITE);

  gfx->setTextSize(1);
  gfx->setTextColor(LIGHTGREY);
  gfx->setCursor(64, 215);
  gfx->print("Touch tippen = Reset Anzeigewerte");

  bool resetTriggered = false;
  unsigned long startWait = millis();
  while (millis() - startWait < 3000) {
    if (!resetTriggered && bbct.getSamples(&ti) && ti.count > 0) {
      resetTriggered = true;
      prefs.begin("master2_edc16", false);
      prefs.clear();
      prefs.end();

      gfx->fillRect(0, 210, 320, 25, BLACK);
      gfx->setTextColor(YELLOW);
      gfx->setCursor(82, 215);
      gfx->print("Werkseinstellungen geladen!");
    }
    delay(20);
  }
  gfx->fillScreen(BLACK);
}

// --- Metadaten für eine einzelne Kachel aktualisieren ---
void applySensorMetadata(int i) {
  tiles[i].lastValue = -999;
  tiles[i].lastPollMs = 0;
  switch (tiles[i].sensor) {
    case SENS_RPM:         tiles[i].title = "DREHZ.";   tiles[i].unit = "U/min"; tiles[i].decimals = 0; break;
    case SENS_SPEED:       tiles[i].title = "TEMPO";    tiles[i].unit = "km/h";  tiles[i].decimals = 0; break;
    case SENS_COOLANT:     tiles[i].title = "WASSER";   tiles[i].unit = "Grad";  tiles[i].decimals = 0; break;
    case SENS_LOAD:        tiles[i].title = "LAST";     tiles[i].unit = "%";     tiles[i].decimals = 0; break;
    case SENS_BOOST_BAR:   tiles[i].title = "LADEDR.";  tiles[i].unit = "bar";   tiles[i].decimals = 1; break;
    case SENS_MAP_KPA:     tiles[i].title = "ANSAUGDR.";tiles[i].unit = "kPa";   tiles[i].decimals = 0; break;
    case SENS_INTAKE_TEMP: tiles[i].title = "LUFTTEMP"; tiles[i].unit = "Grad";  tiles[i].decimals = 0; break;
    case SENS_RAIL_BAR:    tiles[i].title = "RAILDR.";  tiles[i].unit = "bar";   tiles[i].decimals = 0; break;
    case SENS_BATTERY:     tiles[i].title = "BATTERIE"; tiles[i].unit = "Volt";  tiles[i].decimals = 1; break;
    case SENS_MAF:         tiles[i].title = "MAF";      tiles[i].unit = "g/s";   tiles[i].decimals = 1; break;
    default: break;
  }
}

// --- Gespeicherte Kachel-Belegung aus dem Flash laden (verhindert doppelte Kacheln) ---
void loadTileConfigs() {
  prefs.begin("master2_edc16", false);

  bool used[SENSOR_COUNT] = { false };
  bool hasDuplicateOrInvalid = false;

  for (int i = 0; i < TILE_COUNT; i++) {
    char key[10];
    sprintf(key, "tile_%d", i);
    int savedSensor = prefs.getInt(key, (int)DEFAULT_TILE_SENSORS[i]);

    if (savedSensor < 0 || savedSensor >= SENSOR_COUNT || used[savedSensor]) {
      hasDuplicateOrInvalid = true;
      break;
    }
    used[savedSensor] = true;
    tiles[i].sensor = (SensorType)savedSensor;
  }

  if (hasDuplicateOrInvalid) {
    for (int i = 0; i < TILE_COUNT; i++) {
      char key[10];
      sprintf(key, "tile_%d", i);
      tiles[i].sensor = DEFAULT_TILE_SENSORS[i];
      prefs.putInt(key, (int)tiles[i].sensor);
    }
  }

  for (int i = 0; i < TILE_COUNT; i++) {
    applySensorMetadata(i);
  }
  prefs.end();
}

// --- Neue Sensorwahl einer Kachel dauerhaft speichern ---
void saveTileSensor(int index, SensorType sensor) {
  prefs.begin("master2_edc16", false);
  char key[10];
  sprintf(key, "tile_%d", index);
  prefs.putInt(key, (int)sensor);
  prefs.end();
}

// --- Einzelne Kachel komplett neu zeichnen ---
void drawSingleTileFrame(int i) {
  gfx->fillRect(tiles[i].x, tiles[i].y, tiles[i].w, tiles[i].h, BLACK);
  gfx->drawRoundRect(tiles[i].x, tiles[i].y, tiles[i].w, tiles[i].h, 5, DARKGREY);
  gfx->drawFastHLine(tiles[i].x, tiles[i].y + 20, tiles[i].w, DARKGREY);

  gfx->setTextSize(1);
  gfx->setTextColor(CYAN);
  gfx->setCursor(tiles[i].x + 5, tiles[i].y + 6);
  gfx->print(tiles[i].title);

  gfx->setTextColor(LIGHTGREY);
  gfx->setCursor(tiles[i].x + 5, tiles[i].y + tiles[i].h - 14);
  gfx->print(tiles[i].unit);

  gfx->setCursor(tiles[i].x + 21, tiles[i].y + 44);
  gfx->setTextSize(1, 2);
  gfx->setTextColor(DARKGREY);
  gfx->print("---");
}

void drawDashboardLayout() {
  gfx->fillScreen(BLACK);
  for (int i = 0; i < TILE_COUNT; i++) {
    drawSingleTileFrame(i);
  }
}

void updateTile(int index, float val, uint16_t color) {
  if (tiles[index].decimals == 0 && (int)val == (int)tiles[index].lastValue) return;
  if (tiles[index].decimals > 0 && abs(val - tiles[index].lastValue) < 0.09) return;

  tiles[index].lastValue = val;

  int boxX = tiles[index].x + 2;
  int boxY = tiles[index].y + 32;
  int boxW = tiles[index].w - 4;
  int boxH = 45;

  gfx->fillRect(boxX, boxY, boxW, boxH, BLACK);

  char valStr[12];
  if (tiles[index].decimals == 0) {
    sprintf(valStr, "%d", (int)val);
  } else {
    dtostrf(val, 1, tiles[index].decimals, valStr);
  }

  int len = strlen(valStr);
  uint8_t sizeX = 1;
  uint8_t sizeY = 2;

  int textW = len * 6 * sizeX;
  int cursorX = tiles[index].x + (tiles[index].w - textW) / 2;
  int cursorY = boxY + 12;

  gfx->setTextSize(sizeX, sizeY);
  gfx->setTextColor(color);
  gfx->setCursor(cursorX, cursorY);
  gfx->print(valStr);
}

// --- Realistische Beispielwerte für den Demo-Modus (Master II 2.5 dCi 146 PS) ---
void updateDemoTile(int index) {
  float demoVal = 0;
  uint16_t color = WHITE;

  switch (tiles[index].sensor) {
    case SENS_RPM:
      demoVal = 1950;
      color = GREEN;
      updateRpmLed(demoVal);
      break;
    case SENS_SPEED:       demoVal = 92;   color = WHITE; break;
    case SENS_COOLANT:     demoVal = 86;   color = ORANGE; break;
    case SENS_LOAD:        demoVal = 54;   color = WHITE; break;
    case SENS_BOOST_BAR:   demoVal = 1.1;  color = WHITE; break;
    case SENS_MAP_KPA:     demoVal = 210;  color = WHITE; break;
    case SENS_INTAKE_TEMP: demoVal = 28;   color = WHITE; break;
    case SENS_RAIL_BAR:    demoVal = 1350; color = WHITE; break;
case SENS_BATTERY:     demoVal = 14.2; color = GREEN; break;
case SENS_MAF:         demoVal = 68.4; color = WHITE; break;
default: break;
}
updateTile(index, demoVal, color);
}
// --- Kapazitiven GT911-Touchscreen abfragen & Kacheln ohne Duplikate tauschen ---
void handleTouch() {
if (bbct.getSamples(&ti)) {
if (ti.count > 0) {
if (millis() - lastTouchTime < 300) return;
lastTouchTime = millis();
int touchX = ti.y[0];
int touchY = 240 - ti.x[0];
for (int i = 0; i < TILE_COUNT; i++) {
if (touchX >= tiles[i].x && touchX <= (tiles[i].x + tiles[i].w) &&
touchY >= tiles[i].y && touchY <= (tiles[i].y + tiles[i].h)) {
SensorType oldSensor = tiles[i].sensor;
SensorType nextSensor = (SensorType)(((int)oldSensor + 1) % SENSOR_COUNT);
int swapIndex = -1;
for (int j = 0; j < TILE_COUNT; j++) {
if (j != i && tiles[j].sensor == nextSensor) {
swapIndex = j;
break;
}
}
tiles[i].sensor = nextSensor;
applySensorMetadata(i);
saveTileSensor(i, tiles[i].sensor);
drawSingleTileFrame(i);
if (swapIndex != -1) {
tiles[swapIndex].sensor = oldSensor;
applySensorMetadata(swapIndex);
saveTileSensor(swapIndex, tiles[swapIndex].sensor);
drawSingleTileFrame(swapIndex);
}
gfx->drawRoundRect(tiles[i].x, tiles[i].y, tiles[i].w, tiles[i].h, 5, WHITE);
delay(80);
gfx->drawRoundRect(tiles[i].x, tiles[i].y, tiles[i].w, tiles[i].h, 5, DARKGREY);
break;
}
}
}
}
}
// --- Abfrageintervall je Sensor (träge Werte nur alle 3 Sekunden abfragen) ---
unsigned long getPollIntervalMs(SensorType s) {
switch (s) {
case SENS_COOLANT:
case SENS_INTAKE_TEMP:
case SENS_BATTERY:
return 3000; // Träge Werte alle 3 Sekunden
case SENS_LOAD:
case SENS_MAF:
return 500;  // Mittlere Priorität
default:
return 0;    // Sofort (RPM, Speed, Boost/MAP, Rail)
}
}
bool pollSensorForTile(int index) {
unsigned long now = millis();
unsigned long interval = getPollIntervalMs(tiles[index].sensor);
if (tiles[index].lastPollMs > 0 && (now - tiles[index].lastPollMs) < interval) {
return true;
}
float raw = 0;
float finalVal = 0;
uint16_t color = WHITE;
// MAP-Wert (PID 0x0B) gemeinsam für Ladedruck (bar) und Ansaugdruck (kPa) nutzen!
if (tiles[index].sensor == SENS_BOOST_BAR || tiles[index].sensor == SENS_MAP_KPA) {
if (now - lastMapPollMs < 120) {
if (tiles[index].sensor == SENS_BOOST_BAR) {
finalVal = (cachedMapKpa - ATMOSPHERIC_KPA) / 100.0;
if (finalVal < 0.0) finalVal = 0.0;
color = (finalVal > WARN_BOOST_HIGH) ? CYAN : WHITE;
} else {
finalVal = cachedMapKpa;
}
tiles[index].lastPollMs = now;
updateTile(index, finalVal, color);
return true;
}
raw = myELM327.manifoldPressure();
if (myELM327.nb_rx_state == ELM_SUCCESS) {
cachedMapKpa = raw;
lastMapPollMs = now;
if (tiles[index].sensor == SENS_BOOST_BAR) {
finalVal = (cachedMapKpa - ATMOSPHERIC_KPA) / 100.0;
if (finalVal < 0.0) finalVal = 0.0;
color = (finalVal > WARN_BOOST_HIGH) ? CYAN : WHITE;
} else {
finalVal = cachedMapKpa;
}
tiles[index].lastPollMs = now;
updateTile(index, finalVal, color);
return true;
} else if (myELM327.nb_rx_state != ELM_GETTING_MSG) {
tiles[index].lastPollMs = now;
return true;
}
return false;
}
switch (tiles[index].sensor) {
case SENS_RPM:
raw = myELM327.rpm();
finalVal = raw;
color = (finalVal > WARN_RPM_MAX) ? RED : GREEN;
break;
case SENS_SPEED:
raw = myELM327.kph();
finalVal = raw;
break;
case SENS_COOLANT:
raw = myELM327.engineCoolantTemp();
finalVal = raw;
color = (finalVal > WARN_COOLANT_MAX) ? RED : ORANGE;
break;
case SENS_LOAD:
raw = myELM327.engineLoad();
finalVal = raw;
color = (finalVal > WARN_LOAD_MAX) ? YELLOW : WHITE;
break;
case SENS_INTAKE_TEMP:
raw = myELM327.intakeAirTemp();
finalVal = raw;
break;
case SENS_RAIL_BAR:
raw = myELM327.fuelRailGuagePressure();
finalVal = raw / 100.0;
color = (finalVal > WARN_RAIL_HIGH) ? YELLOW : WHITE;
break;
case SENS_BATTERY:
raw = myELM327.batteryVoltage();
finalVal = raw;
color = (finalVal < WARN_BATT_MIN) ? RED : GREEN;
break;
case SENS_MAF:
raw = myELM327.mafRate();
finalVal = raw;
break;
default:
return true;
}
if (myELM327.nb_rx_state == ELM_SUCCESS) {
tiles[index].lastPollMs = now;
updateTile(index, finalVal, color);
if (tiles[index].sensor == SENS_RPM) {
updateRpmLed(finalVal);
}
return true;
} else if (myELM327.nb_rx_state != ELM_GETTING_MSG) {
tiles[index].lastPollMs = now;
return true;
}
return false;
}
void setup() {
Serial.begin(115200);
Serial.println("Starte Master II 2.5 dCi Dashboard (Bosch EDC16 CAN)...");
pinMode(RGB_LED_R, OUTPUT);
pinMode(RGB_LED_G, OUTPUT);
pinMode(RGB_LED_B, OUTPUT);
setRgbLed(false, false, false);
pinMode(TFT_BL, OUTPUT);
digitalWrite(TFT_BL, HIGH);
displaySPI.begin(TFT_SCK, TFT_MISO, TFT_MOSI);
gfx->begin(40000000);
bbct.init(TOUCH_SDA, TOUCH_SCL, TOUCH_RST, TOUCH_INT);
showSplashLogo();
loadTileConfigs();
gfx->setTextSize(2);
gfx->setTextColor(WHITE);
gfx->setCursor(15, 25);
gfx->println("Suche ELM327 BT...");
if (isDemoMode) {
gfx->setTextColor(YELLOW);
gfx->setCursor(15, 70);
gfx->println("DEMO-MODUS AKTIV");
delay(1000);
drawDashboardLayout();
return;
}
uint8_t savedMac[6] = {0};
prefs.begin("master2_edc16", true);
bool hasSavedMac = (prefs.getBytes("elm_mac", savedMac, 6) == 6);
prefs.end();
SerialBT.begin(ESP_DEVICE_NAME, true);
SerialBT.setPin(ELM_BT_PIN, 4);
bool btConnected = false;
countdownSeconds = hasSavedMac ? 4 : 12;
countdownActive = true;
xTaskCreatePinnedToCore(countdownTask, "CountdownTask", 4096, NULL, 2, NULL, 1);
for (int attempt = 1; attempt <= BT_CONNECT_RETRIES; attempt++) {
currentAttempt = attempt;
if (attempt > 1) {
SerialBT.disconnect();
vTaskDelay(pdMS_TO_TICKS(150));
}
if (hasSavedMac && attempt == 1) {
countdownSeconds = 4;
if (SerialBT.connect(savedMac)) {
btConnected = true;
break;
}
}
countdownSeconds = 12;
if (SerialBT.connect(ELM_BT_NAME)) {
btConnected = true;
break;
}
}
countdownActive = false;
vTaskDelay(pdMS_TO_TICKS(150));
gfx->fillRect(15, 60, 290, 55, BLACK);
if (!btConnected) {
gfx->setTextColor(RED);
gfx->setCursor(15, 70);
gfx->println("BT-Timeout!");
gfx->setTextColor(YELLOW);
gfx->setCursor(15, 100);
gfx->println("Starte Demo-Modus...");
delay(1200);
isDemoMode = true;
drawDashboardLayout();
return;
}
gfx->setTextColor(GREEN);
gfx->setCursor(15, 70);
gfx->println("BT OK! EDC16 CAN...");
int obdSec = OBD_TIMEOUT_MS / 1000;
bool obdOk = false;
for (int s = obdSec; s > 0; s--) {
gfx->fillRect(15, 100, 290, 25, BLACK);
gfx->setTextColor(CYAN);
gfx->setCursor(15, 100);
gfx->printf("OBD-Init: %d s", s);
if (myELM327.begin(SerialBT, false, 1000, OBD_PROTOCOL)) {
obdOk = true;
break;
}
}
if (!obdOk) {
gfx->fillRect(15, 100, 290, 55, BLACK);
gfx->setTextColor(RED);
gfx->setCursor(15, 100);
gfx->println("OBD-Timeout!");
gfx->setTextColor(YELLOW);
gfx->setCursor(15, 130);
gfx->println("Starte Demo-Modus...");
delay(1200);
isDemoMode = true;
drawDashboardLayout();
return;
}
// ELM327-Adapter für Bosch EDC16 CAN optimieren (adaptives Timing + 100ms CAN-Timeout)
myELM327.sendCommand("ATAT1");
delay(50);
myELM327.sendCommand("ATST19");
delay(50);
drawDashboardLayout();
}
void loop() {
handleTouch();
if (isDemoMode) {
static unsigned long lastDemoUpdate = 0;
if (millis() - lastDemoUpdate > 250) {
lastDemoUpdate = millis();
updateDemoTile(activeTileIndex);
activeTileIndex = (activeTileIndex + 1) % TILE_COUNT;
}
} else {
if (pollSensorForTile(activeTileIndex)) {
activeTileIndex++;
if (activeTileIndex >= TILE_COUNT) {
activeTileIndex = 0;
}
}
}
}