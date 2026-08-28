/**
 * @file      utilities.h
 * @author    Lewis He (lewishe@outlook.com)
 * @license   MIT
 * @copyright Copyright (c) 2024  ShenZhen XinYuan Electronic Technology Co., Ltd
 * @date      2024-05-12
 * @last-update 2024-08-07
 *
 * @brief     Archivo de definiciones de pines y configuracion para multiples placas LilyGo.
 * @details   Este archivo contiene las definiciones condicionales (#define) que mapean
 *            los pines fisicos del ESP32 a los perifericos de cada placa LilyGo.
 *            Mediante macros de preprocesador, selecciona automaticamente la
 *            configuracion correcta segun la placa definida en la seccion superior.
 *
 *            PLACAS SOPORTADAS:
 *              - T-Beam (SX1262/SX1276/SX1278)
 *              - T3 V1.3 / V1.6 / V3.0
 *              - T3 S3 V1.2 (SX1262/SX1276/SX1278/SX1280/LR1121)
 *              - T-Beam S3 Supreme / S3 BPF
 *              - T-Motion S76G
 *              - T3-C6
 *
 *            IMPORTANTE: Descomentar SOLO la macro de la placa que se este usando.
 *            El proyecto actual usa T_BEAM_SX1278 (TTGO T-Beam clasico).
 *
 * @note      Este archivo NO debe editarse durante el examen. La placa ya esta
 *            pre-configurada para T_BEAM_SX1278.
 */
#pragma once  /* Guardia de inclusion: evita inclusion multiple de este archivo header */

/* ================================================================
 *  SELECCION DE PLACA
 *  Descomentar UNA sola linea segun la placa fisica que se este usando.
 *  Las demas deben permanecer comentadas.
 * ================================================================ */

/* --- Placas T3 serie clasica (ESP32 + LoRa) --- */
// #define T3_V1_3_SX1276        /* T3 V1.3 con modulo SX1276 (915 MHz) */
// #define T3_V1_3_SX1278        /* T3 V1.3 con modulo SX1278 (433 MHz) */

// #define T3_V1_6_SX1276        /* T3 V1.6 con SX1276 */
// #define T3_V1_6_SX1278        /* T3 V1.6 con SX1278 */

// #define T3_V1_6_SX1276_TCXO   /* T3 V1.6 con SX1276 y TCXO (estabilidad de frecuencia) */
// #define T3_V3_0_SX1276_TCXO   /* T3 V3.0 con SX1276 y TCXO */

/* --- Placas T-Beam (ESP32 + LoRa + GPS + PMU) --- */
// #define T_BEAM_SX1262          /* T-Beam con modulo SX1262 (LoRa 2) */
// #define T_BEAM_SX1276          /* T-Beam con modulo SX1276 (915 MHz) */
 #define T_BEAM_SX1278          /* T-Beam con modulo SX1278 (433 MHz) - PLACA SELECCIONADA */

/* --- Placas T3 S3 (ESP32-S3 + LoRa) --- */
// #define T_BEAM_S3_SUPREME      /* T-Beam S3 Supreme (ESP32-S3 + SX1262 + IMU) */

// #define T3_S3_V1_2_SX1262     /* T3 S3 V1.2 con SX1262 */
// #define T3_S3_V1_2_SX1276     /* T3 S3 V1.2 con SX1276 */
// #define T3_S3_V1_2_SX1278     /* T3 S3 V1.2 con SX1278 */
// #define T3_S3_V1_2_SX1280     /* T3 S3 V1.2 con SX1280 (2.4 GHz) */
// #define T3_S3_V1_2_SX1280_PA  /* T3 S3 V1.2 con SX1280 y amplificador de potencia */
// #define T3_S3_V1_2_LR1121     /* T3 S3 V1.2 con LR1121 (multi-banda) */

/* --- Placas especiales --- */
// #define T_MOTION               /* T-Motion S76G (STM32 + LoRa + GPS) */
// #define T3_C6                  /* T3-C6 (ESP32-C6 + LoRa) */
// #define T_BEAM_S3_BPF          /* T-Beam S3 BPF (ESP32-S3 + SX1278) */


/* ================================================================
 *  PIN NO UTILIZADO (sentinela)
 *  Se usa para indicar que un pin no esta conectado o no se usa.
 * ================================================================ */
#define UNUSED_PIN                   (0)  /* Valor que indica pin no utilizado */

