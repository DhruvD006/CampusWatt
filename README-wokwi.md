# CampusWatt Wokwi simulation

This is the first ESP-IDF simulation project for the ESP32 DevKit V1 pin map.

## Run from VS Code

1. Open the `CampusWatt` folder in VS Code.
2. Use the ESP-IDF extension to build the project with target `esp32`.
3. Open `diagram.json` and choose **Wokwi: Start Simulator** from the Command Palette.

The firmware reads PIR motion on GPIO27, photoresistor AO on GPIO34, and optional DO on GPIO35. It waits eight seconds after the last motion before marking the model room vacant. GPIO25 switches the relay and GPIO26 drives a fan-state indicator.

## Simulation model notes

Wokwi includes models for the ESP32 DevKit V1, PIR, photoresistor, SSD1306 OLED, relay module, and LEDs. The INA219 is shown as a labeled note because Wokwi does not provide a built-in INA219 part. Its live I²C power readings are not simulated in this first version. The blue LED represents the MOSFET-controlled fan state because Wokwi does not provide the exact MOSFET module and small DC fan as a built-in pair.

The display and I²C wires are included in the diagram. This initial firmware does not yet drive the OLED or read an INA219 model.
