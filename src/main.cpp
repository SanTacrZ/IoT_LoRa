#include <Wire.h>
#include "LoRaBoards.h"
#include <ClosedCube_HDC1080.h>
#include <TinyGPSPlus.h>
#include <esp_sleep.h>
#include "config.h"
#include "crypto.h"

// --- WiFi + HTTP ---
#include <WiFi.h>
#include <HTTPClient.h>

#define SLEEP_TIME_US               (10000000ULL)
#define GPS_READ_TIMEOUT_MS         2000

enum DeviceState {
    STATE_INIT,
    STATE_CONNECT_WIFI,
    STATE_READ_SENSORS,
    STATE_SEND,
    STATE_DISPLAY,
    STATE_SLEEP
};

DeviceState currentState = STATE_INIT;

RTC_DATA_ATTR int counter = 0;
TinyGPSPlus gps;
ClosedCube_HDC1080 hdc;

void setup()
{
    setupBoards();
    delay(1500);

    Serial.println("IoT Secure Sender");

    // GPS init comentado (descomentar cuando este listo)
    // if (beginGPS()) {
    //     Serial.println("GPS OK");
    // } else {
    //     Serial.println("GPS not found");
    // }

    hdc.begin(0x40);
}

void loop()
{
    switch (currentState) {

        case STATE_INIT:
            Serial.println("=== STATE: INIT ===");
            Serial.printf("Counter: %d\n", counter);
            currentState = STATE_CONNECT_WIFI;
            break;

        case STATE_CONNECT_WIFI: {
            Serial.println("=== STATE: CONNECT_WIFI ===");
            WiFi.mode(WIFI_STA);
            if (strlen(WIFI_PASSWORD) > 0) {
                WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
            } else {
                WiFi.begin(WIFI_SSID);
            }
            uint32_t start = millis();
            while (WiFi.status() != WL_CONNECTED && millis() - start < 10000) {
                delay(500);
                Serial.print(".");
            }
            if (WiFi.status() == WL_CONNECTED) {
                Serial.printf("\nWiFi OK! IP: %s\n", WiFi.localIP().toString().c_str());
            } else {
                Serial.println("\nWiFi failed");
            }
            currentState = STATE_READ_SENSORS;
            break;
        }

        case STATE_READ_SENSORS: {
            Serial.println("=== STATE: READ_SENSORS ===");
            uint32_t start = millis();
            while (millis() - start < GPS_READ_TIMEOUT_MS) {
                while (SerialGPS.available()) {
                    gps.encode(SerialGPS.read());
                }
            }
            Serial.printf("GPS valid: %s\n", gps.location.isValid() ? "yes" : "no");
            currentState = STATE_SEND;
            break;
        }

        case STATE_SEND: {
            Serial.println("=== STATE: SEND ===");
            float temperature = hdc.readTemperature();

            char payload[128];
            snprintf(payload, sizeof(payload),
                     "%d|%.2f|%.6f|%.6f|%.1f",
                     counter,
                     temperature,
                     gps.location.isValid() ? gps.location.lat() : 0.0,
                     gps.location.isValid() ? gps.location.lng() : 0.0,
                     gps.altitude.isValid() ? gps.altitude.meters() : 0.0);

            String secure = encryptAndSign(payload, strlen(payload),
                                           AES_KEY, AES_IV, HMAC_KEY, 32);
            Serial.print("Encrypted packet #");
            Serial.println(counter);
            Serial.println(secure);

            // --- HTTP POST al servidor ---
            HTTPClient http;
            http.begin(SERVER_URL);
            http.addHeader("Content-Type", "text/plain");
            http.setTimeout(5000);
            int httpCode = http.POST(secure);
            if (httpCode > 0) {
                Serial.printf("HTTP %d\n", httpCode);
            } else {
                Serial.println("HTTP POST failed");
            }
            http.end();
            WiFi.disconnect(true);

            counter++;
            currentState = STATE_DISPLAY;
            break;
        }

        case STATE_DISPLAY: {
            Serial.println("=== STATE: DISPLAY ===");
            Serial.println("Data encrypted and ready");

            if (u8g2) {
                float temperature = hdc.readTemperature();
                char buf[256];
                u8g2->clearBuffer();
                u8g2->drawStr(0, 12, "TX Secure: OK!");
                snprintf(buf, sizeof(buf), "#%d %.1fC", counter, temperature);
                u8g2->drawStr(0, 30, buf);
                if (gps.location.isValid()) {
                    snprintf(buf, sizeof(buf), "%.5f %.5f", gps.location.lat(), gps.location.lng());
                    u8g2->drawStr(0, 48, buf);
                }
                u8g2->sendBuffer();
            }
            currentState = STATE_SLEEP;
            break;
        }

        case STATE_SLEEP:
            Serial.println("=== STATE: SLEEP ===");
            Serial.println("Deep sleep 10s...");
            Serial.flush();
            esp_sleep_enable_timer_wakeup(SLEEP_TIME_US);
            esp_deep_sleep_start();
            break;
    }
}