/* ================================================================
 *  DEFINICIONES DE PINES PARA T-BEAM (SX1262/SX1276/SX1278)
 *  Estas macros mapean los pines fisicos del ESP32 a los
 *  perifericos del T-Beam: LoRa, GPS, I2C, SPI, LED, PMU.
 * ================================================================ */
#if defined(T_BEAM_SX1262) || defined(T_BEAM_SX1276) || defined(T_BEAM_SX1278)

/* --- Seleccion automatica del modelo LoRa segun la placa --- */
#if   defined(T_BEAM_SX1262)
#ifndef USING_SX1262
#define USING_SX1262                   /* Habilitar soporte SX1262 */
#endif
#elif defined(T_BEAM_SX1276)
#ifndef USING_SX1276
#define USING_SX1276                   /* Habilitar soporte SX1276 */
#endif
#elif defined(T_BEAM_SX1278)
#ifndef USING_SX1278
#define USING_SX1278                   /* Habilitar soporte SX1278 */
#endif
#endif // T_BEAM_SX1262

/* --- Pines del modulo GPS (UART Serial1) --- */
#define GPS_RX_PIN                  34  /* Pin RX del GPS (recibe datos del modulo GPS) */
#define GPS_TX_PIN                  12  /* Pin TX del GPS (envia comandos al modulo GPS) */

/* --- Pin del boton physical --- */
#define BUTTON_PIN                  38  /* Boton de usuario (GPIO 38) */
#define BUTTON_PIN_MASK             GPIO_SEL_38  /* Mascara para despertar desde deep sleep */

/* --- Pines I2C (display OLED + sensores + PMU) --- */
#define I2C_SDA                     21  /* Linea SDA del bus I2C (datos bidireccionales) */
#define I2C_SCL                     22  /* Linea SCL del bus I2C (reloj) */

/* --- Pin de interrupcion del PMU (Power Management Unit) --- */
#define PMU_IRQ                     35  /* Pin de interrupcion del AXP2101/AXP192 */

/* --- Pines SPI del modulo LoRa (SX1276/1278/1262) --- */
#define RADIO_SCLK_PIN               5  /* SPI Clock: sincronizacion de datos */
#define RADIO_MISO_PIN              19  /* SPI Master In Slave Out: datos del LoRa al ESP32 */
#define RADIO_MOSI_PIN              27  /* SPI Master Out Slave In: datos del ESP32 al LoRa */
#define RADIO_CS_PIN                18  /* SPI Chip Select: activacion del modulo LoRa */
#define RADIO_DIO0_PIN              26  /* DIO0: pin de interrupcion principal del LoRa */
#define RADIO_RST_PIN               23  /* Reset del modulo LoRa (activo bajo) */
#define RADIO_DIO1_PIN              33  /* DIO1: pin de interrupcion secundario (SX1276/78) */
#define RADIO_DIO2_PIN              32  /* DIO2: pin de interrupcion terciario (SX1276/78) */
#define RADIO_BUSY_PIN              32  /* Busy pin para SX1262 (mismo pin que DIO2) */

/* --- Pines del LED indicador de la placa --- */
#define BOARD_LED                   4   /* GPIO del LED integrado en el T-Beam */
#define LED_ON                      LOW  /* Nivel logico que enciende el LED (activo bajo) */
#define LED_OFF                     HIGH /* Nivel logico que apaga el LED */

/* --- Configuracion del modulo GPS --- */
#define GPS_BAUD_RATE               9600  /* Velocidad de comunicacion UART con el GPS */
#define HAS_GPS                     /* Macro indicadora: esta placa tiene GPS integrado */
#define HAS_DISPLAY                 /* Macro indicadora: esta placa tiene display OLED */
#define HAS_PMU                     /* Macro indicadora: esta placa tiene PMU (AXP2101/AXP192) */

/* --- Nombre de la variante de placa (para identificacion en display/log) --- */
#define BOARD_VARIANT_NAME          "T-Beam"


/* ================================================================
 *  DEFINICIONES PARA T3 V1.3 (SX1276/SX1278)
 *  Placa basica sin GPS ni PMU.
 * ================================================================ */
#elif defined(T3_V1_3_SX1276) || defined(T3_V1_3_SX1278)

