#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Adafruit_INA219.h>

// CampusWatt for ESP32 DevKit V1 (ESP-WROOM-32)
// Install these Arduino IDE libraries:
//   Adafruit GFX Library, Adafruit SSD1306, Adafruit INA219

constexpr uint8_t PIN_I2C_SDA = 21;
constexpr uint8_t PIN_I2C_SCL = 22;
constexpr uint8_t PIN_PIR = 27;
constexpr uint8_t PIN_LDR_AO = 34;
constexpr uint8_t PIN_LDR_DO = 35;  // Optional comparator output; input only.
constexpr uint8_t PIN_RELAY = 25;
constexpr uint8_t PIN_FAN_MOSFET = 26;

// Tune this after watching LDR_AO in Serial Monitor in both bright and dark conditions.
constexpr int LDR_DARK_THRESHOLD = 2200;
constexpr bool LDR_DARK_IS_LOW = true;  // Set false if your module's AO rises in darkness.
constexpr bool RELAY_ACTIVE_LOW = true; // Common relay modules are active-low; change if needed.
constexpr unsigned long VACANCY_DELAY_MS = 8000;
constexpr unsigned long UPDATE_INTERVAL_MS = 500;

constexpr int OLED_WIDTH = 128;
constexpr int OLED_HEIGHT = 64;
Adafruit_SSD1306 display(OLED_WIDTH, OLED_HEIGHT, &Wire, -1);
Adafruit_INA219 ina219;

bool oledAvailable = false;
bool ina219Available = false;
unsigned long lastMotionMs = 0;
unsigned long lastUpdateMs = 0;

void setRelay(bool on) {
  digitalWrite(PIN_RELAY, (on == RELAY_ACTIVE_LOW) ? LOW : HIGH);
}

bool isDark(int lightRaw) {
  return LDR_DARK_IS_LOW ? (lightRaw < LDR_DARK_THRESHOLD)
                         : (lightRaw > LDR_DARK_THRESHOLD);
}

void updateDisplay(bool occupied, bool dark, int lightRaw,
                   float busVoltage, float currentMa, float powerMw) {
  if (!oledAvailable) return;

  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println(F("CampusWatt"));
  display.print(F("Room: "));
  display.println(occupied ? F("OCCUPIED") : F("VACANT"));
  display.print(F("Light: "));
  display.print(dark ? F("DARK") : F("BRIGHT"));
  display.print(F(" AO="));
  display.println(lightRaw);
  display.print(F("Light relay: "));
  display.println((occupied && dark) ? F("ON") : F("OFF"));
  display.print(F("Fan MOSFET: "));
  display.println(occupied ? F("ON") : F("OFF"));

  if (ina219Available) {
    display.print(F("Bus: "));
    display.print(busVoltage, 2);
    display.println(F(" V"));
    display.print(F("I="));
    display.print(currentMa, 1);
    display.print(F("mA P="));
    display.print(powerMw, 0);
    display.println(F("mW"));
  } else {
    display.println(F("INA219 not found"));
  }
  display.display();
}

void setup() {
  Serial.begin(115200);
  delay(200);

  pinMode(PIN_PIR, INPUT);
  pinMode(PIN_LDR_DO, INPUT);
  // Set safe levels before switching the pins to outputs.
  digitalWrite(PIN_RELAY, RELAY_ACTIVE_LOW ? HIGH : LOW);
  digitalWrite(PIN_FAN_MOSFET, LOW);
  pinMode(PIN_RELAY, OUTPUT);
  pinMode(PIN_FAN_MOSFET, OUTPUT);
  analogReadResolution(12); // ESP32 ADC readings: 0..4095.

  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  oledAvailable = display.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  ina219Available = ina219.begin();

  Serial.println(F("CampusWatt started. Loads are OFF until motion is detected."));
  Serial.println(F("Set the LDR threshold/direction and relay polarity for your modules."));
  Serial.printf("OLED: %s | INA219: %s\n",
                oledAvailable ? "found" : "not found",
                ina219Available ? "found" : "not found");
}

void loop() {
  const unsigned long now = millis();
  if (now - lastUpdateMs < UPDATE_INTERVAL_MS) return;
  lastUpdateMs = now;

  const bool motionNow = digitalRead(PIN_PIR) == HIGH;
  if (motionNow) lastMotionMs = now;

  const bool occupied = motionNow ||
      (lastMotionMs != 0 && (now - lastMotionMs < VACANCY_DELAY_MS));
  const int lightRaw = analogRead(PIN_LDR_AO);
  const bool dark = isDark(lightRaw);
  const bool lightOn = occupied && dark;
  const bool fanOn = occupied;

  setRelay(lightOn);
  digitalWrite(PIN_FAN_MOSFET, fanOn ? HIGH : LOW);

  float busVoltage = 0.0f;
  float currentMa = 0.0f;
  float powerMw = 0.0f;
  if (ina219Available) {
    busVoltage = ina219.getBusVoltage_V();
    currentMa = ina219.getCurrent_mA();
    powerMw = ina219.getPower_mW();
  }

  const int ldrDigital = digitalRead(PIN_LDR_DO);
  Serial.printf("PIR=%d occupied=%d LDR_AO=%d LDR_DO=%d dark=%d light=%d fan=%d",
                motionNow, occupied, lightRaw, ldrDigital, dark, lightOn, fanOn);
  if (ina219Available) {
    Serial.printf(" bus=%.2fV current=%.1fmA power=%.1fmW",
                  busVoltage, currentMa, powerMw);
  } else {
    Serial.print(F(" INA219=not-found"));
  }
  Serial.println();

  updateDisplay(occupied, dark, lightRaw, busVoltage, currentMa, powerMw);
}
