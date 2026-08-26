#include <unity.h>
#include <cstdio>
#include <cstring>
#include "../src/crypto.h"

static const uint8_t TEST_AES_KEY[16] = {
    0x2B, 0x7E, 0x15, 0x16, 0x28, 0xAE, 0xD2, 0xA6,
    0xAB, 0xF7, 0x15, 0x88, 0x09, 0xCF, 0x4F, 0x3C
};
static const uint8_t TEST_AES_IV[16] = {
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
    0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F
};
static const uint8_t TEST_HMAC_KEY[32] = {
    0x60, 0x3D, 0xEB, 0x10, 0x15, 0xCA, 0x71, 0xBE,
    0x2B, 0x73, 0xAE, 0xF0, 0x85, 0x7D, 0x77, 0x81,
    0x1F, 0x35, 0x2C, 0x07, 0x3B, 0x61, 0x08, 0xD7,
    0x2D, 0x98, 0x10, 0xA3, 0x09, 0x14, 0xDF, 0xF4
};

void formatPayload(char *buf, size_t len, int counter,
                   float temperature, bool gpsValid,
                   double lat, double lng, double alt)
{
    snprintf(buf, len, "%d|%.2f|%.6f|%.6f|%.1f",
             counter, temperature,
             gpsValid ? lat : 0.0,
             gpsValid ? lng : 0.0,
             gpsValid ? alt : 0.0);
}

void test_payload_format_basic(void)
{
    char payload[128];
    formatPayload(payload, sizeof(payload), 0, 25.50, true, 19.432601, -99.133209, 1505.0);
    TEST_ASSERT_EQUAL_STRING("0|25.50|19.432601|-99.133209|1505.0", payload);
}

void test_payload_gps_invalid(void)
{
    char payload[128];
    formatPayload(payload, sizeof(payload), 5, 30.00, false, 0.0, 0.0, 0.0);
    TEST_ASSERT_EQUAL_STRING("5|30.00|0.000000|0.000000|0.0", payload);
}

void test_payload_has_altitude_field(void)
{
    char payload[128];
    formatPayload(payload, sizeof(payload), 1, 25.0, true, 1.0, 2.0, 1495.5);
    int pipes = 0;
    for (size_t i = 0; i < strlen(payload); i++)
        if (payload[i] == '|') pipes++;
    TEST_ASSERT_EQUAL_INT(4, pipes);
    TEST_ASSERT_TRUE(strstr(payload, "1495.5") != NULL);
}

void test_crypto_payload_not_plaintext(void)
{
    const char *raw = "2|22.30|40.416775|-3.703790|680.0";
    String secure = encryptAndSign(raw, strlen(raw),
        TEST_AES_KEY, TEST_AES_IV, TEST_HMAC_KEY, 32);
    TEST_ASSERT_TRUE(secure.length() > 0);
    TEST_ASSERT_TRUE(secure.indexOf(raw) < 0);
}

void test_crypto_roundtrip(void)
{
    const char *raw = "0|25.50|19.432601|-99.133209|1505.0";
    String secure = encryptAndSign(raw, strlen(raw),
        TEST_AES_KEY, TEST_AES_IV, TEST_HMAC_KEY, 32);
    String decrypted;
    bool ok = verifyAndDecrypt(secure,
        TEST_AES_KEY, TEST_AES_IV, TEST_HMAC_KEY, 32, decrypted);
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_EQUAL_STRING(raw, decrypted.c_str());
}

void test_crypto_different_inputs_different_output(void)
{
    const char *raw1 = "0|25.00|1.000000|2.000000|100.0";
    const char *raw2 = "1|25.00|1.000000|2.000000|100.0";
    String s1 = encryptAndSign(raw1, strlen(raw1),
        TEST_AES_KEY, TEST_AES_IV, TEST_HMAC_KEY, 32);
    String s2 = encryptAndSign(raw2, strlen(raw2),
        TEST_AES_KEY, TEST_AES_IV, TEST_HMAC_KEY, 32);
    TEST_ASSERT_TRUE(s1 != s2);
}

void test_crypto_hmac_tamper_detection(void)
{
    const char *raw = "1|30.00|0.000000|0.000000|0.0";
    String secure = encryptAndSign(raw, strlen(raw),
        TEST_AES_KEY, TEST_AES_IV, TEST_HMAC_KEY, 32);
    String tampered = secure;
    int last = tampered.length() - 1;
    char c = tampered.charAt(last);
    tampered.setCharAt(last, (c == 'a') ? 'b' : 'a');
    String decrypted;
    bool ok = verifyAndDecrypt(tampered,
        TEST_AES_KEY, TEST_AES_IV, TEST_HMAC_KEY, 32, decrypted);
    TEST_ASSERT_FALSE(ok);
}

void test_crypto_wrong_key_fails(void)
{
    const char *raw = "3|20.00|10.000000|-10.000000|500.0";
    String secure = encryptAndSign(raw, strlen(raw),
        TEST_AES_KEY, TEST_AES_IV, TEST_HMAC_KEY, 32);
    uint8_t wrongHmac[32];
    memset(wrongHmac, 0xFF, 32);
    String decrypted;
    bool ok = verifyAndDecrypt(secure,
        TEST_AES_KEY, TEST_AES_IV, wrongHmac, 32, decrypted);
    TEST_ASSERT_FALSE(ok);
}

int runUnityTests(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_payload_format_basic);
    RUN_TEST(test_payload_gps_invalid);
    RUN_TEST(test_payload_has_altitude_field);
    RUN_TEST(test_crypto_payload_not_plaintext);
    RUN_TEST(test_crypto_roundtrip);
    RUN_TEST(test_crypto_different_inputs_different_output);
    RUN_TEST(test_crypto_hmac_tamper_detection);
    RUN_TEST(test_crypto_wrong_key_fails);
    return UNITY_END();
}

void setup()
{
    runUnityTests();
}

void loop()
{
}