/* Seleccion automatica del modelo LoRa */
#if   defined(T3_V1_3_SX1276)
#ifndef USING_SX1276
#define USING_SX1276
#endif
#elif defined(T3_V1_3_SX1278)
#ifndef USING_SX1278
#define USING_SX1278
#endif
#endif // T3_V1_3_SX1276

/* Pines I2C */
#define I2C_SDA                     21
#define I2C_SCL                     22
#define OLED_RST                    UNUSED_PIN  /* Sin pin de reset para OLED */

/* Pines SPI LoRa */
#define RADIO_SCLK_PIN              5
#define RADIO_MISO_PIN              19
#define RADIO_MOSI_PIN              27
#define RADIO_CS_PIN                18
#define RADIO_DIO0_PIN               26
#define RADIO_RST_PIN               14  /* Diferente al T-Beam (14 vs 23) */
#define RADIO_DIO1_PIN              33
#define RADIO_DIO2_PIN              32
#define RADIO_BUSY_PIN              32

/* Pin ADC para lectura de bateria */
#define ADC_PIN                     35

#define HAS_DISPLAY                 /* Tiene display OLED */
#define BOARD_VARIANT_NAME          "T3 V1.3"


/* ================================================================
 *  DEFINICIONES PARA T3 V1.6 (SX1276/SX1278)
 *  Placa con soporte para tarjeta SD.
 * ================================================================ */
#elif defined(T3_V1_6_SX1276) || defined(T3_V1_6_SX1278)

#if   defined(T3_V1_6_SX1276)
#ifndef USING_SX1276
#define USING_SX1276
#endif
#elif defined(T3_V1_6_SX1278)
#ifndef USING_SX1278
#define USING_SX1278
#endif
#endif // T3_V1_6_SX1276

/* Pines I2C */
#define I2C_SDA                     21
#define I2C_SCL                     22
#define OLED_RST                    UNUSED_PIN

/* Pines SPI LoRa */
#define RADIO_SCLK_PIN              5
#define RADIO_MISO_PIN              19
#define RADIO_MOSI_PIN              27
#define RADIO_CS_PIN                18
#define RADIO_DIO0_PIN              26
#define RADIO_RST_PIN               23
#define RADIO_DIO1_PIN              33
#define RADIO_DIO2_PIN              32
#define RADIO_BUSY_PIN              32

/* Pines SPI para tarjeta SD */
#define SDCARD_MOSI                 15  /* SPI MOSI dedicado a la SD */
#define SDCARD_MISO                 2   /* SPI MISO dedicado a la SD */
#define SDCARD_SCLK                 14  /* SPI Clock dedicado a la SD */
#define SDCARD_CS                   13  /* Chip Select de la tarjeta SD */

/* LED integrado (activo alto en esta placa) */
#define BOARD_LED                   25
#define LED_ON                      HIGH

#define ADC_PIN                     35

#define HAS_SDCARD                  /* Tiene lector de tarjeta SD */
#define HAS_DISPLAY                 /* Tiene display OLED */

#define BOARD_VARIANT_NAME          "T3 V1.6"


/* ================================================================
 *  DEFINICIONES PARA T3 V1.6 TCXO (SX1276)
 *  Variante con cristal compensado por temperatura (TCXO).
 *  El TCXO mejora la estabilidad de frecuencia del LoRa.
 * ================================================================ */
#elif defined(T3_V1_6_SX1276_TCXO)

#ifndef USING_SX1276
#define USING_SX1276
#endif

/* Pines I2C */
#define I2C_SDA                     21
#define I2C_SCL                     22
#define OLED_RST                    UNUSED_PIN

/* Pines SPI LoRa */
#define RADIO_SCLK_PIN              5
#define RADIO_MISO_PIN              19
#define RADIO_MOSI_PIN              27
#define RADIO_CS_PIN                18
#define RADIO_DIO0_PIN              26
#define RADIO_RST_PIN               23
#define RADIO_DIO1_PIN              -1  /* No conectado en variante TCXO */

/*
 * En la version T3 V1.6 TCXO, el pin DIO1 del LoRa esta conectado
 * al habilitador del TCXO (cristal compensado por temperatura).
 * El TCXO DEBE estar habilitado (pin en HIGH) antes de usar el radio.
 */
#define RADIO_TCXO_ENABLE           33  /* Pin de habilitacion del TCXO */
#define RADIO_BUSY_PIN              32

