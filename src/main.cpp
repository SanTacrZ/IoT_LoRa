/**
 * @file    main.cpp
 * @brief   Firmware principal del dispositivo IoT End Device (T-Beam + HDC1080).
 * @details Implementa una maquina de estados finitos (FSM) que cada 10 segundos:
 *            STATE_INIT -> STATE_LORA_INIT -> STATE_CHIRP -> STATE_PRUNNING
 *            -> STATE_BUNDLING -> STATE_SEND_CIFRADO -> STATE_SEND_INTEGRIDAD
 *            -> STATE_DISPLAY -> STATE_SLEEP -> (repetir)
 *
 *          Conceptos del examen:
 *            - CHIRP:      proceso de toma de medidas (3 muestras HDC1080 + GPS).
 *            - PRUNNING:   consolidacion de la medida (promedio de 3 muestras,
 *                          respetando el tiempo de recuperacion del sensor).
 *            - BUNDLING:   conformacion de los datos (trama JSON mandatoria).
 *            - Envio:      dos paquetes LoRa SEPARADOS (bonificacion):
 *                            Paquete 1: campoCifrado   (AES-128-CBC en Base64)
 *                            Paquete 2: campoIntegridad (HMAC-SHA256 en hex)
 *                          Se separan porque juntos no caben en el paquete
 *                          LoRa que recibe el colector.
 *
 *          Hardware: TTGO T-Beam (SX1278) + HDC1080 (I2C 0x40) + GPS L76K.
 */

/* ================================================================
 *  INCLUSION DE CABECERAS
 * ================================================================ */
#include <Wire.h>                   /* I2C: HDC1080 y display OLED */
#include <WiFi.h>                   /* WiFi: conexion al servidor HTTP */
#include <HTTPClient.h>             /* HTTP: POST de la trama al servidor */
#include "LoRaBoards.h"             /* Init de hardware T-Beam (PMU, display, GPS, SPI) */
#include <ClosedCube_HDC1080.h>     /* Driver del sensor de temperatura HDC1080 */
#include <TinyGPSPlus.h>            /* Parser NMEA del GPS */
#include <LoRa.h>                   /* Driver LoRa del radio SX1278 */
#include <esp_sleep.h>              /* API de deep sleep del ESP32 */
#include "config.h"                 /* Config: ID, WiFi, servidor, claves AES/HMAC */
#include "crypto.h"                 /* Cifrado AES-128-CBC y firma HMAC-SHA256 */

/* ================================================================
 *  CONSTANTES DE TIEMPO Y MUESTREO
 * ================================================================ */
#define SLEEP_TIME_US           (10000000ULL)  /* Ciclo de 10 segundos (deep sleep) */
#define PRUNNING_SAMPLES        3              /* Minimo 3 muestras por medida */
#define HDC1080_RECOVERY_MS     20             /* Recuperacion del sensor entre lecturas
                                                  (conversion max 14-bit = 16.5 ms) */
#define GPS_READ_TIMEOUT_MS     2000           /* Ventana de lectura del GPS (2 s) */
#define JSON_BUF_SIZE           320            /* Buffer para tramas JSON */

/**
 * @brief Enumeracion de estados de la maquina de estados finitos.
 */
enum DeviceState {
    STATE_INIT,            /* Preparacion del ciclo */
    STATE_LORA_INIT,       /* Inicializacion del radio LoRa */
    STATE_CHIRP,           /* Toma de medidas: 3 muestras de temperatura + GPS */
    STATE_PRUNNING,        /* Consolidacion: promedio de las muestras */
    STATE_BUNDLING,        /* Conformacion de la trama JSON + cifrado/firma */
    STATE_SEND_CIFRADO,    /* Envio LoRa del paquete 1: campoCifrado */
    STATE_SEND_INTEGRIDAD, /* Envio LoRa del paquete 2: campoIntegridad */
    STATE_DISPLAY,         /* Resumen en pantalla OLED */
    STATE_SLEEP            /* Deep sleep de 10 segundos */
};

DeviceState currentState = STATE_INIT;   /* Estado actual de la FSM */

RTC_DATA_ATTR int counter = 0;           /* Contador de ciclos (persiste en deep sleep) */

/* --- Variables compartidas entre estados de la FSM --- */
TinyGPSPlus gps;                         /* Parser GPS */
ClosedCube_HDC1080 hdc;                  /* Sensor de temperatura */

