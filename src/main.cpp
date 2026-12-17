#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SH110X.h>

// YD ESP32-S3 N16R8 + 1.3in SH1106 128x64 I2C OLED
// OLED: SDA=GPIO8, SCL/SCK=GPIO18, VCC=3V3, GND=GND
// Test button: GPIO38 to GND (INPUT_PULLUP)

static constexpr int OLED_SDA = 8;
static constexpr int OLED_SCL = 18;
static constexpr int TEST_BUTTON = 38;

Adafruit_SH1106G display(128, 64, &Wire, -1);
uint8_t oledAddress = 0;
bool displayReady = false;
uint32_t buttonCount = 0;
uint8_t page = 0;
bool previousButton = HIGH;
uint32_t lastDebounce = 0;

void drawPage() {
  if (!displayReady) return;
  display.clearDisplay();
  display.setTextColor(SH110X_WHITE);
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println("NOVA OLED TEST");
  display.drawLine(0, 11, 127, 11, SH110X_WHITE);
  if (page == 0) {
    display.setTextSize(2);
    display.setCursor(0, 19);
    display.println("OLED OK!");
    display.setTextSize(1);
    display.setCursor(0, 47);
    display.println("SH1106 128x64");
  } else if (page == 1) {
    display.setCursor(0, 19);
    display.println("I2C address:");
    display.setTextSize(2);
    display.setCursor(0, 32);
    display.printf("0x%02X", oledAddress);
  } else {
    display.setCursor(0, 19);
    display.println("Button GPIO38:");
    display.setTextSize(2);
    display.setCursor(0, 32);
    display.printf("%lu", (unsigned long)buttonCount);
  }
  display.display();
}

void setup() {
  Serial.begin(115200);
  delay(400);
  pinMode(TEST_BUTTON, INPUT_PULLUP);
  Serial.println();
  Serial.println("=== NOVA OLED DIAGNOSTIC ===");
  Serial.printf("I2C pins: SDA=%d, SCL=%d\n", OLED_SDA, OLED_SCL);

  Wire.begin(OLED_SDA, OLED_SCL);
  Wire.setClock(100000);
  delay(100);

  Serial.println("Scanning I2C addresses 0x08-0x77...");
  for (uint8_t address = 0x08; address <= 0x77; address++) {
    Wire.beginTransmission(address);
    uint8_t error = Wire.endTransmission();
    if (error == 0) {
      Serial.printf("I2C device found: 0x%02X\n", address);
      if (address == 0x3C || address == 0x3D) oledAddress = address;
    }
  }

  if (oledAddress == 0) {
    Serial.println("RESULT: No SH1106 OLED at 0x3C or 0x3D.");
    Serial.println("Check power, ground, SDA/SCL continuity and module.");
    return;
  }

  Serial.printf("Starting SH1106 at 0x%02X...\n", oledAddress);
  displayReady = display.begin(oledAddress, true);
  Serial.printf("SH1106 begin: %s\n", displayReady ? "SUCCESS" : "FAILED");
  if (displayReady) {
    display.clearDisplay();
    display.setTextColor(SH110X_WHITE);
    display.setTextSize(2);
    display.setCursor(0, 12);
    display.println("NOVA");
    display.setTextSize(1);
    display.setCursor(0, 38);
    display.println("OLED TEST READY");
    display.display();
    delay(1200);
    drawPage();
    Serial.println("RESULT: OLED TEST READY. Tap GPIO38 to change pages.");
  }
}

void loop() {
  bool current = digitalRead(TEST_BUTTON);
  if (previousButton == HIGH && current == LOW && millis() - lastDebounce > 180) {
    lastDebounce = millis();
    buttonCount++;
    page = (page + 1) % 3;
    Serial.printf("Button press #%lu, page=%u\n", (unsigned long)buttonCount, page);
    if (displayReady) drawPage();
  }
  previousButton = current;
  delay(5);
}
