# Renault Master II 2.5 dCi (146 HP) – ESP32 OBD2 Touch Dashboard

🇩🇪 **[Deutsch (README.md)](README.md)** | 🇬🇧 **English (README_EN.md)**

A compact real-time OBD2 auxiliary gauge based on an **ESP32-2432S032C** (3.2" IPS display with capacitive GT911 touchscreen) designed for the **Renault Master II Phase 3 (2.5 dCi, 146 HP / 107 kW, engine code G9U 632, model year 2008)** equipped with a **Bosch EDC16** engine control unit.

The dashboard connects wirelessly via Bluetooth Classic to a standard **ELM327 OBD2 adapter** and displays 10 vehicle parameters simultaneously in a 5×2 tile grid.

---

## ✨ Features

- **10 Real-Time Sensors in a 5×2 Grid:**
  1. **RPM** (`DREHZ.`) – Engine speed (`rpm`)
  2. **SPEED** (`TEMPO`) – Vehicle speed (`km/h`)
  3. **COOLANT** (`WASSER`) – Coolant temperature (`°C`)
  4. **LOAD** (`LAST`) – Calculated engine load (`%`)
  5. **BOOST** (`LADEDR.`) – Relative boost pressure (`bar`, calculated from MAP sensor)
  6. **MAP** (`ANSAUGDR.`) – Absolute intake manifold pressure (`kPa`)
  7. **IAT** (`LUFTTEMP`) – Intake air temperature (`°C`)
  8. **RAIL** (`RAILDR.`) – Common-rail fuel pressure (`bar`)
  9. **BATTERY** (`BATTERIE`) – System voltage (`Volts`)
  10. **MAF** (`MAF`) – Mass air flow sensor (`g/s`)
- **Interactive Touch Tile Swapping:** Tapping a tile cycles to the next sensor and automatically swaps it with its previous position (preventing duplicate tiles). The custom layout is permanently saved in flash memory (`Preferences`).
- **Factory Reset via Boot Touch:** Tapping the screen while the 3-second boot logo is displayed resets the tile layout back to default.
- **Prioritized High-Speed Polling:** Fast-changing values (RPM, boost, rail pressure, speed) are polled immediately, while slow-changing values (coolant, intake air temperature, voltage) are queried every 3 seconds. MAP data is cached and shared between boost and intake pressure.
- **Onboard RGB LED as Shift Light / RPM Indicator:**
  - `≤ 1300 rpm`: Yellow (lugging / low RPM)
  - `1301 – 2200 rpm`: Green (optimal torque window)
  - `2201 – 2900 rpm`: Yellow (elevated RPM)
  - `> 2900 rpm`: Red (shift up)
- **Automatic Demo Mode:** If no ELM327 adapter is found or CAN initialization fails, the display automatically switches to a demo mode with realistic sample values.

---

## 🛠️ Hardware Requirements

1. **Display Board:** `ESP32-2432S032C` (3.2-inch ST7789 IPS 320×240, capacitive GT911 touchscreen, onboard RGB LED)
2. **OBD2 Adapter:** Bluetooth Classic ELM327 adapter (e.g., `OBDII` with PIN `1234` or `0000`; an adapter with a genuine PIC18F25K80 chip is recommended)
3. **Vehicle:** Renault Master II (late 2006 onwards / Phase 3) with **Bosch EDC16** (`ISO 15765-4 CAN, 11-bit, 500 kBaud`)
   - *OBD2 Port Location:* To the left below the steering wheel, behind the fuse box cover.

### Pinout (`ESP32-2432S032C`)

| Component | Function | GPIO |
| :--- | :--- | :--- |
| **Display (ST789)** | Backlight (`TFT_BL`) | `27` |
| | Data/Command (`TFT_DC`) | `2` |
| | Chip Select (`TFT_CS`) | `15` |
| | SPI Clock (`TFT_SCK`) | `14` |
| | SPI MOSI (`TFT_MOSI`) | `13` |
| | SPI MISO (`TFT_MISO`) | `12` |
| **Touch (GT911)** | I2C SDA (`TOUCH_SDA`) | `33` |
| | I2C SCL (`TOUCH_SCL`) | `32` |
| | Reset (`TOUCH_RST`) | `25` |
| | Interrupt (`TOUCH_INT`) | `21` |
| **Onboard RGB LED** | Red (`RGB_LED_R`, active-low) | `4` |
| | Green (`RGB_LED_G`, active-low) | `16` |
| | Blue (`RGB_LED_B`, active-low) | `17` |

---

## 📦 Required Arduino Libraries

Install the following libraries via the **Arduino Library Manager**:

1. **GFX Library for Arduino** (`Arduino_GFX_Library` by Moon On Our Nation)
2. **bb_captouch** (by Larry Bank – for the capacitive GT911 touchscreen)
3. **ELMduino** (by PowerBroker2 – for ELM327 OBD2 communication)

*(Note: `SPI.h`, `Preferences.h`, and `BluetoothSerial.h` are already included in the ESP32 board package.)*

---

## ⚙️ Installation & Configuration

1. Clone the repository or download it as a ZIP file, then open `master2_obd2_dashboard.ino` in the **Arduino IDE**.
2. Select **`ESP32 Dev Module`** as your board in the Arduino IDE.
   - **Partition Scheme:** Select `Huge APP (3MB No OTA/1MB SPIFFS)` (essential due to `BluetoothSerial` + graphics library memory usage).
3. Edit **`config.h`** if needed:
   - Adjust `ELM_BT_NAME` & `ELM_BT_PIN` to match your Bluetooth adapter.
   - Set `DEMO_MODE` to `1` to test the display on your desk without a vehicle.
   - Fine-tune warning thresholds (`WARN_RPM_MAX`, `WARN_BOOST_HIGH`, `WARN_RAIL_HIGH`, `WARN_COOLANT_MAX`) if desired.
4. Compile the sketch and upload it to the ESP32 board.

---

## 📁 File Structure

- `master2_obd2_dashboard.ino` – Main sketch (Bluetooth connection, CAN polling, UI rendering, touch logic, LED control)
- `config.h` – Hardware pins, Bluetooth parameters, sensor list, and warning thresholds for the 2.5 dCi (G9U 632)
- `logo.h` – Monochrome bitmap (`200×88 px`) for the splash screen

---

## ⚠️ Disclaimer

This project is intended solely for informational and diagnostic purposes. Use on public roads is at your own risk. Ensure that the display does not obstruct your field of vision and does not distract you while driving.