float samples[PRUNNING_SAMPLES];         /* Buffer de muestras (CHIRP -> PRUNNING) */
float prunnedTemp = 0.0;                 /* Temperatura consolidada (PRUNNING) */
double latPos = 0.0;                     /* Latitud GPS (BUNDLING) */
double lonPos = 0.0;                     /* Longitud GPS (BUNDLING) */
String cipherB64 = "";                   /* campoCifrado del paquete 1 */
String integrityHex = "";                /* campoIntegridad del paquete 2 */

/**
 * @brief Transmite un paquete LoRa y espera LORA_PKT_GAP_MS antes de soltar el canal.
 * @param[in] packet  Texto JSON a transmitir al colector.
 */
void loraSendPacket(const String &packet) {
    Serial.printf("[LoRa TX %u B] %s\n", packet.length(), packet.c_str());

    LoRa.beginPacket();                  /* Iniciar paquete LoRa */
    LoRa.print(packet);                  /* Cargar el JSON completo en el FIFO */
    LoRa.endPacket();                    /* TX bloqueante hasta terminar la transmision */

    delay(LORA_PKT_GAP_MS);              /* Respetar gap antes del siguiente paquete */
}

/**
 * @brief Envia la trama JSON completa al servidor del profesor via HTTP POST.
 * @param[in] json  Trama JSON completa (campoCifrado + campoIntegridad).
 * @return          Codigo HTTP de respuesta (o -1 en error de conexion).
 */
int httpSendTrama(const String &json) {
    if (WiFi.status() != WL_CONNECTED) {          /* Sin WiFi: no hay envio posible */
        Serial.println("[HTTP] Sin WiFi: envio abortado");
        return -1;
    }

    HTTPClient http;
    http.begin(SERVER_URL);                       /* URL del servidor (config.h) */
    http.addHeader("Content-Type", "application/json");
    http.setTimeout(5000);                        /* Timeout de 5 s */

    Serial.printf("[HTTP POST %u B -> %s] %s\n",
                  json.length(), SERVER_URL, json.c_str());

    int code = http.POST(json);                   /* POST bloqueante */
    Serial.printf("[HTTP] Respuesta: %d\n", code);

    http.end();                                   /* Liberar recursos de la conexion */
    return code;
}

/**
 * @brief Conecta al WiFi definido en config.h (llamar una vez en setup).
 * @return true si la conexion fue exitosa dentro del timeout.
 */
bool connectWiFi() {
#if USE_HTTP_DEBUG
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    Serial.printf("Conectando a WiFi \"%s\"", WIFI_SSID);

    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) {
        delay(500);
        Serial.print(".");
    }

    if (WiFi.status() == WL_CONNECTED) {
        Serial.printf("\nWiFi OK: %s\n", WiFi.localIP().toString().c_str());
        return true;
    }
    Serial.println("\nWiFi FAILED (el envio LoRa continua igual)");
    return false;
#else
    return false;
#endif
}

/**
 * @brief Inicializacion unica: hardware, sensor y banner.
 */
void setup()
{
    setupBoards();            /* SPI, I2C, GPS, PMU, display, LED */
    delay(1500);              /* Estabilizacion del modulo GPS e I2C */

    Serial.println("IoT End Device - CHIRP/PRUNNING/BUNDLING");
    Serial.printf("ID del participante: %s\n", DEVICE_ID);

    hdc.begin(0x40);          /* HDC1080 en direccion I2C 0x40 */
    connectWiFi();            /* WiFi para POST al servidor (si USE_HTTP_DEBUG=1) */
}

/**
 * @brief FSM ciclica: cada invocacion de loop() ejecuta UN estado.
 */
