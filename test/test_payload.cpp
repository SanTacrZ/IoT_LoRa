/**
 * @file    test_payload.cpp
 * @brief   Suite de tests unitarios para el formato de payload y funciones criptograficas.
 * @details Utiliza el framework Unity (integrado en PlatformIO) para validar:
 *
 *          1. Formato del payload:
 *             - Estructura correcta "counter|temp|lat|lng|alt"
 *             - Comportamiento con GPS invalido (valores en 0.0)
 *             - Presencia del campo de altitud
 *
 *          2. Funciones criptograficas:
 *             - El cifrado produce texto diferente al original
 *             - Roundtrip completo: cifrar -> descifrar = texto original
 *             - Entradas diferentes producen salidas diferentes
 *             - Deteccion de manipulacion del HMAC
 *             - Fallo con clave HMAC incorrecta
 *
 *          Este archivo se ejecuta directamente en el ESP32 como
 *          programa de prueba via PlatformIO.
 *
 *          Ejecutar: pio test -e ttgo-t-beam
 */

/* ================================================================
 *  INCLUSION DE CABECERAS
 * ================================================================ */
#include <unity.h>          /* Framework de tests unitarios para Arduino/ESP32 */
#include <cstdio>           /* C stdlib: snprintf para formateo de strings */
#include <cstring>          /* C stdlib: strlen, memset, strstr para manipulacion de strings */
#include "../src/crypto.h"  /* Modulo criptografico del proyecto (AES + HMAC) */

/* ================================================================
 *  CLAVES DE PRUEBA (identicas a config.h)
 *  Se duplican aqui para que los tests sean independientes de config.h
 *  y puedan ejecutarse en cualquier entorno.
 * ================================================================ */

/**
 * @brief Clave AES-128 de prueba (16 bytes).
 */
static const uint8_t TEST_AES_KEY[16] = {
    0x2B, 0x7E, 0x15, 0x16, 0x28, 0xAE, 0xD2, 0xA6,  /* Bytes 0-7 */
    0xAB, 0xF7, 0x15, 0x88, 0x09, 0xCF, 0x4F, 0x3C   /* Bytes 8-15 */
};

/**
 * @brief IV de prueba para AES-CBC (16 bytes).
 */
static const uint8_t TEST_AES_IV[16] = {
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,  /* Bytes 0-7 */
    0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F   /* Bytes 8-15 */
};

/**
 * @brief Clave HMAC-SHA256 de prueba (32 bytes).
 */
static const uint8_t TEST_HMAC_KEY[32] = {
    0x60, 0x3D, 0xEB, 0x10, 0x15, 0xCA, 0x71, 0xBE,  /* Bytes 0-7 */
    0x2B, 0x73, 0xAE, 0xF0, 0x85, 0x7D, 0x77, 0x81,  /* Bytes 8-15 */
    0x1F, 0x35, 0x2C, 0x07, 0x3B, 0x61, 0x08, 0xD7,  /* Bytes 16-23 */
    0x2D, 0x98, 0x10, 0xA3, 0x09, 0x14, 0xDF, 0xF4   /* Bytes 24-31 */
};

/* ================================================================
 *  FUNCION AUXILIAR: formatPayload
 *  Replica la logica de formateo del payload en main.cpp.
 *  Permite probar el formato sin depender del hardware.
 * ================================================================ */

/**
 * @brief Formatea un payload plano como string delimitado por '|'.
 * @param[out] buf         Buffer de salida para el payload formateado.
 * @param[in]  len         Tamano maximo del buffer.
 * @param[in]  counter     Numero de secuencia del paquete.
 * @param[in]  temperature Temperatura en grados Celsius.
 * @param[in]  gpsValid    Indica si el GPS tiene fix valido.
 * @param[in]  lat         Latitud GPS (se usa solo si gpsValid es true).
 * @param[in]  lng         Longitud GPS (se usa solo si gpsValid es true).
 * @param[in]  alt         Altitud en metros (se usa solo si gpsValid es true).
 *
 * @details Si gpsValid es false, lat/lng/alt se reemplazan por 0.0.
 *          Formato resultante: "counter|temp.2f|lat.6f|lng.6f|alt.1f"
 *          Ejemplo: "0|25.50|19.432601|-99.133209|1505.0"
 */
void formatPayload(char *buf, size_t len, int counter,
                   float temperature, bool gpsValid,
                   double lat, double lng, double alt)
{
    snprintf(buf, len, "%d|%.2f|%.6f|%.6f|%.1f",
             counter,                                        /* Numero secuencial */
             temperature,                                    /* Temperatura (2 decimales) */
             gpsValid ? lat : 0.0,                           /* Latitud (6 decimales o 0.0) */
             gpsValid ? lng : 0.0,                           /* Longitud (6 decimales o 0.0) */
             gpsValid ? alt : 0.0);                          /* Altitud (1 decimal o 0.0) */
}

/* ================================================================
 *  TESTS: FORMATO DEL PAYLOAD
 *  Verifican que el payload se genere correctamente segun las
 *  especificaciones del protocolo.
 * ================================================================ */

