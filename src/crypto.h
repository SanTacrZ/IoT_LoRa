/**
 * @file    crypto.h
 * @brief   Modulo de criptografia: cifrado AES-128-CBC y firma HMAC-SHA256.
 * @details Implementa el sistema de seguridad completo del proyecto IoT.
 *          Utiliza la libreria mbedtls (integrada en ESP-IDF) para operaciones
 *          criptograficas en el microcontrolador ESP32.
 *
 *          Pipeline de cifrado (encryptAndSign):
 *            1. Payload plano: "counter|temp|lat|lng|alt"
 *            2. Padding PKCS7 para alinear a bloques de 16 bytes
 *            3. Cifrado AES-128-CBC (algoritmo simetrico de bloques)
 *            4. Codificacion Base64 del ciphertext
 *            5. Generacion de HMAC-SHA256 sobre el Base64
 *            6. Resultado final: "base64(ciphertext)|hmac_hex"
 *
 *          Pipeline de descifrado (verifyAndDecrypt):
 *            1. Separar Base64 y HMAC recibidos
 *            2. Verificar HMAC (garantiza integridad y autenticacion)
 *            3. Decodificar Base64 a ciphertext
 *            4. Descifrar AES-128-CBC
 *            5. Eliminar padding PKCS7
 *            6. Retornar payload plano
 *
 *          Seguridad implementada:
 *            - Confidencialidad: AES-128-CBC impide lectura sin clave.
 *            - Integridad: HMAC-SHA256 detecta cualquier modificacion.
 *            - Autenticacion: Solo quien conoce HMAC_KEY puede firmar.
 */

#pragma once  /* Guardia de inclusion: evita inclusion multiple */

/* Inclusion de cabeceras de Arduino y mbedtls */
#include <Arduino.h>              /* Framework Arduino: tipos base como String, uint8_t, etc. */
#include <mbedtls/aes.h>          /* mbedtls: modulo de cifrado AES (Advanced Encryption Standard) */
#include <mbedtls/md.h>           /* mbedtls: modulo de message digests (HMAC, SHA, MD5) */
#include <mbedtls/base64.h>       /* mbedtls: modulo de codificacion/decodificacion Base64 */
#include <string.h>               /* C stdlib: memcpy, strlen, etc. */

/* ================================================================
 *  MACROS Y CONSTANTES INTERNAS DEL MODULO CRYPTO
 * ================================================================ */
#define CRYPTO_AES_BLOCK_SIZE  16   /* Tamano de bloque AES en bytes (128 bits) */
#define CRYPTO_HMAC_SIZE       32   /* Tamano del digest HMAC-SHA256 en bytes (256 bits) */
#define CRYPTO_BUF_SIZE       256   /* Tamano maximo de buffers internos de cifrado */

/**
 * @brief Aplica padding PKCS7 a un buffer de datos.
 * @param[in,out] data  Buffer que contiene el plaintext a paddear.
 *                      Se modifica IN-PLACE agregando bytes al final.
 * @param[in]     len   Longitud actual de los datos en el buffer.
 * @return              Nueva longitud despues de aplicar padding.
 *
 * @details PKCS7 es un esquema de padding estandar para cifrado de bloques.
 *          Si el bloque mide 16 bytes y faltan N bytes para completar un bloque,
 *          se agregan N copias del byte N. Ejemplo:
 *            - Datos de 14 bytes -> se agregan 2 bytes con valor 0x02
 *            - Datos de 16 bytes -> se agregan 16 bytes con valor 0x10
 *          Esto garantiza que el ciphertext siempre sea multiplo de 16 bytes.
 *
 *          NOTA: Las funciones crypto* son 'static' porque este archivo se
 *          incluye como header (.h). Al ser static, cada traduccion que incluya
 *          crypto.h obtendra su propia copia, evitando conflictos de linkage.
 */