/* Pines SPI SD */
#define SDCARD_MOSI                 15
#define SDCARD_MISO                 2
#define SDCARD_SCLK                 14
#define SDCARD_CS                   13

#define BOARD_LED                   25
#define LED_ON                      HIGH

#define ADC_PIN                     35

#define HAS_SDCARD
#define HAS_DISPLAY

#define BOARD_VARIANT_NAME          "T3 V1.6 TCXO"


/* ================================================================
 *  DEFINICIONES PARA T3 V3.0
 *  Placa con multiples variantes de LoRa (SX1262/SX1276/SX1278/LR1121).
 * ================================================================ */
#elif defined(T3_V3_0)

/* Pines I2C */
#define I2C_SDA                     21
#define I2C_SCL                     22
#define OLED_RST                    4  /* Pin de reset del OLED (activo bajo) */

/* Pines SPI LoRa (comunes a todas las variantes) */
#define RADIO_SCLK_PIN              5
#define RADIO_MISO_PIN              19
#define RADIO_MOSI_PIN              27
#define RADIO_CS_PIN                18
#define RADIO_RST_PIN               23

/* TCXO para SX1276 (debe habilitarse antes de usar el radio) */
#define RADIO_TCXO_ENABLE           12
#define RADIO_BUSY_PIN              32

/* Pines especificos segun el modulo LoRa instalado */
#if defined(USING_SX1262)
#define RADIO_DIO1_PIN              26
#define RADIO_BUSY_PIN              32

#elif defined(USING_SX1276) || defined(USING_SX1278)
/* SX1276/78: usa DIO0 y DIO1 para interrupciones */
#define RADIO_DIO0_PIN              26
#define RADIO_DIO1_PIN              32

#elif defined(USING_LR1121)
/* LR1121: usa DIO9 y BUSY */
#define RADIO_DIO9_PIN              26
#define RADIO_BUSY_PIN              32
#endif

/* Pines SPI SD */
#define SDCARD_MOSI                 15
#define SDCARD_MISO                 2
#define SDCARD_SCLK                 14
#define SDCARD_CS                   13

#define BOARD_LED                   25
#define LED_ON                      HIGH

#define ADC_PIN                     35

#define HAS_SDCARD
#define HAS_DISPLAY

#define BOARD_VARIANT_NAME          "T3 V3.0"

#define BUTTON_PIN                  0   /* Boton de usuario */
#define BAT_ADC_PIN                 35  /* Pin ADC para lectura de voltaje de bateria */


/* ================================================================
 *  DEFINICIONES PARA T3 S3 V1.2 (ESP32-S3)
 *  Placa con ESP32-S3 y multiples variantes de LoRa.
 *  Diferente layout de pines que el ESP32 clasico.
 * ================================================================ */
#elif   defined(T3_S3_V1_2_SX1262)    ||   defined(ARDUINO_LILYGO_T3S3_SX1262)   ||    \
        defined(T3_S3_V1_2_SX1276)    ||   defined(ARDUINO_LILYGO_T3S3_SX1276)   ||    \
        defined(T3_S3_V1_2_SX1278)    ||   defined(ARDUINO_LILYGO_T3S3_SX1278)   ||    \
        defined(T3_S3_V1_2_SX1280)    ||   defined(ARDUINO_LILYGO_T3S3_SX1280)   ||    \
        defined(T3_S3_V1_2_SX1280_PA) ||   defined(ARDUINO_LILYGO_T3S3_SX1280PA) ||      \
        defined(T3_S3_V1_2_LR1121)    ||   defined(ARDUINO_LILYGO_T3S3_LR1121)

/* Seleccion automatica del modelo LoRa */
#if   defined(T3_S3_V1_2_SX1262) ||   defined(ARDUINO_LILYGO_T3S3_SX1262)
#ifndef USING_SX1262
#define USING_SX1262
#endif
#elif defined(T3_S3_V1_2_SX1276) ||   defined(ARDUINO_LILYGO_T3S3_SX1276)
#ifndef USING_SX1276
#define USING_SX1276
#endif
#elif defined(T3_S3_V1_2_SX1278) ||   defined(ARDUINO_LILYGO_T3S3_SX1278)
#ifndef USING_SX1278
#define USING_SX1278
#endif
#elif defined(T3_S3_V1_2_SX1280) ||   defined(ARDUINO_LILYGO_T3S3_SX1280)
#ifndef USING_SX1280
#define USING_SX1280
#endif
#elif defined(T3_S3_V1_2_SX1280_PA) ||   defined(ARDUINO_LILYGO_T3S3_SX1280PA)
#ifndef USING_SX1280PA
#define USING_SX1280PA
#endif
#elif defined(T3_S3_V1_2_LR1121) ||   defined(ARDUINO_LILYGO_T3S3_LR1121)
#ifndef USING_LR1121
#define USING_LR1121
#endif
#endif // T3_S3_V1_2_SX1262