/**
 * @brief Test: formato basico del payload con GPS valido.
 * @details Verifica que todos los campos aparezcan en el orden correcto:
 *          "counter|temperatura|latitud|longitud|altitud"
 *          con la precision decimal especificada.
 */
void test_payload_format_basic(void)
{
    char payload[128];  /* Buffer para el payload formateado */

    /* Formatear payload con datos conocidos */
    formatPayload(payload, sizeof(payload), 0, 25.50, true, 19.432601, -99.133209, 1505.0);

    /* Verificar que el resultado sea exactamente el esperado */
    TEST_ASSERT_EQUAL_STRING("0|25.50|19.432601|-99.133209|1505.0", payload);
}

/**
 * @brief Test: GPS invalido genera coordenadas en 0.0.
 * @details Cuando el GPS no tiene fix, las coordenadas deben ser 0.0
 *          con la precision correcta (6 decimales para lat/lng).
 */
void test_payload_gps_invalid(void)
{
    char payload[128];  /* Buffer para el payload formateado */

    /* Formatear con gpsValid=false: lat/lng/alt deben ser 0.0 */
    formatPayload(payload, sizeof(payload), 5, 30.00, false, 0.0, 0.0, 0.0);

    /* Verificar formato con GPS invalido */
    TEST_ASSERT_EQUAL_STRING("5|30.00|0.000000|0.000000|0.0", payload);
}

/**
 * @brief Test: el payload contiene exactamente 4 separadores '|' y el campo de altitud.
 * @details Verifica structuralmente el payload:
 *          - 4 pipes = 5 campos (counter, temp, lat, lng, alt)
 *          - El valor de altitud (1495.5) esta presente en el string
 */
void test_payload_has_altitude_field(void)
{
    char payload[128];  /* Buffer para el payload formateado */

    /* Formatear payload de prueba */
    formatPayload(payload, sizeof(payload), 1, 25.0, true, 1.0, 2.0, 1495.5);

    /* Contar numero de separadores '|' */
    int pipes = 0;
    for (size_t i = 0; i < strlen(payload); i++)
        if (payload[i] == '|') pipes++;

    TEST_ASSERT_EQUAL_INT(4, pipes);                    /* Debe haber exactamente 4 pipes */
    TEST_ASSERT_TRUE(strstr(payload, "1495.5") != NULL); /* La altitud debe estar presente */
}

/* ================================================================
 *  TESTS: FUNCIONES CRIPTOGRAFICAS
 *  Verifican las propiedades de seguridad del cifrado AES-128-CBC
 *  y la firma HMAC-SHA256.
 * ================================================================ */

/**
 * @brief Test: el texto cifrado NO contiene el texto plano original.
 * @details Propiedad fundamental de la confidencialidad: si el ciphertext
 *          contiene el plaintext, el cifrado esta roto o no se aplico.
 */
void test_crypto_payload_not_plaintext(void)
{
    const char *raw = "2|22.30|40.416775|-3.703790|680.0";  /* Payload de prueba */

    /* Cifrar el payload */
    String secure = encryptAndSign(raw, strlen(raw),
        TEST_AES_KEY, TEST_AES_IV, TEST_HMAC_KEY, 32);

    /* Verificar que no este vacio y que NO contenga el texto plano */
    TEST_ASSERT_TRUE(secure.length() > 0);                          /* Debe generar output */
    TEST_ASSERT_TRUE(secure.indexOf(raw) < 0);                      /* NO debe contener el plaintext */
}

/**
 * @brief Test: roundtrip completo cifrar -> descifrar devuelve el original.
 * @details La propiedad mas critica de un sistema criptografico:
 *          Descifrar(Cifrar(msg)) == msg
 *          Si esto falla, el sistema esta fundamentalmente roto.
 */
void test_crypto_roundtrip(void)
{
    const char *raw = "0|25.50|19.432601|-99.133209|1505.0";  /* Payload original */

    /* Cifrar el payload */
    String secure = encryptAndSign(raw, strlen(raw),
        TEST_AES_KEY, TEST_AES_IV, TEST_HMAC_KEY, 32);

    /* Descifrar el resultado */
    String decrypted;
    bool ok = verifyAndDecrypt(secure,
        TEST_AES_KEY, TEST_AES_IV, TEST_HMAC_KEY, 32, decrypted);

    /* Verificar exito y que el texto original se recupere exactamente */
    TEST_ASSERT_TRUE(ok);                                           /* Descifrado exitoso */
    TEST_ASSERT_EQUAL_STRING(raw, decrypted.c_str());               /* Texto original recuperado */
}

/**
 * @brief Test: entradas diferentes producen salidas diferentes.
 * @details Incluso con la misma clave, cambiar 1 byte del plaintext
 *          debe producir un ciphertext completamente diferente.
 *          Esto es cierto en AES-CBC por el efecto avalancha.
 */
