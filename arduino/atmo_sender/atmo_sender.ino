// Reads a BME280 and POSTs the values to the PanOpSys backend.
// Boards: Arduino Uno R4 WiFi, Arduino Nano 33 IoT

#if defined(ARDUINO_UNOR4_WIFI)
#include <WiFiS3.h>
#include <Arduino_LED_Matrix.h>
#else
#include <WiFiNINA.h>
#endif
#include <Wire.h>
#include <Adafruit_BME280.h>

#include "arduino_secrets.h"

// Set to false once the sensor is soldered
const bool USE_TEST_VALUES = false;

const uint16_t SERVER_PORT = 8080;
const unsigned long SEND_INTERVAL_MS = 10000;

Adafruit_BME280 bme;
WiFiClient client;

// Check mark: reading was stored
uint8_t ICON_OK[8][12] = {
  {0,0,0,0,0,0,0,0,0,0,0,0},
  {0,0,0,0,0,0,0,0,0,1,1,0},
  {0,0,0,0,0,0,0,0,1,1,0,0},
  {0,0,0,0,0,0,0,1,1,0,0,0},
  {0,1,1,0,0,0,1,1,0,0,0,0},
  {0,0,1,1,0,1,1,0,0,0,0,0},
  {0,0,0,1,1,1,0,0,0,0,0,0},
  {0,0,0,0,1,0,0,0,0,0,0,0}
};

// Cross: WiFi or backend problem
uint8_t ICON_NETWORK_ERROR[8][12] = {
  {0,0,1,1,0,0,0,0,1,1,0,0},
  {0,0,0,1,1,0,0,1,1,0,0,0},
  {0,0,0,0,1,1,1,1,0,0,0,0},
  {0,0,0,0,0,1,1,0,0,0,0,0},
  {0,0,0,0,0,1,1,0,0,0,0,0},
  {0,0,0,0,1,1,1,1,0,0,0,0},
  {0,0,0,1,1,0,0,1,1,0,0,0},
  {0,0,1,1,0,0,0,0,1,1,0,0}
};

// Question mark: sensor missing or implausible values
uint8_t ICON_SENSOR_ERROR[8][12] = {
  {0,0,0,0,1,1,1,1,0,0,0,0},
  {0,0,0,1,1,0,0,1,1,0,0,0},
  {0,0,0,0,0,0,0,1,1,0,0,0},
  {0,0,0,0,0,0,1,1,0,0,0,0},
  {0,0,0,0,0,1,1,0,0,0,0,0},
  {0,0,0,0,0,1,1,0,0,0,0,0},
  {0,0,0,0,0,0,0,0,0,0,0,0},
  {0,0,0,0,0,1,1,0,0,0,0,0}
};

#if defined(ARDUINO_UNOR4_WIFI)
ArduinoLEDMatrix matrix;
#endif

// Boards without a matrix only light the built-in LED on success
void showStatus(uint8_t icon[8][12]) {
#if defined(ARDUINO_UNOR4_WIFI)
  matrix.renderBitmap(icon, 8, 12);
#else
  digitalWrite(LED_BUILTIN, icon == ICON_OK ? HIGH : LOW);
#endif
}

void setup() {
  Serial.begin(115200);
#if defined(ARDUINO_UNOR4_WIFI)
  matrix.begin();
#else
  pinMode(LED_BUILTIN, OUTPUT);
#endif
  delay(2000);

  // BME280 modules use either 0x76 or 0x77
  while (!USE_TEST_VALUES && !bme.begin(0x76) && !bme.begin(0x77)) {
    Serial.println("BME280 not found, check wiring");
    showStatus(ICON_SENSOR_ERROR);
    delay(2000);
  }
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) {
    connectWifi();
  }
  if (WiFi.status() == WL_CONNECTED) {
    sendReading();
  } else {
    showStatus(ICON_NETWORK_ERROR);
  }
  delay(SEND_INTERVAL_MS);
}

void connectWifi() {
  Serial.print("Connecting to WiFi");
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  for (int i = 0; i < 20 && WiFi.status() != WL_CONNECTED; i++) {
    delay(500);
    Serial.print(".");
  }
  Serial.println(WiFi.status() == WL_CONNECTED ? " connected" : " failed");
}

void sendReading() {
  // The backend expects whole numbers: °C, hPa, %
  long temp = USE_TEST_VALUES ? random(18, 26) : lround(bme.readTemperature());
  long pressure = USE_TEST_VALUES ? random(1000, 1025) : lround(bme.readPressure() / 100.0F);
  long humidity = USE_TEST_VALUES ? random(40, 60) : lround(bme.readHumidity());

  char body[80];
  snprintf(body, sizeof(body), "{\"temp\":%ld,\"pressure\":%ld,\"humidity\":%ld}",
           temp, pressure, humidity);
  Serial.println(body);

  if (!client.connect(SERVER_HOST, SERVER_PORT)) {
    Serial.println("Backend not reachable");
    showStatus(ICON_NETWORK_ERROR);
    return;
  }

  client.println("POST /atmo HTTP/1.1");
  client.print("Host: ");
  client.println(SERVER_HOST);
  client.println("Content-Type: application/json");
  client.print("Content-Length: ");
  client.println(strlen(body));
  client.println("Connection: close");
  client.println();
  client.print(body);

  // Print the status line, e.g. "HTTP/1.1 200"
  unsigned long start = millis();
  while (!client.available() && millis() - start < 5000) delay(10);
  String status = client.available() ? client.readStringUntil('\n') : String("No response");
  Serial.println(status);
  client.stop();

  if (status.indexOf(" 200") >= 0) {
    showStatus(ICON_OK);
  } else if (status.indexOf(" 422") >= 0) {
    showStatus(ICON_SENSOR_ERROR);
  } else {
    showStatus(ICON_NETWORK_ERROR);
  }
}