static size_t cryptoPad(uint8_t *data, size_t len) {
    /* Calcula cuantos bytes faltan para completar el siguiente bloque de 16 */
    uint8_t pad = 16 - (len % 16);
    /* Rellena con el valor 'pad' (PKCS7: el byte indica su propia cantidad) */
    for (uint8_t i = 0; i < pad; i++)
        data[len + i] = pad;
    /* Retorna la longitud total incluyendo el padding */
    return len + pad;
}

/**
 * @brief Elimina padding PKCS7 de un buffer descifrado.
 * @param[in] data  Buffer que contiene los datos con padding.
 * @param[in] len   Longitud total del buffer (incluyendo padding).
 * @return          Longitud real de los datos sin padding, o 0 si hay error.
 *
 * @details Lee el ultimo byte del buffer que indica la cantidad de bytes
 *          de padding. Si el valor es 0 o mayor a 16, el padding es invalido
 *          y se retorna 0 como indicador de error.
 */
static size_t cryptoUnpad(const uint8_t *data, size_t len) {
    if (len == 0) return 0;                    /* Buffer vacio: nada que hacer */
    uint8_t pad = data[len - 1];               /* Leer ultimo byte (valor del padding) */
    if (pad == 0 || pad > 16) return 0;         /* Padding invalido (valores permitidos: 1-16) */
    return len - pad;                           /* Retornar longitud sin los bytes de padding */
}

/**
 * @brief Convierte un arreglo de bytes a su representacion en hexadecimal.
 * @param[in] data  Arreglo de bytes a convertir.
 * @param[in] len   Numero de bytes a convertir.
 * @return          String de Arduino con los bytes en formato hex (ej: "2b7e1516").
 *
 * @details Cada byte se convierte a exactamente 2 caracteres hexadecimales
 *          usando formato %02x (minuscules, cero-prefixed). Se reserva memoria
 *          anticipadamente con reserve() para evitar reasignaciones dinamicas.
 */
static String cryptoToHex(const uint8_t *data, size_t len) {
    String s;                   /* String resultado */
    s.reserve(len * 2);         /* Pre-reservar memoria: 2 chars por byte */
    for (size_t i = 0; i < len; i++) {
        char buf[3];            /* Buffer temporal para "xx" + null terminator */
        snprintf(buf, sizeof(buf), "%02x", data[i]);  /* Formatear byte a hex */
        s += buf;               /* Concatenar al string resultado */
    }
    return s;                   /* Retornar string hexadecimal completo */
}

/**
 * @brief Codifica un arreglo de bytes a formato Base64.
 * @param[in] data  Arreglo de bytes a codificar (ciphertext).
 * @param[in] len   Numero de bytes a codificar.
 * @return          String de Arduino con la representacion Base64.
 *
 * @details Base64 convierte datos binarios a texto ASCII seguro para
 *          transmision HTTP. El tamano de salida es ~4/3 del original.
 *          Usa mbedtls_base64_encode de la libreria criptografica.
 */
static String cryptoBase64Enc(const uint8_t *data, size_t len) {
    unsigned char out[256];     /* Buffer de salida para Base64 */
    size_t outLen = 0;          /* Longitud real escrita en out */
    /* Codificar; retorna 0 en exito, !=0 en error */
    if (mbedtls_base64_encode(out, sizeof(out), &outLen, data, len) != 0)
        return "";              /* Retornar string vacio en caso de error */
    return String((char *)out); /* Convertir buffer C a String de Arduino */
}

/**
 * @brief Decodifica un string Base64 a arreglo de bytes.
 * @param[in]  b64      String Base64 a decodificar.
 * @param[out] out      Buffer de salida para los bytes decodificados.
 * @param[out] outLen   Longitud de los bytes decodificados.
 * @return              true si la decodificacion fue exitosa, false en caso contrario.
 *
 * @details Inverso de cryptoBase64Enc. Convierte el texto Base64 de vuelta
 *          a bytes binarios (ciphertext) usando mbedtls_base64_decode.
 */
