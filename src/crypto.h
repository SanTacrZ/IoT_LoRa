#pragma once
#include <Arduino.h>
#include <mbedtls/aes.h>
#include <mbedtls/md.h>
#include <mbedtls/base64.h>
#include <string.h>

// ================================================================
//  CRYPTO: AES-128-CBC (privacidad) + HMAC-SHA256 (integridad)
// ================================================================
//  Flujo:
//    1. Payload plano: "counter|temp|lat|lng"
//    2. Padding PKCS7
//    3. Cifrado AES-128-CBC
//    4. Base64 del cifrado
//    5. HMAC-SHA256 sobre el base64
//    6. Resultado: "base64(ciphertext)|hmac_hex"
// ================================================================

static size_t cryptoPad(uint8_t *data, size_t len) {
    uint8_t pad = 16 - (len % 16);
    for (uint8_t i = 0; i < pad; i++) data[len + i] = pad;
    return len + pad;
}

static size_t cryptoUnpad(const uint8_t *data, size_t len) {
    if (len == 0) return 0;
    uint8_t pad = data[len - 1];
    if (pad == 0 || pad > 16) return 0;
    return len - pad;
}

static String cryptoToHex(const uint8_t *data, size_t len) {
    String s;
    s.reserve(len * 2);
    for (size_t i = 0; i < len; i++) {
        char buf[3];
        snprintf(buf, sizeof(buf), "%02x", data[i]);
        s += buf;
    }
    return s;
}

static String cryptoBase64Enc(const uint8_t *data, size_t len) {
    unsigned char out[256];
    size_t outLen = 0;
    if (mbedtls_base64_encode(out, sizeof(out), &outLen, data, len) != 0)
        return "";
    return String((char *)out);
}

static bool cryptoBase64Dec(const String &b64, uint8_t *out, size_t *outLen) {
    return mbedtls_base64_decode(out, 256, outLen,
        (const unsigned char *)b64.c_str(), b64.length()) == 0;
}

// Cifra payload y firma: retorna "base64(ciphertext)|hmac_hex"
static String encryptAndSign(const char *payload, size_t len,
                             const uint8_t *aesKey, const uint8_t *aesIV,
                             const uint8_t *hmacKey, size_t hmacKeyLen) {
    uint8_t plain[256];
    memcpy(plain, payload, len);
    size_t paddedLen = cryptoPad(plain, len);

    mbedtls_aes_context aes;
    mbedtls_aes_init(&aes);
    mbedtls_aes_setkey_enc(&aes, aesKey, 128);
    uint8_t iv[16];
    memcpy(iv, aesIV, 16);
    uint8_t cipher[256];
    mbedtls_aes_crypt_cbc(&aes, MBEDTLS_AES_ENCRYPT, paddedLen, iv, plain, cipher);
    mbedtls_aes_free(&aes);

    String b64 = cryptoBase64Enc(cipher, paddedLen);

    uint8_t hmac[32];
    const mbedtls_md_info_t *info = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    mbedtls_md_hmac(info, hmacKey, hmacKeyLen,
        (const unsigned char *)b64.c_str(), b64.length(), hmac);

    return b64 + "|" + cryptoToHex(hmac, 32);
}

// Verifica HMAC y descifra
static bool verifyAndDecrypt(const String &secure,
                             const uint8_t *aesKey, const uint8_t *aesIV,
                             const uint8_t *hmacKey, size_t hmacKeyLen,
                             String &output) {
    int sep = secure.indexOf('|');
    if (sep < 0) return false;
    String b64 = secure.substring(0, sep);
    String recvHmac = secure.substring(sep + 1);

    uint8_t hmac[32];
    const mbedtls_md_info_t *info = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    mbedtls_md_hmac(info, hmacKey, hmacKeyLen,
        (const unsigned char *)b64.c_str(), b64.length(), hmac);
    if (cryptoToHex(hmac, 32) != recvHmac) return false;

    uint8_t cipher[256];
    size_t cipherLen;
    if (!cryptoBase64Dec(b64, cipher, &cipherLen)) return false;

    mbedtls_aes_context aes;
    mbedtls_aes_init(&aes);
    mbedtls_aes_setkey_dec(&aes, aesKey, 128);
    uint8_t iv[16];
    memcpy(iv, aesIV, 16);
    uint8_t plain[256];
    mbedtls_aes_crypt_cbc(&aes, MBEDTLS_AES_DECRYPT, cipherLen, iv, cipher, plain);
    mbedtls_aes_free(&aes);

    size_t plainLen = cryptoUnpad(plain, cipherLen);
    if (plainLen == 0) return false;
    plain[plainLen] = 0;
    output = String((char *)plain);
    return true;
}
