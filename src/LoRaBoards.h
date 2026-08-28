/**
 * @file      LoRaBoards.h
 * @author    Lewis He (lewishe@outlook.com)
 * @license   MIT
 * @copyright Copyright (c) 2024  ShenZhen XinYuan Electronic Technology Co., Ltd
 * @date      2024-04-25
 * @last-update 2024-08-07
 *
 * @brief     Header de inicializacion de hardware para placas LilyGo LoRa.
 * @details   Este archivo declara las funciones y variables globales necesarias
 *            para la inicializacion completa del hardware del T-Beam y otras
 *            placas LilyGo. Incluye soporte para:
 *              - PMU (Power Management Unit): AXP2101/AXP192
 *              - Display OLED: SSD1306/SH1106 via I2C
 *              - Modulo GPS: L76K via UART
 *              - Tarjeta SD: via SPI
 *              - LED indicador de estado
 *              - Bus I2C y SPI
 *
 *            Las funciones implementadas en LoRaBoards.cpp se encargan de:
 *              - Detectar y configurar automaticamente los perifericos
 *              - Gestionar la energia (carga de bateria, canales de voltaje)
 *              - Iniciar el display con pantalla de bienvenida
 *              - Escanear dispositivos I2C conectados
 *              - Manejar interrupciones del PMU
 */

#pragma once  /* Guardia de inclusion: evita inclusion multiple */

/* ================================================================
 *  INCLUSION DE DEPENDENCIAS
 * ================================================================ */

#include "utilities.h"    /* Definiciones de pines y macros de placa (seleccion en utilities.h) */

#ifdef HAS_SDCARD
#include <SD.h>           /* Libreria de Arduino para tarjetas SD (solo si la placa la tiene) */
#endif

#if defined(ARDUINO_ARCH_ESP32)
#include <FS.h>           /* Filesystem: sistema de archivos para ESP32 (FAT, SPIFFS, etc.) */
#include <WiFi.h>         /* Driver WiFi del ESP32 (para beginWiFi y softAP) */
#endif

#include <Arduino.h>      /* Framework Arduino: tipos base, funciones de delay, millis, etc. */
#include <SPI.h>          /* Libreria SPI: comunicacion serial periferica (LoRa, SD) */
#include <Wire.h>         /* Libreria I2C: comunicacion con sensores, display, PMU */
#include <U8g2lib.h>      /* Libreria grafica U8g2: control de displays OLED monocromaticos */
#include <XPowersLib.h>   /* Libreria de gestion de energia: drivers para AXP2101/AXP192 */

/* ================================================================
 *  DEFAULTS CONDICIONALES
 *  Establece valores por defecto si no estan definidos en utilities.h
 * ================================================================ */

/**
 * @brief Modelo de display OLED por defecto.
 * @details SSD1306 128x64, framebuffer completo (FULL_BUFFER),
 *          comunicacion I2C por hardware. Si la placa usa SH1106,
 *          se redefine en utilities.h.
 */
#ifndef DISPLAY_MODEL
#define DISPLAY_MODEL           U8G2_SSD1306_128X64_NONAME_F_HW_I2C
#endif

/**
 * @brief Puerto I2C para el display OLED.
 * @details Por defecto usa Wire (bus I2C primario). Algunas placas
 *          como el S3 Supreme usan Wire1 para el display.
 */
#ifndef OLED_WIRE_PORT
#define OLED_WIRE_PORT          Wire
#endif

/**
 * @brief Puerto I2C para el PMU (Power Management Unit).
 * @details Por defecto usa Wire. En el S3 Supreme, el PMU esta en Wire1.
 */
#ifndef PMU_WIRE_PORT
#define PMU_WIRE_PORT           Wire
#endif

/**
 * @brief Direccion I2C del display OLED.
 * @details 0x3C es la direccion por defecto del SSD1306/SH1106.
 *          Algunos displays pueden usar 0x3D.
 */
#ifndef DISPLAY_ADDR
#define DISPLAY_ADDR            0x3C
#endif

/**
 * @brief Frecuencia LoRa por defecto en MHz.
 * @details 915.0 MHz para Americas, 868.0 MHz para Europa.
 *          Este valor se usa como referencia pero el modulo LoRa
 *          se configura en la libreria sandeepmistry/LoRa.
 */
#ifndef LORA_FREQ_CONFIG
#define LORA_FREQ_CONFIG        915.0
#endif


/* ================================================================
 *  ESTRUCTURA: DevInfo_t
 *  Almacena informacion del hardware detectado durante la inicializacion.
 * ================================================================ */

/**
 * @brief Estructura que contiene informacion del dispositivo ESP32.
 * @details Se llena durante getChipInfo() y se usa para depuracion
 *          y para mostrar informacion en el display OLED.
 */
typedef struct {
    String          chipModel;       /* Modelo del chip (ej: "ESP32", "ESP32-S3") */
    float           psramSize;       /* Tamano de la PSRAM en MB (0 si no hay PSRAM) */
    uint8_t         chipModelRev;    /* Revision del silicon (silicon revision) */
    uint8_t         chipFreq;        /* Frecuencia del CPU en MHz (160, 240, etc.) */
    uint8_t         flashSize;       /* Tamano de la memoria flash en MB */
    uint8_t         flashSpeed;      /* Velocidad de la flash en MHz */
} DevInfo_t;


