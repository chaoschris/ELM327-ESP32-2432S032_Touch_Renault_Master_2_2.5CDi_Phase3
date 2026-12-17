# Renault Master II 2.5 dCi (146 PS) – ESP32 OBD2 Touch-Dashboard

🇩🇪 **Deutsch (README.md)** | 🇬🇧 **[English (README_EN.md)](README_EN.md)**

Ein kompaktes Echtzeit-OBD2-Zusatzinstrument auf Basis eines **ESP32-2432S032C** (3,2" IPS-Display mit kapazitivem GT911-Touchscreen) für den **Renault Master II Phase 3 (2.5 dCi, 146 PS / 107 kW, Motorcode G9U 632, Baujahr 2008)** mit **Bosch EDC16**-Motorsteuergerät.

Das Dashboard verbindet sich kabellos über Bluetooth Classic mit einem handelsüblichen **ELM327-OBD2-Adapter** und zeigt 10 Fahrzeugwerte gleichzeitig im 5×2-Kachelraster an.

---

## ✨ Funktionen

- **10 Echtzeit-Sensoren im 5×2-Raster:**
  1. **DREHZ.** – Motordrehzahl (`U/min`)
  2. **TEMPO** – Fahrzeuggeschwindigkeit (`km/h`)
  3. **WASSER** – Kühlmitteltemperatur (`°C`)
  4. **LAST** – Berechnete Motorlast (`%`)
  5. **LADEDR.** – Relativer Ladedruck (`bar`, aus MAP-Sensor berechnet)
  6. **ANSAUGDR.** – Absoluter Saugrohrdruck (`kPa`)
  7. **LUFTTEMP** – Ansauglufttemperatur (`°C`)
  8. **RAILDR.** – Common-Rail-Kraftstoffdruck (`bar`)
  9. **BATTERIE** – Bordspannung (`Volt`)
  10. **MAF** – Luftmassenmesser (`g/s`)
- **Interaktiver Kachel-Tausch per Touch:** Ein Antippen einer Kachel wechselt zum nächsten Sensor und tauscht ihn automatisch mit der bisherigen Position (keine doppelten Kacheln). Die Anordnung wird dauerhaft im Flash (`Preferences`) gespeichert.
- **Werkseinstellungen per Start-Touch:** Wird während des 3-sekündigen Startlogos auf das Display getippt, wird die Kachel-Belegung auf den Auslieferungszustand zurückgesetzt.
- **Priorisiertes High-Speed-Polling:** Schnelle Werte (Drehzahl, Ladedruck, Raildruck, Geschwindigkeit) werden sofort abgefragt, träge Werte (Kühlwasser, Ansaugluft, Spannung) nur alle 3 Sekunden. MAP-Daten werden für Ladedruck und Ansaugdruck gemeinsam gecacht.
- **Onboard-RGB-LED als Schaltblitz / Drehzahlindikator:**
  - `≤ 1300 U/min`: Gelb (untertourig)
  - `1301 – 2200 U/min`: Grün (optimales Drehmomentfenster)
  - `2201 – 2900 U/min`: Gelb (erhöhte Drehzahl)
  - `> 2900 U/min`: Rot (Hochschalten)
- **Automatischer Demo-Modus:** Wird kein ELM327-Adapter gefunden oder schlägt die CAN-Initialisierung fehl, wechselt das Display automatisch in einen Demo-Modus mit realistischen Beispielwerten.

---

## 🛠️ Hardware-Voraussetzungen

1. **Display-Board:** `ESP32-2432S032C` (3,2 Zoll ST7789 IPS 320×240, kapazitiver GT911-Touchscreen, Onboard-RGB-LED)
2. **OBD2-Adapter:** Bluetooth Classic ELM327-Adapter (z. B. `OBDII` mit PIN `1234` oder `0000`, empfohlen wird ein Adapter mit echtem PIC18F25K80-Chip)
3. **Fahrzeug:** Renault Master II (ab Ende 2006 / Phase 3) mit **Bosch EDC16** (`ISO 15765-4 CAN, 11 Bit, 500 kBaud`)
   - *Einbauort OBD2-Buchse:* Links unterhalb des Lenkrads hinter der Abdeckung des Sicherungskastens.

### Pin-Belegung (`ESP32-2432S032C`)

| Komponente | Funktion | GPIO |
| :--- | :--- | :--- |
| **Display (ST7789)** | Backlight (`TFT_BL`) | `27` |
| | Data/Command (`TFT_DC`) | `2` |
| | Chip Select (`TFT_CS`) | `15` |
| | SPI Clock (`TFT_SCK`) | `14` |
| | SPI MOSI (`TFT_MOSI`) | `13` |
| | SPI MISO (`TFT_MISO`) | `12` |
| **Touch (GT911)** | I2C SDA (`TOUCH_SDA`) | `33` |
| | I2C SCL (`TOUCH_SCL`) | `32` |
| | Reset (`TOUCH_RST`) | `25` |
| | Interrupt (`TOUCH_INT`) | `21` |
| **Onboard RGB-LED** | Rot (`RGB_LED_R`, Low-aktiv) | `4` |
| | Grün (`RGB_LED_G`, Low-aktiv) | `16` |
| | Blau (`RGB_LED_B`, Low-aktiv) | `17` |

---

## 📦 Benötigte Arduino-Bibliotheken

Installiere folgende Bibliotheken über den **Arduino Library Manager**:

1. **GFX Library for Arduino** (`Arduino_GFX_Library` von Moon On Our Nation)
2. **bb_captouch** (von Larry Bank – für den kapazitiven GT911-Touchscreen)
3. **ELMduino** (von PowerBroker2 – für die ELM327-OBD2-Kommunikation)

*(Hinweis: `SPI.h`, `Preferences.h` und `BluetoothSerial.h` sind bereits im ESP32-Boardpaket enthalten.)*

---

## ⚙️ Installation & Konfiguration

1. Repository klonen oder als ZIP herunterladen und die Datei `master2_obd2_dashboard.ino` in der **Arduino IDE** öffnen.
2. In der Arduino IDE als Board **`ESP32 Dev Module`** auswählen.
   - **Partition Scheme:** `Huge APP (3MB No OTA/1MB SPIFFS)` auswählen (wichtig wegen `BluetoothSerial` + Grafik-Bibliothek).
3. Datei **`config.h`** bei Bedarf anpassen:
   - `ELM_BT_NAME` & `ELM_BT_PIN` an deinen Bluetooth-Adapter anpassen.
   - `DEMO_MODE` auf `1` setzen, um das Display ohne Fahrzeug auf dem Schreibtisch zu testen.
   - Warnschwellen (`WARN_RPM_MAX`, `WARN_BOOST_HIGH`, `WARN_RAIL_HIGH`, `WARN_COOLANT_MAX`) bei Bedarf feinjustieren.
4. Sketch kompilieren und auf das ESP32-Board hochladen.

---

## 📁 Dateistruktur

- `master2_obd2_dashboard.ino` – Hauptprogramm (Bluetooth-Verbindung, CAN-Polling, UI-Rendering, Touch-Logik, LED-Steuerung)
- `config.h` – Hardware-Pins, Bluetooth-Parameter, Sensor-Liste und Warnschwellenwerte für den 2.5 dCi (G9U 632)
- `logo.h` – Monochrom-Bitmap (`200×88 px`) für den Startbildschirm

---

## ⚠️ Haftungsausschluss

Dieses Projekt dient ausschließlich zu Informations- und Diagnosezwecken. Die Nutzung im öffentlichen Straßenverkehr erfolgt auf eigene Gefahr. Achte darauf, dass das Display das Sichtfeld nicht einschränkt und während der Fahrt nicht ablenkt.