/* Pines I2C (diferentes al ESP32 clasico) */
#define I2C_SDA                     18
#define I2C_SCL                     17
#define OLED_RST                    UNUSED_PIN

/* Pines SPI LoRa */
#define RADIO_SCLK_PIN              5
#define RADIO_MISO_PIN              3
#define RADIO_MOSI_PIN              6
#define RADIO_CS_PIN                7

/* Pines SPI SD */
#define SDCARD_MOSI                 11
#define SDCARD_MISO                 2
#define SDCARD_SCLK                 14
#define SDCARD_CS                   13

#define BOARD_LED                   37
#define LED_ON                      HIGH

#define BUTTON_PIN                  0
#define ADC_PIN                     1

#define RADIO_RST_PIN               8

/* Pines especificos segun el modulo LoRa */
#if defined(USING_SX1262)
#define RADIO_DIO1_PIN              33
#define RADIO_BUSY_PIN              34

#elif defined(USING_SX1276) || defined(USING_SX1278)
/* SX1276/78 en T3 S3: multiples pines DIO disponibles */
#define RADIO_BUSY_PIN              33  /* DIO1 mapeado como BUSY */
#define RADIO_DIO0_PIN              9
#define RADIO_DIO1_PIN              33
#define RADIO_DIO2_PIN              34
#define RADIO_DIO3_PIN              21
#define RADIO_DIO4_PIN              10
#define RADIO_DIO5_PIN              36

#elif defined(USING_SX1280)
/* SX1280 (2.4 GHz): DIO1 y BUSY */
#define RADIO_DIO1_PIN              9
#define RADIO_BUSY_PIN              36

#elif defined(USING_SX1280PA)
/* SX1280 con amplificador de potencia */
#define RADIO_DIO1_PIN              9
#define RADIO_BUSY_PIN              36
#define RADIO_RX_PIN                21  /* Pin de control de RX (switch RF) */
#define RADIO_TX_PIN                10  /* Pin de control de TX (switch RF) */

#elif defined(USING_LR1121)
/* LR1121 (multi-banda): DIO9 y BUSY */
#define RADIO_DIO9_PIN              36
#define RADIO_BUSY_PIN              34
#endif

#define HAS_SDCARD
#define HAS_DISPLAY

#define BOARD_VARIANT_NAME          "T3 S3 V1.X"


/* ================================================================
 *  DEFINICIONES PARA T-BEAM S3 SUPREME (ESP32-S3)
 *  Placa premium con SX1262, IMU (acelerometro/giroscopio),
 *  GPS, PMU, display OLED y tarjeta SD.
 * ================================================================ */
#elif defined(T_BEAM_S3_SUPREME)

#ifndef USING_SX1262
#define USING_SX1262               /* El S3 Supreme solo usa SX1262 */
#endif

/* Pines I2C principales (display + sensores) */
#define I2C_SDA                     17
#define I2C_SCL                     18

/* Pines I2C secundarios (PMU en bus separado) */
#define I2C1_SDA                    42
#define I2C1_SCL                    41
#define PMU_IRQ                     40  /* Interrupcion del PMU AXP2101 */

/* Pines GPS (UART) */
#define GPS_RX_PIN                  9
#define GPS_TX_PIN                  8
#define GPS_WAKEUP_PIN              7   /* Pin de despertar del GPS */
#define GPS_PPS_PIN                6    /* Pin PPS (Pulse Per Second) del GPS */

/* Boton de usuario */
#define BUTTON_PIN                  0
#define BUTTON_PIN_MASK             GPIO_SEL_0
#define BUTTON_CONUT                (1)  /* Numero de botones disponibles */
#define BUTTON_ARRAY                {BUTTON_PIN}