/* ================================================================
 *  DECLARACIONES DE FUNCIONES
 *  Estas funciones se implementan en LoRaBoards.cpp.
 * ================================================================ */

/**
 * @brief Inicializa todo el hardware del T-Beam/LoRa board.
 * @param[in] disable_u8g2  Si es true, omite la inicializacion del display OLED.
 * @details Secuencia: Serial -> ChipInfo -> SPI -> I2C -> GPS -> LED -> PMU -> SD -> Display -> WiFi
 */
void setupBoards(bool disable_u8g2 = false);

/**
 * @brief Inicializa la tarjeta SD conectada via SPI.
 * @return true si la SD se detecto e inicializo correctamente.
 */
bool beginSDCard();

/**
 * @brief Inicializa el display OLED y muestra pantalla de bienvenida "LilyGo LoRa".
 * @return true si el display fue encontrado en la direccion I2C configurada.
 */
bool beginDisplay();

/**
 * @brief Desactiva canales de alimentacion no utilizados (ahorro de energia).
 */
void disablePeripherals();

/**
 * @brief Inicializa el PMU (AXP2101 o AXP192) y configura canales de voltaje.
 * @return true si se encontro e inicializo un PMU compatible.
 * @details Configura voltajes para LoRa, GPS, display, y protege canales criticos.
 *          Habilita interrupciones: bateria insertada/removida, VBUS, tecla de power.
 */
bool beginPower();

/**
 * @brief Imprime en serial y en el OLED el estado de los perifericos.
 * @param[in] radio_online  Estado del modulo LoRa (true = detectado).
 */
void printResult(bool radio_online);

/**
 * @brief Parpadea el LED de la placa con debounce de 50ms.
 */
void flashLed();

/**
 * @brief Escanea el bus I2C en busca de dispositivos conectados.
 * @param[in] w  Puntero al bus I2C a escanear (Wire o Wire1).
 * @details Imprime en serial los dispositivos encontrados:
 *          0x77/0x76 (BMX280), 0x34 (AXP), 0x3C (OLED), 0x51 (RTC), 0x1C (MAG).
 */
void scanDevices(TwoWire *w);

/**
 * @brief Inicializa el modulo GPS L76K via UART.
 * @return true si el GPS respondio correctamente.
 * @details Envia comandos NMEA para configurar GPS+GLONASS, modo vehiculo,
 *          y solo solicita sentencias RMC y GGA (las minimas necesarias).
 */
bool beginGPS();

/**
 * @brief Maneja las interrupciones del PMU (bateria, VBUS, tecla).
 * @details Se ejecuta en el loop principal cuando pmuInterrupt es true.
 *          Lee el registro de estado del PMU y actua segun la interrupcion.
 */
void loopPMU();


/* ================================================================
 *  VARIABLES GLOBALES EXTERNAS
 * ================================================================ */

#ifdef HAS_PMU
extern XPowersLibInterface *PMU;    /* Puntero al objeto PMU (AXP2101 o AXP192) */
extern bool pmuInterrupt;            /* Flag de interrupcion del PMU (se pone en true por ISR) */
#endif

extern DISPLAY_MODEL *u8g2;          /* Puntero al objeto del display OLED (NULL si no hay display) */


/* ================================================================
 *  MACROS DE ALINEACION DE TEXTO EN DISPLAY
 *  Utilidades para centrar o alinear texto en el OLED.
 * ================================================================ */

/**
 * @brief Calcula la posicion X para centrar un texto en el display.
 * @param  t  String de texto a centrar.
 * @return    Posicion X en pixeles para centrar el texto.
 */
#define U8G2_HOR_ALIGN_CENTER(t)    ((u8g2->getDisplayWidth() -  (u8g2->getUTF8Width(t))) / 2)

/**
 * @brief Calcula la posicion X para alinear un texto a la derecha.
 * @param  t  String de texto.
 * @return    Posicion X en pixeles para alinear a la derecha.
 */
#define U8G2_HOR_ALIGN_RIGHT(t)     ( u8g2->getDisplayWidth()  -  u8g2->getUTF8Width(t))


/* ================================================================
 *  DECLARACION DE SERIALES GPS
 *  El GPS se comunica via UART (Serial1 en ESP32, HardwareSerial en STM32).
 * ================================================================ */

#if defined(ARDUINO_ARCH_ESP32)
#ifdef HAS_SDCARD
extern SPIClass SDCardSPI;      /* SPI dedicado a la tarjeta SD (en ESP32, usa HSPI) */
#endif
#define SerialGPS Serial1       /* Serial1 se usa para comunicacion con el GPS en ESP32 */
#elif defined(ARDUINO_ARCH_STM32)
extern HardwareSerial  SerialGPS;  /* En STM32, el GPS usa una instancia separada de HardwareSerial */
#endif