# CampusWatt: Arduino IDE and ESP32 dashboard

The Arduino sketch runs on an ESP32 DevKit V1 and hosts the dashboard on the ESP32 itself. It does not need a cloud service or a running computer. The controller keeps reading the PIR and LDR and controlling the loads if Wi-Fi clients disconnect.

This setup is for **one classroom room**. The room name, energy history, and cost are stored on this ESP32. A separate ESP32 and meter would be needed to independently monitor another room.

## What it includes

- Automatic light control from PIR occupancy and LDR brightness, with an eight-second vacancy delay.
- Automatic fan control from PIR occupancy.
- INA219 voltage/current/power readings, accumulated watt-hours, daily records for up to seven days, and an estimated cost at the configured tariff. Values are available only when the INA219 is connected and reading correctly.
- An SSD1306 OLED summary.
- Abnormal-use alert when power or current stays above its configured limit for three sensor samples. The dashboard can acknowledge the alert.
- Web controls for AUTO or manual light/fan operation. Manual settings remain until AUTO is selected.
- Room name, tariff, LDR threshold/direction, and alert-limit settings saved in ESP32 non-volatile storage.
- A local Wi-Fi access point and captive-portal DNS/HTTP handling. The ESP32 serves the dashboard from its flash; no separate web server is needed.

## Arduino IDE setup and upload

1. Install the Espressif **esp32** board package through Arduino IDE Boards Manager.
2. In Library Manager, install **Adafruit GFX Library**, **Adafruit SSD1306**, and **Adafruit INA219**. `DNSServer`, `WebServer`, `WiFi`, and `Preferences` are included with the ESP32 board package.
3. Open `arduino/CampusWatt/CampusWatt.ino` in Arduino IDE.
4. Select **Tools → Board → esp32 → DOIT ESP32 DEVKIT V1** (or a compatible **ESP32 Dev Module** entry), then choose the ESP32's COM port.
5. Click **Upload**. If upload remains at “Connecting…”, hold the board's **BOOT** button until writing begins.
6. Open Serial Monitor at **115200 baud**. Startup prints the AP name, password, and dashboard address.

## Connect to the dashboard

1. On a phone or computer, join Wi-Fi **CampusWatt-Classroom**. The example password in the sketch is **CampusWatt1**; change `AP_PASSWORD` before sharing the prototype.
2. The ESP32 runs a captive-portal DNS service and redirects HTTP requests to the dashboard. A phone may open its sign-in/captive-network window automatically. If it does not, open **http://192.168.4.1/** in a browser.
3. If the phone says the network has no internet, choose the option to stay connected. This access point is local-only; it does not provide internet.

Captive-portal popups depend on the phone/computer operating system. The fixed local address above is the fallback and works while connected to this ESP32 access point.

## Pin map

| ESP32 pin | Connection |
| --- | --- |
| GPIO21 | INA219 SDA and OLED SDA |
| GPIO22 | INA219 SCL and OLED SCL |
| GPIO27 | PIR OUT |
| GPIO34 | LDR AO (analog) |
| GPIO35 | LDR DO (optional comparator output; input only) |
| GPIO25 | Light MOSFET module PWM |
| GPIO26 | Fan MOSFET module PWM |
| 3V3 | INA219 logic VCC; PIR/LDR/OLED VCC only when supported by that module |
| GND | Shared low-voltage ground; MOSFET PWM-side GND |

![CampusWatt circuit diagram](docs/circuit.svg)

The INA219 and OLED share the I²C bus. The INA219 must be in series with the low-voltage load supply to measure the loads. It will not measure anything if it is only connected to SDA/SCL and logic power.

Both loads use separate MOSFET modules. For the pictured `+ / LOAD / −` module style, connect each module's `PWM` input to its GPIO, its PWM-side `GND` to ESP32 GND, and its screw-terminal `+` to the metered positive bus. Connect the load positive to `+`, load negative to `LOAD`, and the module screw-terminal `−` to the DC supply negative. The load negative must not go directly to ground or it will bypass the MOSFET. Match the supply voltage and current to the load and check the MOSFET board's minimum voltage and 3.3 V control-signal ratings before powering it; board variants differ.

## Settings and operation

- The current sketch defaults to **AO higher in darkness**, matching the behavior you reported. Check the AO value in bright and dark conditions, choose the correct direction in the dashboard, and set the threshold between those readings.
- If a load's dashboard state says ON but its driver does not switch, select its actual input polarity in dashboard settings. The pictured MOSFET PWM input is normally active HIGH, so choose **HIGH input** for the light output and fan output if that matches your module. The page shows commanded GPIO state; it cannot sense whether a physical load actually turned on.
- The dashboard starts in AUTO. In AUTO, the light MOSFET is on only while the room is occupied and dark; the fan MOSFET is on while occupied. Use the controls to switch to manual mode; press AUTO to resume sensor control.
- The dashboard's browser supplies the ESP32's local date/time. The ESP32 keeps time and stores daily watt-hour totals in NVS; after a long power-off, the browser syncs the clock again when the dashboard is opened.
- Estimated cost is `energy in Wh × configured rate in ₹/kWh ÷ 1000`. For example, at ₹8/kWh, **0.01 Wh costs ₹0.00008**, so the dashboard now shows six decimal places instead of rounding it to ₹0.00. (Wh is energy; W/h is a different unit.)
- The alert limits are adjustable on the dashboard. The alert needs three consecutive samples over the selected power or current limit.

## Wokwi note

`main/main.c` and `wokwi.toml` are the separate ESP-IDF/Wokwi sensor-and-output simulation project. The complete hosted dashboard and energy-history features are in the Arduino sketch above. Wokwi's current diagram does not emulate a phone joining the ESP32 access point or a physical INA219 measurement.

## Low-voltage safety

Keep the ESP32 GPIO signals at or below **3.3 V**. GPIO34 and GPIO35 are input-only and have no internal pull-up/down resistors. Use a low-voltage DC supply rated for the relay, MOSFET, fan, and loads, with a shared ground where required. Do not connect this prototype directly to mains electricity; have a teacher or qualified adult check the wiring before powering it.