/* Pines SPI LoRa */
#define RADIO_SCLK_PIN              (12)
#define RADIO_MISO_PIN              (13)
#define RADIO_MOSI_PIN              (11)
#define RADIO_CS_PIN                (10)
#define RADIO_DIO0_PIN               (-1)  /* SX1262 no usa DIO0 */
#define RADIO_RST_PIN               (5)
#define RADIO_DIO1_PIN              (1)
#define RADIO_BUSY_PIN              (4)

/* Pines SPI secundarios (IMU + SD) */
#define SPI_MOSI                    (35)
#define SPI_SCK                     (36)
#define SPI_MISO                    (37)
#define SPI_CS                      (47)
#define IMU_CS                      (34)  /* Chip Select del IMU (LSM6DS3) */
#define IMU_INT                     (33)  /* Interrupcion del IMU */

/* Pines SD (reutilizan SPI secundario) */
#define SDCARD_MOSI                 SPI_MOSI
#define SDCARD_MISO                 SPI_MISO
#define SDCARD_SCLK                 SPI_SCK
#define SDCARD_CS                   SPI_CS

#define PIN_NONE                    (-1)  /* Sentinela: pin no conectado */
#define RTC_INT                     (14)  /* Interrupcion del RTC PCF8563 */

#define GPS_BAUD_RATE               9600

#define HAS_SDCARD                  /* Tiene tarjeta SD */
#define HAS_GPS                     /* Tiene modulo GPS */
#define HAS_DISPLAY                 /* Tiene display OLED */
#define HAS_PMU                     /* Tiene PMU AXP2101 */

#define __HAS_SPI1__                /* Indica que tiene bus SPI secundario */
#define __HAS_SENSOR__              /* Indica que tiene sensor IMU */

#define PMU_WIRE_PORT               Wire1  /* PMU en bus I2C secundario */
#define DISPLAY_MODEL               U8G2_SH1106_128X64_NONAME_F_HW_I2C  /* Display SH1106 */
#define BOARD_VARIANT_NAME          "T-Beam S3"


/* ================================================================
 *  DEFINICIONES PARA T-MOTION S76G (STM32 + LoRa + GPS)
 *  Placa basada en STM32 (no ESP32). Pines diferentes.
 * ================================================================ */
#elif defined(T_MOTION_S76G)

#ifndef USING_SX1276
#define USING_SX1276               /* T-Motion usa SX1276 */
#endif

/* Pines SPI LoRa (puertos STM32: PB, PC, PA) */
#define RADIO_SCLK_PIN                                  PB13
#define RADIO_MISO_PIN                                  PB14
#define RADIO_MOSI_PIN                                  PB15
#define RADIO_CS_PIN                                    PB12
#define RADIO_RST_PIN                                   PB10

#define RADIO_DIO0_PIN                                  PB11
#define RADIO_DIO1_PIN                                  PC13
#define RADIO_DIO2_PIN                                  PB9
#define RADIO_DIO3_PIN                                  PB4
#define RADIO_DIO4_PIN                                  PB3
#define RADIO_DIO5_PIN                                  PA15

#undef RADIO_BUSY_PIN    /* STM32 no usa BUSY pin */
#undef RADIO_DIO1_PIN
#define RADIO_BUSY_PIN                                  PC13  /* DIO1 mapeado como BUSY */
#define RADIO_DIO1_PIN                                  PB11  /* DIO0 reasignado */

#define RADIO_SWITCH_PIN                                PA1   /* Switch TX/RX: 1=Rx, 0=Tx */

/* Pines GPS */
#define GPS_EN_PIN                                      PC6   /* Habilitacion del GPS */
#define GPS_RST_PIN                                     PB2   /* Reset del GPS */
#define GPS_RX_PIN                                      PC11  /* UART RX del GPS */
#define GPS_TX_PIN                                      PC10  /* UART TX del GPS */
#define GPS_ENABLE_PIN                                  PC6   /* Alias de GPS_EN_PIN */
#define GPS_BAUD_RATE                                   115200  /* Velocidad mayor en STM32 */
#define GPS_PPS_PIN                                     PB5   /* Pin PPS del GPS */

/* Pines UART debug */
#define UART_RX_PIN                                     PA10
#define UART_TX_PIN                                     PA9

/* Pines I2C */
#define I2C_SCL                                         PB6
#define I2C_SDA                                         PB7

#define BOARD_VARIANT_NAME                             "T-Motion S76G"

#define HAS_GPS                     /* Tiene GPS */