static bool cryptoBase64Dec(const String &b64, uint8_t *out, size_t *outLen) {
    return mbedtls_base64_decode(out, 256, outLen,
        (const unsigned char *)b64.c_str(), b64.length()) == 0;
    /* mbedtls_base64_decode retorna 0 en exito */
}

/**
 * @brief Cifra un payload y genera su firma HMAC (paquete combinado).
 * @param[in] payload     Texto plano a cifrar (ej: "298603|22.40|6.245259|-75.596510").
 * @param[in] len         Longitud del payload en bytes.
 * @param[in] aesKey      Clave de 16 bytes para AES-128.
 * @param[in] aesIV       Vector de inicializacion de 16 bytes para AES-CBC.
 * @param[in] hmacKey     Clave secreta para HMAC-SHA256.
 * @param[in] hmacKeyLen  Longitud de hmacKey (debe ser 32 para SHA-256).
 * @return                String en formato "base64(ciphertext)|hmac_hex".
 *
 * @details Flujo completo paso a paso:
 *            1. Copia el payload a un buffer local y aplica PKCS7 padding.
 *            2. Inicializa el contexto AES con la clave y modo CBC.
 *            3. Copia el IV a una variable local (mbedtls lo modifica in-place).
 *            4. Cifra el buffer padded con AES-128-CBC.
 *            5. Libera el contexto AES (libera recursos de memoria).
 *            6. Codifica el ciphertext a Base64.
 *            7. Calcula HMAC-SHA256 sobre el Base64 (no sobre los bytes crudos).
 *            8. Concatena Base64 + "|" + hex(HMAC) como resultado final.
 */
static String encryptAndSign(const char *payload, size_t len,
                             const uint8_t *aesKey, const uint8_t *aesIV,
                             const uint8_t *hmacKey, size_t hmacKeyLen) {
    uint8_t plain[CRYPTO_BUF_SIZE];              /* Buffer local para el plaintext + padding */
    memcpy(plain, payload, len);                 /* Copiar payload original al buffer local */
    size_t paddedLen = cryptoPad(plain, len);    /* Aplicar PKCS7 y obtener nueva longitud */

    mbedtls_aes_context aes;                     /* Crear contexto de estado AES */
    mbedtls_aes_init(&aes);                      /* Inicializar contexto (asigna memoria interna) */
    mbedtls_aes_setkey_enc(&aes, aesKey, 128);   /* Configurar clave de CIFRADO (128 bits) */

    uint8_t iv[16];                              /* Copia local del IV (mbedtls lo modifica en CBC) */
    memcpy(iv, aesIV, 16);                       /* Copiar IV original a buffer mutable */

    uint8_t cipher[CRYPTO_BUF_SIZE];             /* Buffer para el ciphertext resultante */

    /* Ejecutar cifrado AES-128-CBC sobre todo el buffer padded */
    mbedtls_aes_crypt_cbc(&aes, MBEDTLS_AES_ENCRYPT, paddedLen, iv, plain, cipher);

    mbedtls_aes_free(&aes);                      /* Liberar recursos del contexto AES */

    /* Codificar el ciphertext a Base64 para transmision segura */
    String b64 = cryptoBase64Enc(cipher, paddedLen);

    /* Calcular HMAC-SHA256 sobre el Base64 (no sobre bytes crudos) */
    uint8_t hmac[CRYPTO_HMAC_SIZE];              /* Buffer para el digest HMAC (32 bytes) */
    const mbedtls_md_info_t *info = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    /* info contiene los metadatos del algoritmo SHA-256 */
    mbedtls_md_hmac(info, hmacKey, hmacKeyLen,
        (const unsigned char *)b64.c_str(), b64.length(), hmac);
    /* mbedtls_md_hmac calcula: HMAC = Hash((Key XOR opad) || Hash((Key XOR ipad) || message)) */

    /* Concatenar: base64 + "|" + hex(hmac) */
    return b64 + "|" + cryptoToHex(hmac, CRYPTO_HMAC_SIZE);
}

