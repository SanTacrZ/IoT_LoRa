/**
 * @file    config.h
 * @brief   Archivo de configuracion central del proyecto IoT Secure Sender.
 * @details Contiene todos los parametros que deben ajustarse segun el entorno
 *          de ejecucion: credenciales WiFi, URL del servidor receptor, y las
 *          claves criptograficas utilizadas para el cifrado AES-128-CBC y la
 *          firma HMAC-SHA256. Estas claves DEBEN coincidir exactamente con las
 *          definidas en el servidor Python (server.py) para que el descifrado
 *          funcione correctamente.
 *
 *          IMPORTANTE: Este es el UNICO archivo que debe modificarse el dia
 *          del examen para adaptarse a las credenciales de la red local y a
 *          la direccion IP del servidor asignado.
 */

#pragma once  /* Guardia de inclusion: evita inclusion multiple de este archivo header */

/* ================================================================
 *  SECCION: IDENTIFICACION DEL DISPOSITIVO
 *  El ID es el codigo de estudiante del participante (mandatorio).
 * ================================================================ */
#define DEVICE_ID       "298603"    /* Codigo del participante (trama JSON) */

/* ================================================================
 *  SECCION: CONFIGURACION DEL RADIO LORA
 *  El end device transmite los paquetes al colector LoRa, que es
 *  quien finalmente hace POST al servidor en la nube (/data).
 *  Los paquetes de cifrado e integridad viajan SEPARADOS porque
 *  juntos exceden el tamaño maximo aceptado por el colector.
 * ================================================================ */
#define LORA_FREQ_HZ        915E6   /* Frecuencia del radio: 915 MHz */
#define LORA_SF             10      /* Spreading Factor (10: mayor alcance) */
#define LORA_SBW_KHZ        125E3   /* Ancho de banda del canal: 125 kHz */
#define LORA_SYNC_WORD      0x34    /* Palabra de sincronizacion (red del colector) */
#define LORA_TX_POWER       17      /* Potencia de transmision en dBm */
#define LORA_PKT_GAP_MS     300     /* Pausa entre paquetes LoRa consecutivos */

/* ================================================================
 *  SECCION: HTTP (OPCIONAL / DEPURACION)
 *  Si USE_HTTP_DEBUG = 1, ademas de LoRa se envia la trama base
 *  por HTTP al servidor. En produccion (via colector) dejar en 0.
 * ================================================================ */
#define USE_HTTP_DEBUG  1
#define SERVER_URL      "http://98.87.132.69/data"  /* Endpoint del colector/servidor */

/* ================================================================
 *  SECCION: CREDENCIALES DE RED WiFi
 *  Descripcion: Configuracion de conexion a la red inalambrica local.
 *  La red UPBWiFi es una red abierta (sin contrasena), por lo que
 *  el campo WIFI_PASSWORD se deja vacio. Si la red requiriera
 *  autenticacion, se colocaria la contrasena entre comillas.
 * ================================================================ */
#define WIFI_SSID       "UPBWiFi"   /* Nombre (SSID) de la red WiFi a la que se conecta el ESP32 */
#define WIFI_PASSWORD   ""          /* Contrasena de la red WiFi; cadena vacia = red abierta */

/* ================================================================
 *  SECCION: URL DEL SERVIDOR RECEPTOR
 *  (Ya definida arriba junto a USE_HTTP_DEBUG: POST http://98.87.132.69/data)
 * ================================================================ */

/* ================================================================
 *  SECCION: CLAVES CRIPTOGRAFICAS
 *  Descripcion: Tres conjuntos de bytes que forman la base del
 *  sistema de seguridad del proyecto:
 *
 *  1. AES_KEY  (16 bytes)  -> Clave privada para cifrado AES-128-CBC.
 *  2. AES_IV   (16 bytes)  -> Vector de inicializacion para modo CBC.
 *  3. HMAC_KEY (32 bytes)  -> Clave secreta para firma HMAC-SHA256.
 *
 *  Todas las claves son definidas como arreglos estaticos const,
 *  lo que garantiza que:
 *  - Se almacenan en memoria flash (no RAM).
 *  - No pueden ser modificadas en tiempo de ejecucion.
 *  - Son accesibles desde cualquier archivo que incluya config.h.
 *
 *  NOTA: El IV en AES-CBC es necesario para asegurar que dos
 *  cifrados del mismo plaintext produzcan ciphertexts diferentes.
 * ================================================================ */

/**
 * @brief Clave de cifrado AES-128 (128 bits = 16 bytes).
 * @details Algoritmo: AES en modo CBC (Cipher Block Chaining).
 *          Debe coincidir exactamente con la clave definida en
 *          server.py para que el servidor pueda descifrar los datos.
 */
static const uint8_t AES_KEY[16] = {
    0x2B, 0x7E, 0x15, 0x16, 0x28, 0xAE, 0xD2, 0xA6,  /* Bytes 0-7: bloque de 64 bits */
    0xAB, 0xF7, 0x15, 0x88, 0x09, 0xCF, 0x4F, 0x3C   /* Bytes 8-15: bloque de 64 bits */
};

/**
 * @brief Vector de inicializacion (IV) para AES-CBC (128 bits = 16 bytes).
 * @details En modo CBC, cada bloque de plaintext se XOR con el bloque
 *          anterior de ciphertext antes de cifrarse. El IV proporciona
 *          el "bloque anterior" para el primer bloque.
 *          Secuencia secuencial simple para fines academicos.
 */
static const uint8_t AES_IV[16] = {
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,  /* Bytes 0-7: secuencia incremental */
    0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F   /* Bytes 8-15: secuencia incremental */
};

/**
 * @brief Clave secreta para firma HMAC-SHA256 (256 bits = 32 bytes).
 * @details HMAC (Hash-based Message Authentication Code) genera una
 *          firma digital que garantiza:
 *          - Integridad: los datos no fueron modificados en transito.
 *          - Autenticacion: los datos provienen de quien conoce la clave.
 *          La longitud de 32 bytes es la recomendada para SHA-256.
 */
static const uint8_t HMAC_KEY[32] = {
    0x60, 0x3D, 0xEB, 0x10, 0x15, 0xCA, 0x71, 0xBE,  /* Bytes 0-7 */
    0x2B, 0x73, 0xAE, 0xF0, 0x85, 0x7D, 0x77, 0x81,  /* Bytes 8-15 */
    0x1F, 0x35, 0x2C, 0x07, 0x3B, 0x61, 0x08, 0xD7,  /* Bytes 16-23 */
    0x2D, 0x98, 0x10, 0xA3, 0x09, 0x14, 0xDF, 0xF4   /* Bytes 24-31 */
};