/* ================================================================
 *  DEFINICIONES PARA T3-C6 (ESP32-C6 + LoRa)
 *  Placa con ESP32-C6 (RISC-V) y modulo LoRa SX1262.
 * ================================================================ */
#elif defined(T3_C6)

#ifndef USING_SX1262
#define USING_SX1262
#endif

/* Pines SPI LoRa */
#define RADIO_SCLK_PIN          6
#define RADIO_MISO_PIN          1
#define RADIO_MOSI_PIN          0
#define RADIO_CS_PIN            18
#define RADIO_DIO1_PIN          23
#define RADIO_BUSY_PIN          22
#define RADIO_RST_PIN           21

/* Pines I2C */
#define I2C_SDA                 8
#define I2C_SCL                 9

#define BOARD_LED               7
#define LED_ON                   HIGH

/* Pines para switch RF externo (requisito del T3-C6) */
#define RADIO_RX_PIN                15
#define RADIO_TX_PIN                14

#define BOARD_VARIANT_NAME                             "T3-C6"

#define USING_DIO2_AS_RF_SWITCH  /* Usar DIO2 como interruptor TX/RX */


/* ================================================================
 *  DEFINICIONES PARA T-BEAM S3 BPF (ESP32-S3 + SX1278)
 *  Placa con filtro pasabanda (BPF) para mejorar la recepcion LoRa.
 * ================================================================ */
#elif defined(T_BEAM_S3_BPF)

#ifndef USING_SX1278
#define USING_SX1278               /* T-Beam BPF usa SX1278 */
#endif

/* Pines I2C */
#define I2C_SDA                     8
#define I2C_SCL                     9

#define PMU_IRQ                     4   /* Interrupcion del PMU */

/* Pines GPS */
#define GPS_RX_PIN                  5
#define GPS_TX_PIN                  6
#define GPS_PPS_PIN                 7

/* Boton de usuario */
#define BUTTON_PIN                  0
#define BUTTON_PIN_MASK             GPIO_SEL_0
#define BUTTON_CONUT                (2)  /* 2 botones disponibles */
#define BUTTON_ARRAY                {BUTTON_PIN,3}

/* Pines SPI LoRa */
#define RADIO_SCLK_PIN              (41)
#define RADIO_MISO_PIN              (42)
#define RADIO_MOSI_PIN              (2)
#define RADIO_CS_PIN                (1)
#define RADIO_RST_PIN               (18)

#define RADIO_DIO0_PIN              (14)
#define RADIO_DIO1_PIN              (21)
#define RADIO_DIO2_PIN              (15)

#define RADIO_TCXO_ENABLE           (17)  /* Habilitacion del TCXO */
#define RADIO_LDO_EN                (16)  /* Habilitacion del regulador LDO para LoRa */
#define RADIO_BUSY_PIN              (RADIO_DIO1_PIN)  /* BUSY = DIO1 */

/* Pines SPI secundarios (SD) */
#define SPI_MOSI                    (11)
#define SPI_SCK                     (12)
#define SPI_MISO                    (13)
#define SPI_CS                      (10)

#define SDCARD_MOSI                 SPI_MOSI
#define SDCARD_MISO                 SPI_MISO
#define SDCARD_SCLK                 SPI_SCK
#define SDCARD_CS                   SPI_CS

#define PIN_NONE                    (-1)

#define GPS_BAUD_RATE               9600

#define HAS_SDCARD                  /* Tiene SD */
#define HAS_GPS                     /* Tiene GPS */
#define HAS_DISPLAY                 /* Tiene display */
#define HAS_PMU                     /* Tiene PMU */

#define __HAS_SPI1__                /* Tiene SPI secundario */
#define __HAS_SENSOR__              /* Tiene sensor */

#define PMU_WIRE_PORT               Wire
#define DISPLAY_MODEL               U8G2_SH1106_128X64_NONAME_F_HW_I2C  /* Display SH1106 */
#define BOARD_VARIANT_NAME          "T-Beam BPF"


/* ================================================================
 *  ERROR: NINGUNA PLACA SELECCIONADA
 *  Si se llega aqui, significa que no se descomento ninguna
 *  macro de placa en la seccion superior de este archivo.
 * ================================================================ */
#else
#error "When using it for the first time, please define the board model in <utilities.h>"
/* Instruccion: descomentar UNA linea de placa en la seccion
   "SELECCION DE PLACA" al inicio de este archivo. */
#endif