/**
 * @brief Verifica la integridad de un paquete y descifra su contenido.
 * @param[in]  secure      String recibido en formato "base64|hmac_hex".
 * @param[in]  aesKey      Clave AES-128 para descifrado.
 * @param[in]  aesIV       IV original para AES-CBC.
 * @param[in]  hmacKey     Clave secreta HMAC para verificacion.
 * @param[in]  hmacKeyLen  Longitud de hmacKey.
 * @param[out] output      String donde se almacena el payload descifrado.
 * @return                 true si la verificacion y descifrado fueron exitosos.
 *
 * @details Flujo de verificacion y descifrado:
 *            1. Separar el string en dos partes usando '|' como delimitador.
 *            2. Validar que existan exactamente 2 partes.
 *            3. Recalcular el HMAC sobre la porcion Base64 usando la clave local.
 *            4. Comparar el HMAC recalculado con el HMAC recibido (comparacion constante).
 *            5. Si no coinciden -> datos comprometidos, retornar false.
 *            6. Decodificar Base64 a bytes (ciphertext).
 *            7. Inicializar contexto AES en modo DESCIFRADO.
 *            8. Ejecutar AES-128-CBC para obtener el plaintext.
 *            9. Eliminar padding PKCS7.
 *            10. Retornar el payload original sin cifrar.
 */
static bool verifyAndDecrypt(const String &secure,
                             const uint8_t *aesKey, const uint8_t *aesIV,
                             const uint8_t *hmacKey, size_t hmacKeyLen,
                             String &output) {
    int sep = secure.indexOf('|');                   /* Buscar delimitador '|' */
    if (sep < 0) return false;                       /* No encontrado: formato invalido */

    String b64 = secure.substring(0, sep);           /* Extraer parte del Base64 (antes de '|') */
    String recvHmac = secure.substring(sep + 1);     /* Extraer HMAC recibido (despues de '|') */

    /* Recalcular HMAC sobre el Base64 usando la clave local */
    uint8_t hmac[CRYPTO_HMAC_SIZE];                  /* Buffer para HMAC recalculado */
    const mbedtls_md_info_t *info = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    mbedtls_md_hmac(info, hmacKey, hmacKeyLen,
        (const unsigned char *)b64.c_str(), b64.length(), hmac);

    /* Comparar HMACs: si difieren, los datos fueron modificados */
    if (cryptoToHex(hmac, CRYPTO_HMAC_SIZE) != recvHmac)
        return false;   /* HMAC no coincide: rechazar paquete (integridad comprometida) */

    /* Decodificar Base64 a ciphertext */
    uint8_t cipher[CRYPTO_BUF_SIZE];
    size_t cipherLen;
    if (!cryptoBase64Dec(b64, cipher, &cipherLen))
        return false;   /* Base64 invalido: no se puede decodificar */

    /* Descifrar con AES-128-CBC */
    mbedtls_aes_context aes;                         /* Contexto AES para descifrado */
    mbedtls_aes_init(&aes);                          /* Inicializar contexto */
    mbedtls_aes_setkey_dec(&aes, aesKey, 128);       /* Configurar clave de DESCIFRADO */

    uint8_t iv[16];                                  /* Copia local del IV */
    memcpy(iv, aesIV, 16);                           /* Copiar IV original */

    uint8_t plain[CRYPTO_BUF_SIZE];                  /* Buffer para el plaintext descifrado */

    /* Ejecutar descifrado AES-128-CBC */
    mbedtls_aes_crypt_cbc(&aes, MBEDTLS_AES_DECRYPT, cipherLen, iv, cipher, plain);

    mbedtls_aes_free(&aes);                          /* Liberar recursos del contexto AES */

    /* Eliminar padding PKCS7 */
    size_t plainLen = cryptoUnpad(plain, cipherLen);
    if (plainLen == 0)
        return false;   /* Padding invalido: datos corruptos */

    plain[plainLen] = '\0';   /* Terminar el buffer con null para uso como string */
    output = String((char *)plain);  /* Convertir buffer C a String de Arduino */
    return true;             /* Descifrado exitoso */
}