void loop()
{
    switch (currentState) {

        /* ============================================================
         *  ESTADO: INIT
         * ============================================================ */
        case STATE_INIT:
            Serial.println("=== STATE: INIT ===");
            Serial.printf("Ciclo #%d\n", counter);
            currentState = STATE_LORA_INIT;
            break;

        /* ============================================================
         *  ESTADO: LORA_INIT
         *  Configura el radio SX1278 con los parametros del colector.
         * ============================================================ */
        case STATE_LORA_INIT:
            Serial.println("=== STATE: LORA_INIT ===");

            /* Mapear el SPI al bus del radio LoRa del T-Beam */
            SPI.begin(RADIO_SCLK_PIN, RADIO_MISO_PIN, RADIO_MOSI_PIN, RADIO_CS_PIN);
            LoRa.setPins(RADIO_CS_PIN, RADIO_RST_PIN, RADIO_DIO0_PIN);

            if (!LoRa.begin(LORA_FREQ_HZ)) {
                Serial.println("LoRa init FAILED (reintento en el proximo ciclo)");
                /* Continuar: se reintentara en el siguiente ciclo de 10 s */
            } else {
                LoRa.setSpreadingFactor(LORA_SF);        /* SF del enlace */
                LoRa.setSignalBandwidth(LORA_SBW_KHZ);   /* BW del canal */
                LoRa.setSyncWord(LORA_SYNC_WORD);        /* Red del colector */
                LoRa.setTxPower(LORA_TX_POWER);          /* Potencia de TX */
                Serial.println("LoRa OK (TX listo)");
            }

            currentState = STATE_CHIRP;
            break;

        /* ============================================================
         *  ESTADO: CHIRP (toma de medidas)
         *  Lee PRUNNING_SAMPLES muestras del HDC1080 respetando su
         *  tiempo de conversion (HDC1080_RECOVERY_MS entre lecturas)
         *  y en paralelo alimenta el parser GPS.
         * ============================================================ */
        case STATE_CHIRP: {
            Serial.println("=== STATE: CHIRP ===");

            /* Ventana GPS de 2 s: se aprovecha para no bloquear el fix */
            uint32_t t0 = millis();
            while (millis() - t0 < GPS_READ_TIMEOUT_MS) {
                while (SerialGPS.available()) {
                    gps.encode(SerialGPS.read());
                }
            }

            /* Toma de 3 muestras con recovery time del sensor */
            for (int i = 0; i < PRUNNING_SAMPLES; i++) {
                samples[i] = hdc.readTemperature();
                Serial.printf("  muestra[%d] = %.2f C\n", i, samples[i]);
                delay(HDC1080_RECOVERY_MS);   /* Respetar conversion del HDC1080 */
            }

            currentState = STATE_PRUNNING;
            break;
        }

        /* ============================================================
         *  ESTADO: PRUNNING (consolidacion)
         *  Promedia las 3 muestras descartando valores no fisicos
         *  (fuera de -40..85 C, rango del HDC1080).
         * ============================================================ */
        case STATE_PRUNNING: {
            Serial.println("=== STATE: PRUNNING ===");

            float suma = 0.0;
            int validas = 0;

            for (int i = 0; i < PRUNNING_SAMPLES; i++) {
                if (samples[i] > -40.0 && samples[i] < 85.0) {  /* Filtro de rango */
                    suma += samples[i];
                    validas++;
                }
            }

            prunnedTemp = (validas > 0) ? (suma / validas) : 0.0;  /* Promedio */

            Serial.printf("  muestras validas: %d/%d -> temp = %.2f C\n",
                          validas, PRUNNING_SAMPLES, prunnedTemp);

            currentState = STATE_BUNDLING;
            break;
        }

        /* ============================================================
         *  ESTADO: BUNDLING (conformacion de datos)
         *  1. Construye el payload plano "id|temp|lat|lon".
         *  2. Cifra (AES-128-CBC -> Base64)  = campoCifrado.
         *  3. Firma el Base64 (HMAC-SHA256 hex) = campoIntegridad.
         * ============================================================ */
        case STATE_BUNDLING: {
            Serial.println("=== STATE: BUNDLING ===");

            /* Posicion GPS (por defecto UPB si no hay fix) */
            latPos = gps.location.isValid() ? gps.location.lat() : 6.245259;
            lonPos = gps.location.isValid() ? gps.location.lng() : -75.596510;

            /* Payload plano que se cifra y firma */
            char plain[96];
            snprintf(plain, sizeof(plain), "%s|%.2f|%.6f|%.6f",
                     DEVICE_ID, prunnedTemp, latPos, lonPos);
            Serial.printf("  payload plano: %s\n", plain);

            /* Cifrado y firma SEPARADOS para los 2 paquetes LoRa */
            cipherB64   = encryptToB64(plain, strlen(plain), AES_KEY, AES_IV);
            integrityHex = signB64(cipherB64, HMAC_KEY, 32);

            Serial.printf("  campoCifrado   (%u B)\n", cipherB64.length());
            Serial.printf("  campoIntegridad (%u B)\n", integrityHex.length());

#if USE_HTTP_DEBUG
            /* Envio HTTP directo al servidor del profesor en 2 POSTs
             * SEPARADOS (mismo formato de los 2 paquetes LoRa):
             *   POST 1: trama base con SOLO campoCifrado diligenciado
             *   POST 2: trama corta con SOLO campoIntegridad diligenciada */

            /* --- POST 1: campoCifrado (privacidad) --- */
            char tramaCifrado[JSON_BUF_SIZE];
            snprintf(tramaCifrado, sizeof(tramaCifrado),
                     "{\"id\":\"%s\",\"lat\":%.6f,\"lon\":%.6f,\"temperatura\":%.2f,"
                     "\"metadata\":{\"campoCifrado\":\"%s\",\"campoIntegridad\":\"\"}}",
                     DEVICE_ID, latPos, lonPos, prunnedTemp, cipherB64.c_str());
            int code1 = httpSendTrama(String(tramaCifrado));
            delay(300);   /* Gap entre POSTs consecutivos */

            /* --- POST 2: campoIntegridad (integridad) --- */
            char tramaIntegridad[JSON_BUF_SIZE];
            snprintf(tramaIntegridad, sizeof(tramaIntegridad),
                     "{\"id\":\"%s\",\"metadata\":{\"campoCifrado\":\"\","
                     "\"campoIntegridad\":\"%s\"}}",
                     DEVICE_ID, integrityHex.c_str());
            int code2 = httpSendTrama(String(tramaIntegridad));

            Serial.printf("[HTTP] Resumen: campoCifrado=%d, campoIntegridad=%d\n",
                          code1, code2);
#endif

            currentState = STATE_SEND_CIFRADO;
            break;
        }

        /* ============================================================
         *  ESTADO: SEND_CIFRADO (paquete LoRa 1 de 2)
         *  Trama base con metadata diligenciada SOLO en campoCifrado.
         * ============================================================ */
        case STATE_SEND_CIFRADO: {
            Serial.println("=== STATE: SEND_CIFRADO ===");

            char pkt[JSON_BUF_SIZE];
            snprintf(pkt, sizeof(pkt),
                     "{\"id\":\"%s\",\"lat\":%.6f,\"lon\":%.6f,\"temperatura\":%.2f,"
                     "\"metadata\":{\"campoCifrado\":\"%s\",\"campoIntegridad\":\"\"}}",
                     DEVICE_ID, latPos, lonPos, prunnedTemp, cipherB64.c_str());

            loraSendPacket(String(pkt));

            currentState = STATE_SEND_INTEGRIDAD;
            break;
        }

        /* ============================================================
         *  ESTADO: SEND_INTEGRIDAD (paquete LoRa 2 de 2)
         *  Trama corta SOLO con campoIntegridad: cabe completo en el
         *  paquete LoRa del colector.
         * ============================================================ */
        case STATE_SEND_INTEGRIDAD: {
            Serial.println("=== STATE: SEND_INTEGRIDAD ===");

            char pkt[JSON_BUF_SIZE];
            snprintf(pkt, sizeof(pkt),
                     "{\"id\":\"%s\",\"metadata\":{\"campoCifrado\":\"\","
                     "\"campoIntegridad\":\"%s\"}}",
                     DEVICE_ID, integrityHex.c_str());

            loraSendPacket(String(pkt));

            currentState = STATE_DISPLAY;
            break;
        }

        /* ============================================================
         *  ESTADO: DISPLAY
         * ============================================================ */
        case STATE_DISPLAY: {
            Serial.println("=== STATE: DISPLAY ===");

            if (u8g2) {
                char buf[48];
                u8g2->clearBuffer();
                u8g2->drawStr(0, 12, "TX LoRa: 2 paquetes");

                snprintf(buf, sizeof(buf), "#%d %.1fC", counter, prunnedTemp);
                u8g2->drawStr(0, 30, buf);

                if (gps.location.isValid()) {
                    snprintf(buf, sizeof(buf), "%.5f %.5f",
                             gps.location.lat(), gps.location.lng());
                    u8g2->drawStr(0, 48, buf);
                } else {
                    u8g2->drawStr(0, 48, "GPS sin fix");
                }

                u8g2->sendBuffer();
            }

            currentState = STATE_SLEEP;
            break;
        }

        /* ============================================================
         *  ESTADO: SLEEP (10 s y repite el ciclo)
         * ============================================================ */
        case STATE_SLEEP:
            Serial.println("=== STATE: SLEEP (10s) ===");
            Serial.flush();

            esp_sleep_enable_timer_wakeup(SLEEP_TIME_US);
            esp_deep_sleep_start();
            break;   /* Nunca se alcanza */
    }
}