void test_crypto_different_inputs_different_output(void)
{
    const char *raw1 = "0|25.00|1.000000|2.000000|100.0";  /* Payload 1 (counter=0) */
    const char *raw2 = "1|25.00|1.000000|2.000000|100.0";  /* Payload 2 (counter=1) */

    /* Cifrar ambos payloads con la misma clave */
    String s1 = encryptAndSign(raw1, strlen(raw1),
        TEST_AES_KEY, TEST_AES_IV, TEST_HMAC_KEY, 32);
    String s2 = encryptAndSign(raw2, strlen(raw2),
        TEST_AES_KEY, TEST_AES_IV, TEST_HMAC_KEY, 32);

    /* Los resultados deben ser diferentes */
    TEST_ASSERT_TRUE(s1 != s2);
}

/**
 * @brief Test: detecta manipulacion del HMAC.
 * @details Si alguien modifica 1 byte del HMAC recibido,
 *          la verificacion debe fallar y rechazar el paquete.
 *          Esto garantiza la integridad de los datos.
 */
void test_crypto_hmac_tamper_detection(void)
{
    const char *raw = "1|30.00|0.000000|0.000000|0.0";  /* Payload de prueba */

    /* Cifrar el payload */
    String secure = encryptAndSign(raw, strlen(raw),
        TEST_AES_KEY, TEST_AES_IV, TEST_HMAC_KEY, 32);

    /* Modificar el ultimo byte del HMAC (simular manipulacion) */
    String tampered = secure;
    int last = tampered.length() - 1;           /* Indice del ultimo caracter */
    char c = tampered.charAt(last);             /* Leer caracter actual */
    tampered.setCharAt(last, (c == 'a') ? 'b' : 'a');  /* Cambiar 'a'->'b' o viceversa */

    /* Intentar descifrar el paquete manipulado */
    String decrypted;
    bool ok = verifyAndDecrypt(tampered,
        TEST_AES_KEY, TEST_AES_IV, TEST_HMAC_KEY, 32, decrypted);

    /* La verificacion debe FALLAR (HMAC no coincide) */
    TEST_ASSERT_FALSE(ok);
}

/**
 * @brief Test: falla con clave HMAC incorrecta.
 * @details Incluso si el payload es valido, si la clave HMAC
 *          usada para verificar no coincide con la usada para firmar,
 *          la verificacion debe rechazar el paquete.
 */
void test_crypto_wrong_key_fails(void)
{
    const char *raw = "3|20.00|10.000000|-10.000000|500.0";  /* Payload de prueba */

    /* Cifrar con la clave correcta */
    String secure = encryptAndSign(raw, strlen(raw),
        TEST_AES_KEY, TEST_AES_IV, TEST_HMAC_KEY, 32);

    /* Crear una clave HMAC incorrecta (todos los bytes en 0xFF) */
    uint8_t wrongHmac[32];
    memset(wrongHmac, 0xFF, 32);  /* Llenar con 0xFF (clave invalida) */

    /* Intentar descifrar con la clave HMAC incorrecta */
    String decrypted;
    bool ok = verifyAndDecrypt(secure,
        TEST_AES_KEY, TEST_AES_IV, wrongHmac, 32, decrypted);

    /* La verificacion debe FALLAR */
    TEST_ASSERT_FALSE(ok);
}

/* ================================================================
 *  EJECUTOR DE TESTS
 *  Registra todas las pruebas y las ejecuta secuencialmente.
 * ================================================================ */

/**
 * @brief Funcion principal que ejecuta todos los tests unitarios.
 * @return Codigo de exito de Unity (0 = todos pasaron).
 * @details Utiliza las macros UNITY_BEGIN/END y RUN_TEST para
 *          registrar y ejecutar cada prueba. Imprime resultados
 *          en el monitor serial.
 */
int runUnityTests(void)
{
    UNITY_BEGIN();                          /* Iniciar framework Unity */

    /* --- Tests de formato del payload --- */
    RUN_TEST(test_payload_format_basic);    /* Test 1: formato basico */
    RUN_TEST(test_payload_gps_invalid);     /* Test 2: GPS invalido */
    RUN_TEST(test_payload_has_altitude_field); /* Test 3: campo altitud */

    /* --- Tests de criptografia --- */
    RUN_TEST(test_crypto_payload_not_plaintext); /* Test 4: confidencialidad */
    RUN_TEST(test_crypto_roundtrip);             /* Test 5: roundtrip completo */
    RUN_TEST(test_crypto_different_inputs_different_output); /* Test 6: efecto avalancha */
    RUN_TEST(test_crypto_hmac_tamper_detection); /* Test 7: deteccion de manipulacion */
    RUN_TEST(test_crypto_wrong_key_fails);       /* Test 8: clave incorrecta */

    return UNITY_END();                     /* Finalizar y retornar codigo de resultado */
}

/* ================================================================
 *  FUNCIONES setup() y loop() DE ARDUINO
 *  En modo test, setup() ejecuta los tests y loop() queda vacio.
 * ================================================================ */

/**
 * @brief Setup: ejecuta la suite de tests al iniciar el ESP32.
 */
void setup()
{
    runUnityTests();    /* Ejecutar todos los tests unitarios */
}

/**
 * @brief Loop: vacio porque los tests se ejecutan una sola vez en setup().
 */
void loop()
{
    /* Vacio: los tests no requieren ejecucion ciclica */
}