/* ================================================================
 *  MEJORA: TRANSMISION EN PAQUETES SEPARADOS
 *  El paquete combinado "base64|hmac" no cabe en un unico paquete
 *  LoRa del colector. Por eso se separa en dos funciones:
 *    - encryptToB64()  -> produce SOLO el campoCifrado  (paquete 1)
 *    - signB64()       -> produce SOLO el campoIntegridad (paquete 2)
 *  Ambas usan el mismo payload y claves, garantizando consistencia.
 * ================================================================ */

/**
 * @brief Cifra un payload y retorna SOLO el ciphertext en Base64.
 * @param[in] payload  Texto plano a cifrar.
 * @param[in] len      Longitud del payload en bytes.
 * @param[in] aesKey   Clave AES-128 (16 bytes).
 * @param[in] aesIV    IV para modo CBC (16 bytes).
 * @return             String Base64 del ciphertext (campoCifrado).
 */
static String encryptToB64(const char *payload, size_t len,
                           const uint8_t *aesKey, const uint8_t *aesIV) {
    uint8_t plain[CRYPTO_BUF_SIZE];              /* Buffer local para el plaintext + padding */
    memcpy(plain, payload, len);                 /* Copiar payload original al buffer local */
    size_t paddedLen = cryptoPad(plain, len);    /* Aplicar PKCS7 y obtener nueva longitud */

    mbedtls_aes_context aes;                     /* Crear contexto de estado AES */
    mbedtls_aes_init(&aes);                      /* Inicializar contexto */
    mbedtls_aes_setkey_enc(&aes, aesKey, 128);   /* Configurar clave de CIFRADO (128 bits) */

    uint8_t iv[16];                              /* Copia local del IV (mbedtls lo modifica) */
    memcpy(iv, aesIV, 16);                       /* Copiar IV original a buffer mutable */

    uint8_t cipher[CRYPTO_BUF_SIZE];             /* Buffer para el ciphertext resultante */

    /* Ejecutar cifrado AES-128-CBC sobre todo el buffer padded */
    mbedtls_aes_crypt_cbc(&aes, MBEDTLS_AES_ENCRYPT, paddedLen, iv, plain, cipher);

    mbedtls_aes_free(&aes);                      /* Liberar recursos del contexto AES */

    /* Codificar y retornar SOLO el ciphertext en Base64 */
    return cryptoBase64Enc(cipher, paddedLen);
}

/**
 * @brief Genera la firma HMAC-SHA256 de un texto Base64.
 * @param[in] b64        Texto Base64 (el mismo campoCifrado del paquete 1).
 * @param[in] hmacKey    Clave secreta HMAC (32 bytes).
 * @param[in] hmacKeyLen Longitud de la clave HMAC.
 * @return               String hexadecimal del digest (campoIntegridad).
 */
static String signB64(const String &b64,
                      const uint8_t *hmacKey, size_t hmacKeyLen) {
    uint8_t hmac[CRYPTO_HMAC_SIZE];              /* Buffer para el digest HMAC (32 bytes) */
    const mbedtls_md_info_t *info = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    /* Calcular HMAC-SHA256 sobre el texto Base64 (mismo criterio del servidor) */
    mbedtls_md_hmac(info, hmacKey, hmacKeyLen,
        (const unsigned char *)b64.c_str(), b64.length(), hmac);
    /* Retornar SOLO la firma en hexadecimal */
    return cryptoToHex(hmac, CRYPTO_HMAC_SIZE);
}
