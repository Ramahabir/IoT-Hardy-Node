/**
 * IoT Agriculture — Sensor Node  (FIXED)
 * Hardware : ESP32 + DHT22 + Soil Moisture sensor (analog)
 *
 * Fixes vs previous version:
 *  - Manufacturer data now explicitly includes the 2-byte company ID
 *    prefix (required by BLE spec; the ESP32 library does NOT add it
 *    automatically).
 *  - Added Serial prints so you can confirm advertising is happening.
 *  - Advertising starts immediately in setup() with placeholder values,
 *    so the center node can already see this device before the first
 *    sensor read.
 *
 * BLE manufacturer-data layout (9 bytes total):
 *   [0-1]  Company ID  0xFF 0xFF  (little-endian)
 *   [2]    Node ID     uint8
 *   [3-4]  Temp×100    int16  big-endian  (e.g. 2753 = 27.53 °C)
 *   [5-6]  Hum×100     int16  big-endian
 *   [7-8]  Soil raw    uint16 big-endian  (ADC 0-4095)
 *
 * Libraries:
 *   DHT sensor library  (Adafruit)
 *   Adafruit Unified Sensor
 *   ESP32 BLE Arduino   (bundled with ESP32 board package)
 */

#include <Arduino.h>
#include <BLEDevice.h>
#include <BLEAdvertising.h>
#include <DHT.h>

// ── Configuration ──────────────────────────────────────────────────────────────
#define NODE_ID          3        // Unique per node: 1, 2, 3 …
#define DHT_PIN          18
#define DHT_TYPE         DHT22
#define SOIL_PIN         36       // Must be ADC1 pin (GPIO 32-39)
#define SEND_INTERVAL_MS 500      // 500 ms

// Company ID embedded in manufacturer data (2 bytes, little-endian)
// 0xFFFF is the "test / not registered" company ID — fine for local use
#define COMPANY_ID_LO  0xFF
#define COMPANY_ID_HI  0xFF
// ──────────────────────────────────────────────────────────────────────────────

DHT dht(DHT_PIN, DHT_TYPE);
BLEAdvertising* pAdvertising;

void startAdvertising(uint8_t nodeId, float tempC, float humidity, uint16_t soilRaw) {
  int16_t tempEnc = (int16_t)(tempC    * 100.0f);
  int16_t humEnc  = (int16_t)(humidity * 100.0f);

  // 9 bytes: 2-byte company ID + 7-byte payload
  uint8_t mfData[9] = {
    COMPANY_ID_LO, COMPANY_ID_HI,                          // [0-1] company ID
    nodeId,                                                  // [2]   node ID
    (uint8_t)(tempEnc >> 8), (uint8_t)(tempEnc & 0xFF),    // [3-4] temperature
    (uint8_t)(humEnc  >> 8), (uint8_t)(humEnc  & 0xFF),    // [5-6] humidity
    (uint8_t)(soilRaw >> 8), (uint8_t)(soilRaw & 0xFF)     // [7-8] soil
  };

  BLEAdvertisementData advData;
  advData.setManufacturerData(std::string((char*)mfData, sizeof(mfData)));
  // NOTE: not setting a name here — name goes in scan response,
  // which requires active scan on the receiver. Using manufacturer
  // data filtering instead is more reliable.

  pAdvertising->stop();
  pAdvertising->setAdvertisementData(advData);
  pAdvertising->start();

  Serial.printf("[Node %d] Advertising — T:%.2f°C  H:%.2f%%  Soil:%d\n",
                nodeId, tempC, humidity, soilRaw);
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.printf("\n=== Sensor Node %d starting ===\n", NODE_ID);

  dht.begin();

  BLEDevice::init("");   // Empty name — identification is via manufacturer data
  pAdvertising = BLEDevice::getAdvertising();
  pAdvertising->setMinInterval(160);  // ×0.625 ms = 100 ms
  pAdvertising->setMaxInterval(320);  // ×0.625 ms = 200 ms

  // Start advertising immediately with zeros so the center sees us right away
  startAdvertising(NODE_ID, 0.0f, 0.0f, 0);
}

void loop() {
  static unsigned long lastSend = millis();  // offset so first read is immediate

  if (millis() - lastSend >= SEND_INTERVAL_MS) {
    lastSend = millis();

    float humidity = dht.readHumidity();
    float tempC    = dht.readTemperature();

    if (isnan(humidity) || isnan(tempC)) {
      Serial.println("[ERROR] DHT read failed — retrying next cycle.");
      return;
    }

    uint16_t soilRaw = (uint16_t)analogRead(SOIL_PIN);

    startAdvertising(NODE_ID, tempC, humidity, soilRaw);
  }
}
