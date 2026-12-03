# Upload CampusWatt with Arduino IDE

This folder contains source code for Arduino IDE. Arduino IDE compiles it on your computer and uploads the resulting program to the ESP32 over USB; no ESP-IDF build is needed for this upload path.

## Files

- Open `arduino/CampusWatt/CampusWatt.ino` in Arduino IDE.

## Arduino IDE setup

1. Install the Espressif **esp32** board package in Boards Manager if it is not already installed.
2. In Library Manager, install **Adafruit GFX Library**, **Adafruit SSD1306**, and **Adafruit INA219**.
3. Open `arduino/CampusWatt/CampusWatt.ino`.
4. Select **Tools → Board → esp32 → DOIT ESP32 DEVKIT V1** (a compatible ESP32 Dev Module selection also works for many DevKit V1 boards).
5. Select the COM port for the ESP32, then click **Upload**. If upload waits at “Connecting…”, hold the board's **BOOT** button until writing starts.
6. Open Serial Monitor at **115200 baud** to see sensor readings and status.

## Pin map used by the sketch

| ESP32 pin | Connection |
| --- | --- |
| GPIO21 | INA219 SDA and OLED SDA |
| GPIO22 | INA219 SCL and OLED SCL |
| GPIO27 | PIR OUT |
| GPIO34 | LDR AO (analog) |
| GPIO35 | LDR DO (optional digital threshold output) |
| GPIO25 | Relay module IN |
| GPIO26 | MOSFET module IN/SIG |

The sketch uses GPIO21/22 for both I²C devices. It shows voltage/current/power from the INA219 when that sensor is detected, and continues the motion/light control if the INA219 or OLED is absent.

## Settings to check for your modules

- `LDR_DARK_THRESHOLD` and `LDR_DARK_IS_LOW`: compare the GPIO34 readings in bright and dark conditions in Serial Monitor, then set the threshold between those readings. Some LDR modules make AO rise in darkness; others make it fall.
- `RELAY_ACTIVE_LOW`: most relay boards switch on with a LOW input. Change this to `false` if your relay board switches on with HIGH.
- The controller turns the relay/light on only when motion is present (or was seen within the last eight seconds) and the room is dark. It turns the fan MOSFET on while occupied.
- GPIO35 is input-only on the ESP32 and is used only to report the optional LDR DO level. Do not use it as an output.

## Low-voltage wiring notes

Use the agreed low-voltage DC wiring only. Keep all grounds common, power each module only within its rated voltage, and make sure ESP32 input signals never exceed 3.3 V. GPIO34 and GPIO35 have no internal pull-up/down resistors. Do not connect this prototype directly to mains power; have a teacher or qualified adult check the wiring before powering the loads.
