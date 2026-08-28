/**
 * @file      LoRaBoards.cpp
 * @author    Lewis He (lewishe@outlook.com)
 * @license   MIT
 * @copyright Copyright (c) 2024  ShenZhen XinYuan Electronic Technology Co., Ltd
 * @date      2024-04-24
 * @last-update 2024-08-07
 *
 * @brief     Implementacion de funciones de inicializacion de hardware para placas LilyGo.
 * @details   Este archivo contiene la logica completa de inicializacion del T-Beam
 *            y otras placas LilyGo. Funciones principales:
 *
 *              - setupBoards(): punto de entrada que orquesta toda la inicializacion.
 *              - beginPower(): configura el PMU y los canales de alimentacion.
 *              - beginDisplay(): inicializa el OLED y muestra pantalla de bienvenida.
 *              - beginGPS(): configura el modulo GPS L76K via comandos NMEA.
 *              - scanDevices(): escanea el bus I2C buscando dispositivos.
 *              - loopPMU(): maneja interrupciones del PMU en tiempo de ejecucion.
 *              - flashLed(): parpadeo del LED con debounce.
 *              - printResult(): muestra estado de perifericos en serial y OLED.
 */

#include "LoRaBoards.h"    /* Header del modulo: incluye todas las dependencias */

/* ================================================================
 *  INSTANCIA SPI PARA TARJETA SD
 *  En ESP32, la SD puede usar un bus SPI separado (HSPI).
 * ================================================================ */
#if defined(HAS_SDCARD)
SPIClass SDCardSPI(HSPI);   /* Crear instancia SPI en bus HSPI para la tarjeta SD */
#endif


/* ================================================================
 *  SERIALES PARA STM32 (T-Motion S76G)
 *  En STM32, el GPS usa HardwareSerial con pines definidos en utilities.h.
 * ================================================================ */
#if defined(ARDUINO_ARCH_STM32)
HardwareSerial  SerialGPS(GPS_RX_PIN, GPS_TX_PIN);  /* Instanciar Serial GPS con pines RX/TX */
#endif

/* ================================================================
 *  INCLUDES CONDICIONALES PARA ESP32
 *  Funciones de bajo nivel de ESP-IDF para manejo de GPIO.
 * ================================================================ */
#if defined(ARDUINO_ARCH_ESP32)
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5,0,0)
#include "hal/gpio_hal.h"    /* HAL de GPIO para ESP-IDF v5+ (API de bajo nivel) */
#endif
#include "driver/gpio.h"    /* Driver de GPIO: gpio_hold_dis para liberar pines retenidos */
#endif //ARDUINO_ARCH_ESP32


/* ================================================================
 *  VARIABLES GLOBALES DEL MODULO
 * ================================================================ */

DISPLAY_MODEL *u8g2 = NULL;     /* Puntero al display OLED (NULL si no se detecto) */
static DevInfo_t  devInfo;       /* Estructura con info del chip (llenada en getChipInfo) */

#ifdef HAS_GPS
static bool find_gps = false;    /* Flag: GPS encontrado y inicializado correctamente */
#endif


/* ================================================================
 *  SECCION: PMU (Power Management Unit)
 *  Gestion de energia del T-Beam: AXP2101 o AXP192.
 * ================================================================ */
#ifdef HAS_PMU
XPowersLibInterface *PMU = NULL;     /* Puntero al PMU detectado (AXP2101 o AXP192) */
bool     pmuInterrupt;               /* Flag de interrupcion: se pone en true por la ISR */

/**
 * @brief ISR (Interrupt Service Routine) del PMU.
 * @details Se ejecuta cuando el PMU genera una interrupcion (cambio de bateria,
 *          insercion/remocion de VBUS, pulsacion de tecla). Pone el flag
 *          pmuInterrupt en true para que loopPMU() lo procese en el main loop.
 */
static void setPmuFlag()
{
    pmuInterrupt = true;    /* Marcar que hay una interrupcion pendiente */
}
#endif


/* ================================================================
 *  FUNCION: beginPower()
 *  Inicializa y configura el PMU de la placa.
 * ================================================================ */

/**
 * @brief Inicializa el PMU (AXP2101 o AXP192) y configura los canales de voltaje.
 * @return true si se encontro un PMU compatible, false si no.
 *
 * @details Flujo de inicializacion:
 *            1. Intentar detectar AXP2101 via I2C.
 *            2. Si falla, intentar AXP192.
 *            3. Si ambos fallan, retornar false.
 *            4. Configurar voltajes de los canales segun el modelo de placa:
 *               - AXP192: LDO2 (LoRa), LDO3 (GPS), DCDC1 (OLED), DCDC3 (ESP32)
 *               - AXP2101: ALDO2 (LoRa), ALDO3 (GPS), DCDC1 (ESP32)
 *            5. Habilitar interrupciones: bateria, VBUS, tecla, carga.
 *            6. Habilitar mediciones de voltaje: sistema, VBUS, bateria.
 *            7. Configurar tiempo de apagado por pulsacion de tecla (4 segundos).
 */
bool beginPower()
{
#ifdef HAS_PMU
    if (!PMU) {
        /* --- Intentar detectar AXP2101 --- */
        PMU = new XPowersAXP2101(PMU_WIRE_PORT);  /* Crear instancia AXP2101 */
        if (!PMU->init()) {
            Serial.println("Warning: Failed to find AXP2101 power management");
            delete PMU;     /* Liberar memoria si no se detecto */
            PMU = NULL;
        } else {
            Serial.println("AXP2101 PMU init succeeded, using AXP2101 PMU");
        }
    }

    if (!PMU) {
        /* --- Intentar detectar AXP192 (fallback) --- */
        PMU = new XPowersAXP192(PMU_WIRE_PORT);  /* Crear instancia AXP192 */
        if (!PMU->init()) {
            Serial.println("Warning: Failed to find AXP192 power management");
            delete PMU;
            PMU = NULL;
        } else {
            Serial.println("AXP192 PMU init succeeded, using AXP192 PMU");
        }
    }

    if (!PMU) {
        return false;   /* No se encontro PMU compatible */
    }

    PMU->setChargingLedMode(XPOWERS_CHG_LED_CTRL_CHG);  /* LED de carga: parpadeo durante carga */

    pinMode(PMU_IRQ, INPUT_PULLUP);             /* Configurar pin de interrupcion con pull-up */
    attachInterrupt(PMU_IRQ, setPmuFlag, FALLING);  /* ISR en flanco de bajada */

    /* ============================================================
     *  CONFIGURACION SEGUN MODELO DE PMU
     * ============================================================ */
    if (PMU->getChipModel() == XPOWERS_AXP192) {

        /* --- AXP192: configuracion para T-Beam clasico --- */
        PMU->setProtectedChannel(XPOWERS_DCDC3);    /* Proteger canal ESP32 (no apagar) */

        /* Canales de alimentacion con voltaje fijo */
        PMU->setPowerChannelVoltage(XPOWERS_LDO2, 3300);  /* LDO2 = 3.3V para LoRa */
        PMU->setPowerChannelVoltage(XPOWERS_LDO3, 3300);  /* LDO3 = 3.3V para GPS */
        PMU->setPowerChannelVoltage(XPOWERS_DCDC1, 3300); /* DCDC1 = 3.3V para OLED */

        PMU->enablePowerOutput(XPOWERS_LDO2);    /* Habilitar alimentacion LoRa */
        PMU->enablePowerOutput(XPOWERS_LDO3);    /* Habilitar alimentacion GPS */

        PMU->setProtectedChannel(XPOWERS_DCDC1);  /* Proteger canal OLED */
        PMU->setProtectedChannel(XPOWERS_DCDC3);  /* Proteger canal ESP32 */
        PMU->enablePowerOutput(XPOWERS_DCDC1);    /* Habilitar alimentacion OLED */

        PMU->disablePowerOutput(XPOWERS_DCDC2);   /* Desactivar canal no utilizado */

        /* Interrupciones del AXP192 */
        PMU->disableIRQ(XPOWERS_AXP192_ALL_IRQ);  /* Desactivar todas las interrupciones */
        PMU->enableIRQ(XPOWERS_AXP192_VBUS_REMOVE_IRQ |   /* VBUS removido */
                       XPOWERS_AXP192_VBUS_INSERT_IRQ |   /* VBUS insertado */
                       XPOWERS_AXP192_BAT_CHG_DONE_IRQ |  /* Carga completada */
                       XPOWERS_AXP192_BAT_CHG_START_IRQ | /* Carga iniciada */
                       XPOWERS_AXP192_BAT_REMOVE_IRQ |    /* Bateria removida */
                       XPOWERS_AXP192_BAT_INSERT_IRQ |    /* Bateria insertada */
                       XPOWERS_AXP192_PKEY_SHORT_IRQ      /* Tecla de power pulsada */
                      );

    } else if (PMU->getChipModel() == XPOWERS_AXP2101) {

        /* --- AXP2101: configuracion segun variante de placa --- */
#if defined(CONFIG_IDF_TARGET_ESP32)
        /* Desactivar canales no utilizados en ESP32 clasico */
        PMU->disablePowerOutput(XPOWERS_DCDC2);
        PMU->disablePowerOutput(XPOWERS_DCDC3);
        PMU->disablePowerOutput(XPOWERS_DCDC4);
        PMU->disablePowerOutput(XPOWERS_DCDC5);
        PMU->disablePowerOutput(XPOWERS_ALDO1);
        PMU->disablePowerOutput(XPOWERS_ALDO4);
        PMU->disablePowerOutput(XPOWERS_BLDO1);
        PMU->disablePowerOutput(XPOWERS_BLDO2);
        PMU->disablePowerOutput(XPOWERS_DLDO1);
        PMU->disablePowerOutput(XPOWERS_DLDO2);

        /* Alimentacion RTC del GNSS */
        PMU->setPowerChannelVoltage(XPOWERS_VBACKUP, 3300);  /* VBACKUP = 3.3V */
        PMU->enablePowerOutput(XPOWERS_VBACKUP);

        /* ESP32 VDD: DCDC1 se abre automaticamente, no necesita configuracion manual */
        PMU->setProtectedChannel(XPOWERS_DCDC1);

        /* LoRa: ALDO2 = 3.3V */
        PMU->setPowerChannelVoltage(XPOWERS_ALDO2, 3300);
        PMU->enablePowerOutput(XPOWERS_ALDO2);

        /* GNSS: ALDO3 = 3.3V */
        PMU->setPowerChannelVoltage(XPOWERS_ALDO3, 3300);
        PMU->enablePowerOutput(XPOWERS_ALDO3);

#endif /*CONFIG_IDF_TARGET_ESP32*/


#if defined(T_BEAM_S3_SUPREME)
        /* --- Configuracion especifica para T-Beam S3 Supreme --- */
        /* Interfaz M.2 del T-Beam S3 */

        /* GPS: ALDO4 = 3.3V */
        PMU->setPowerChannelVoltage(XPOWERS_ALDO4, 3300);
        PMU->enablePowerOutput(XPOWERS_ALDO4);

        /* LoRa: ALDO3 = 3.3V */
        PMU->setPowerChannelVoltage(XPOWERS_ALDO3, 3300);
        PMU->enablePowerOutput(XPOWERS_ALDO3);

        /* Para evitar ocupacion del bus I2C, durante la inicializacion
         * se apagan y reinician los canales de la SD y el sensor QMC */
        if (ESP_SLEEP_WAKEUP_UNDEFINED == esp_sleep_get_wakeup_cause()) {
            Serial.println("Power off and restart ALDO BLDO..");
            PMU->disablePowerOutput(XPOWERS_ALDO1);    /* Sensor */
            PMU->disablePowerOutput(XPOWERS_ALDO2);    /* SD */
            PMU->disablePowerOutput(XPOWERS_BLDO1);    /* SD */
            delay(250);    /* Esperar 250ms para el reinicio */
        }

        /* Sensor: ALDO1 = 3.3V */
        PMU->setPowerChannelVoltage(XPOWERS_ALDO1, 3300);
        PMU->enablePowerOutput(XPOWERS_ALDO1);

        /* SD: ALDO2 = 3.3V */
        PMU->setPowerChannelVoltage(XPOWERS_ALDO2, 3300);
        PMU->enablePowerOutput(XPOWERS_ALDO2);

        /* SD: BLDO1 = 3.3V */
        PMU->setPowerChannelVoltage(XPOWERS_BLDO1, 3300);
        PMU->enablePowerOutput(XPOWERS_BLDO1);

        /* SD: BLDO2 = 3.3V */
        PMU->setPowerChannelVoltage(XPOWERS_BLDO2, 3300);
        PMU->enablePowerOutput(XPOWERS_BLDO2);

        /* Interfaz M.2: DCDC3 = 3.3V */
        PMU->setPowerChannelVoltage(XPOWERS_DCDC3, 3300);
        PMU->enablePowerOutput(XPOWERS_DCDC3);

        /* Interfaz M.2: DCDC4 = voltaje maximo */
        PMU->setPowerChannelVoltage(XPOWERS_DCDC4, XPOWERS_AXP2101_DCDC4_VOL2_MAX);
        PMU->enablePowerOutput(XPOWERS_DCDC4);

        /* Interfaz M.2: DCDC5 = 3.3V */
        PMU->setPowerChannelVoltage(XPOWERS_DCDC5, 3300);
        PMU->enablePowerOutput(XPOWERS_DCDC5);

        /* Canales no utilizados */
        PMU->disablePowerOutput(XPOWERS_DCDC2);
        PMU->disablePowerOutput(XPOWERS_DLDO1);
        PMU->disablePowerOutput(XPOWERS_DLDO2);
        PMU->disablePowerOutput(XPOWERS_VBACKUP);


#elif defined(T_BEAM_S3_BPF)
        /* --- Configuracion especifica para T-Beam S3 BPF --- */

        /* GPS: ALDO4 = 3.3V */
        PMU->setPowerChannelVoltage(XPOWERS_ALDO4, 3300);
        PMU->enablePowerOutput(XPOWERS_ALDO4);

        /* SD: ALDO2 = 3.3V */
        PMU->setPowerChannelVoltage(XPOWERS_ALDO2, 3300);
        PMU->enablePowerOutput(XPOWERS_ALDO2);

        /* Fuente de poder externa: DCDC3 = 3.3V */
        PMU->setPowerChannelVoltage(XPOWERS_DCDC3, 3300);
        PMU->enablePowerOutput(XPOWERS_DCDC3);

        /* DCDC5 = 3.3V */
        PMU->setPowerChannelVoltage(XPOWERS_DCDC5, 3300);
        PMU->enablePowerOutput(XPOWERS_DCDC5);

        /* Sensor: ALDO1 = 3.3V */
        PMU->setPowerChannelVoltage(XPOWERS_ALDO1, 3300);
        PMU->enablePowerOutput(XPOWERS_ALDO1);

        /* Canales no utilizados */
        PMU->disablePowerOutput(XPOWERS_BLDO1);
        PMU->disablePowerOutput(XPOWERS_BLDO2);
        PMU->disablePowerOutput(XPOWERS_DCDC4);
        PMU->disablePowerOutput(XPOWERS_DCDC2);
        PMU->disablePowerOutput(XPOWERS_DCDC4);
        PMU->disablePowerOutput(XPOWERS_DCDC5);
        PMU->disablePowerOutput(XPOWERS_DLDO1);
        PMU->disablePowerOutput(XPOWERS_DLDO2);
        PMU->disablePowerOutput(XPOWERS_VBACKUP);


#endif

        /* Configuracion de carga de bateria */
        PMU->setChargerConstantCurr(XPOWERS_AXP2101_CHG_CUR_500MA);  /* Corriente maxima: 500mA */
        PMU->setChargeTargetVoltage(XPOWERS_AXP2101_CHG_VOL_4V2);    /* Voltaje objetivo: 4.2V */

        /* Interrupciones del AXP2101 */
        PMU->disableIRQ(XPOWERS_AXP2101_ALL_IRQ);  /* Desactivar todas las interrupciones */
        PMU->clearIrqStatus();                      /* Limpiar flags de interrupcion pendientes */
        PMU->enableIRQ(
            XPOWERS_AXP2101_BAT_INSERT_IRQ    | XPOWERS_AXP2101_BAT_REMOVE_IRQ      |   /* Bateria */
            XPOWERS_AXP2101_VBUS_INSERT_IRQ   | XPOWERS_AXP2101_VBUS_REMOVE_IRQ     |   /* VBUS */
            XPOWERS_AXP2101_PKEY_SHORT_IRQ    | XPOWERS_AXP2101_PKEY_LONG_IRQ       |   /* Tecla power */
            XPOWERS_AXP2101_BAT_CHG_DONE_IRQ  | XPOWERS_AXP2101_BAT_CHG_START_IRQ       /* Carga */
            /* XPOWERS_AXP2101_PKEY_NEGATIVE_IRQ | XPOWERS_AXP2101_PKEY_POSITIVE_IRQ */  /* Desactivadas */
        );

    }

    /* Habilitar mediciones de voltaje */
    PMU->enableSystemVoltageMeasure();   /* Voltaje del sistema (VDD) */
    PMU->enableVbusVoltageMeasure();     /* Voltaje del VBUS (carga USB) */
    PMU->enableBattVoltageMeasure();     /* Voltaje de la bateria */

    /* Imprimir estado de todos los canales de alimentacion */
    Serial.printf("=========================================\n");
    if (PMU->isChannelAvailable(XPOWERS_DCDC1)) {
        Serial.printf("DC1  : %s   Voltage: %04u mV \n",  PMU->isPowerChannelEnable(XPOWERS_DCDC1)  ? "+" : "-",  PMU->getPowerChannelVoltage(XPOWERS_DCDC1));
    }
    if (PMU->isChannelAvailable(XPOWERS_DCDC2)) {
        Serial.printf("DC2  : %s   Voltage: %04u mV \n",  PMU->isPowerChannelEnable(XPOWERS_DCDC2)  ? "+" : "-",  PMU->getPowerChannelVoltage(XPOWERS_DCDC2));
    }
    if (PMU->isChannelAvailable(XPOWERS_DCDC3)) {
        Serial.printf("DC3  : %s   Voltage: %04u mV \n",  PMU->isPowerChannelEnable(XPOWERS_DCDC3)  ? "+" : "-",  PMU->getPowerChannelVoltage(XPOWERS_DCDC3));
    }
    if (PMU->isChannelAvailable(XPOWERS_DCDC4)) {
        Serial.printf("DC4  : %s   Voltage: %04u mV \n",  PMU->isPowerChannelEnable(XPOWERS_DCDC4)  ? "+" : "-",  PMU->getPowerChannelVoltage(XPOWERS_DCDC4));
    }
    if (PMU->isChannelAvailable(XPOWERS_DCDC5)) {
        Serial.printf("DC5  : %s   Voltage: %04u mV \n",  PMU->isPowerChannelEnable(XPOWERS_DCDC5)  ? "+" : "-",  PMU->getPowerChannelVoltage(XPOWERS_DCDC5));
    }
    if (PMU->isChannelAvailable(XPOWERS_LDO2)) {
        Serial.printf("LDO2 : %s   Voltage: %04u mV \n",  PMU->isPowerChannelEnable(XPOWERS_LDO2)   ? "+" : "-",  PMU->getPowerChannelVoltage(XPOWERS_LDO2));
    }
    if (PMU->isChannelAvailable(XPOWERS_LDO3)) {
        Serial.printf("LDO3 : %s   Voltage: %04u mV \n",  PMU->isPowerChannelEnable(XPOWERS_LDO3)   ? "+" : "-",  PMU->getPowerChannelVoltage(XPOWERS_LDO3));
    }
    if (PMU->isChannelAvailable(XPOWERS_ALDO1)) {
        Serial.printf("ALDO1: %s   Voltage: %04u mV \n",  PMU->isPowerChannelEnable(XPOWERS_ALDO1)  ? "+" : "-",  PMU->getPowerChannelVoltage(XPOWERS_ALDO1));
    }
    if (PMU->isChannelAvailable(XPOWERS_ALDO2)) {
        Serial.printf("ALDO2: %s   Voltage: %04u mV \n",  PMU->isPowerChannelEnable(XPOWERS_ALDO2)  ? "+" : "-",  PMU->getPowerChannelVoltage(XPOWERS_ALDO2));
    }
    if (PMU->isChannelAvailable(XPOWERS_ALDO3)) {
        Serial.printf("ALDO3: %s   Voltage: %04u mV \n",  PMU->isPowerChannelEnable(XPOWERS_ALDO3)  ? "+" : "-",  PMU->getPowerChannelVoltage(XPOWERS_ALDO3));
    }
    if (PMU->isChannelAvailable(XPOWERS_ALDO4)) {
        Serial.printf("ALDO4: %s   Voltage: %04u mV \n",  PMU->isPowerChannelEnable(XPOWERS_ALDO4)  ? "+" : "-",  PMU->getPowerChannelVoltage(XPOWERS_ALDO4));
    }
    if (PMU->isChannelAvailable(XPOWERS_BLDO1)) {
        Serial.printf("BLDO1: %s   Voltage: %04u mV \n",  PMU->isPowerChannelEnable(XPOWERS_BLDO1)  ? "+" : "-",  PMU->getPowerChannelVoltage(XPOWERS_BLDO1));
    }
    if (PMU->isChannelAvailable(XPOWERS_BLDO2)) {
        Serial.printf("BLDO2: %s   Voltage: %04u mV \n",  PMU->isPowerChannelEnable(XPOWERS_BLDO2)  ? "+" : "-",  PMU->getPowerChannelVoltage(XPOWERS_BLDO2));
    }
    Serial.printf("=========================================\n");


    /* Configurar tiempo de apagado por pulsacion de tecla */
    PMU->setPowerKeyPressOffTime(XPOWERS_POWEROFF_4S);  /* Mantener 4 segundos para apagar */
    uint8_t opt = PMU->getPowerKeyPressOffTime();
    Serial.print("PowerKeyPressOffTime:");
    switch (opt) {
    case XPOWERS_POWEROFF_4S: Serial.println("4 Second");
        break;
    case XPOWERS_POWEROFF_6S: Serial.println("6 Second");
        break;
    case XPOWERS_POWEROFF_8S: Serial.println("8 Second");
        break;
    case XPOWERS_POWEROFF_10S: Serial.println("10 Second");
        break;
    default:
        break;
    }
#endif
    return true;
}

/* ================================================================
 *  FUNCION: disablePeripherals()
 *  Apaga canales de alimentacion no utilizados.
 * ================================================================ */

/**
 * @brief Desactiva canales de alimentacion no utilizados en la placa.
 * @details Solo apaga canales en el T-Beam S3 BPF (GPS, SD, fuente externa).
 *          Util para ahorrar energia cuando los perifericos no se necesitan.
 */
void disablePeripherals()
{

#ifdef HAS_PMU
    if (!PMU)return;    /* Si no hay PMU, no hay nada que desactivar */
#if defined(T_BEAM_S3_BPF)
    PMU->disablePowerOutput(XPOWERS_ALDO4);    /* Apagar GPS */
    PMU->disablePowerOutput(XPOWERS_ALDO2);    /* Apagar SD */
    PMU->disablePowerOutput(XPOWERS_DCDC3);    /* Apagar fuente externa */
    PMU->disablePowerOutput(XPOWERS_DCDC5);
    PMU->disablePowerOutput(XPOWERS_ALDO1);    /* Apagar sensor */
#endif
#endif


}

/* ================================================================
 *  FUNCION: loopPMU()
 *  Procesa interrupciones del PMU en el loop principal.
 * ================================================================ */

/**
 * @brief Procesa las interrupciones pendientes del PMU.
 * @details Si pmuInterrupt es true (puesto por la ISR), lee el registro
 *          de estado del PMU e imprime en serial que evento ocurrio:
 *          - VBUS insertado/removido (carga USB)
 *          - Bateria insertada/removida
 *          - Tecla de power pulsada cortamente/largo tiempo
 *          Limpia los flags de interrupcion para permitir los siguientes eventos.
 */
void loopPMU()
{
#ifdef HAS_PMU
    if (!PMU) {
        return;     /* No hay PMU: retornar sin hacer nada */
    }
    if (!pmuInterrupt) {
        return;     /* No hay interrupcion pendiente: retornar */
    }

    pmuInterrupt = false;   /* Limpiar flag de interrupcion (prevenir re-entrancia) */

    /* Leer registro de estado de interrupcion del PMU */
    uint32_t status = PMU->getIrqStatus();
    Serial.print("STATUS => HEX:");
    Serial.print(status, HEX);     /* Imprimir en hexadecimal */
    Serial.print(" BIN:");
    Serial.println(status, BIN);   /* Imprimir en binario para analisis de bits */

    /* Verificar cada tipo de interrupcion individualmente */
    if (PMU->isVbusInsertIrq()) {
        Serial.println("isVbusInsert");        /* VBUS insertado: cable USB conectado */
    }
    if (PMU->isVbusRemoveIrq()) {
        Serial.println("isVbusRemove");        /* VBUS removido: cable USB desconectado */
    }
    if (PMU->isBatInsertIrq()) {
        Serial.println("isBatInsert");         /* Bateria insertada */
    }
    if (PMU->isBatRemoveIrq()) {
        Serial.println("isBatRemove");         /* Bateria removida */
    }
    if (PMU->isPekeyShortPressIrq()) {
        Serial.println("isPekeyShortPress");   /* Tecla power: pulsacion corta */
    }
    if (PMU->isPekeyLongPressIrq()) {
        Serial.println("isPekeyLongPress");    /* Tecla power: pulsacion larga */
    }
    /* Interrupciones de carga (comentadas) */
 /*   if (PMU->isBatChagerDoneIrq()) {
        Serial.println("isBatChagerDone");     // Carga completada
    }
    if (PMU->isBatChagerStartIrq()) {
        Serial.println("isBatChagerStart");    // Carga iniciada
    }*/

    PMU->clearIrqStatus();     /* Limpiar registro de interrupciones para permitir las siguientes */
#endif
}

/* ================================================================
 *  FUNCION: beginDisplay()
 *  Inicializa el display OLED y muestra pantalla de bienvenida.
 * ================================================================ */

/**
 * @brief Inicializa el display OLED via I2C y muestra "LilyGo LoRa".
 * @return true si el display fue encontrado en la direccion I2C configurada.
 *
 * @details Flujo:
 *            1. Enviar trama I2C a la direccion del display (0x3C por defecto).
 *            2. Si responde (ACK), crear instancia del display con U8g2.
 *            3. Mostrar texto "LilyGo" con fuente grande.
 *            4. Dibujar lineas decorativas (H-line y V-line).
 *            5. Mostrar "LoRa" con fuente diferente.
 *            6. Mantener la pantalla 3 segundos antes de continuar.
 */
bool beginDisplay()
{
    Wire.beginTransmission(DISPLAY_ADDR);   /* Enviar direccion I2C del display */
    if (Wire.endTransmission() == 0) {      /* 0 = ACK recibido: display encontrado */
        Serial.printf("Find Display model at 0x%X address\n", DISPLAY_ADDR);

        /* Crear instancia del display con U8g2 */
        u8g2 = new DISPLAY_MODEL(U8G2_R0, U8X8_PIN_NONE);  /* R0 = orientacion normal */
        u8g2->begin();                          /* Inicializar display */
        u8g2->clearBuffer();                    /* Limpiar buffer grafico */

        /* Dibujar "LilyGo" con fuente grande (19px) */
        u8g2->setFont(u8g2_font_inb19_mr);     /* Fuente bitmap inline bold 19px */
        u8g2->drawStr(0, 30, "LilyGo");        /* Texto en posicion (0, 30) */

        /* Lineas decorativas alrededor del texto */
        u8g2->drawHLine(2, 35, 47);            /* Linea horizontal bajo "LilyGo" */
        u8g2->drawHLine(3, 36, 47);            /* Segunda linea horizontal (efecto sombra) */
        u8g2->drawVLine(45, 32, 12);           /* Linea vertical derecha */
        u8g2->drawVLine(46, 33, 12);           /* Segunda linea vertical (efecto sombra) */

        /* Dibujar "LoRa" con fuente diferente */
        u8g2->setFont(u8g2_font_inb19_mf);     /* Fuente bitmap inline bold 19px (variante) */
        u8g2->drawStr(58, 60, "LoRa");         /* Texto en posicion (58, 60) */

        u8g2->sendBuffer();                     /* Enviar buffer al display fisico */
        u8g2->setFont(u8g2_font_fur11_tf);     /* Cambiar a fuente menor para uso posterior */
        delay(3000);                            /* Mantener pantalla 3 segundos */
        return true;                            /* Display inicializado correctamente */
    }

    Serial.printf("Warning: Failed to find Display at 0x%0X address\n", DISPLAY_ADDR);
    return false;   /* Display no encontrado en la direccion I2C */
}


/* ================================================================
 *  FUNCION: beginSDCard()
 *  Inicializa la tarjeta SD via SPI.
 * ================================================================ */

/**
 * @brief Inicializa la tarjeta SD conectada via SPI.
 * @return true si la SD fue detectada e inicializada correctamente.
 *
 * @details Solo intenta inicializar si SDCARD_CS esta definido
 *          (la placa tiene soporte para SD). Imprime el tamano
 *          de la tarjeta en GB si la inicializacion es exitosa.
 */
bool beginSDCard()
{
#ifdef SDCARD_CS
    if (SD.begin(SDCARD_CS, SDCardSPI)) {   /* Iniciar SD con CS y bus SPI dedicado */
        uint32_t cardSize = SD.cardSize() / (1024 * 1024);  /* Tamano en MB */
        Serial.print("Sd Card init succeeded, The current available capacity is ");
        Serial.print(cardSize / 1024.0);    /* Convertir a GB */
        Serial.println(" GB");
        return true;
    } else {
        Serial.println("Warning: Failed to init Sd Card");
    }
#endif
    return false;   /* SD no disponible o no inicializada */
}

/* ================================================================
 *  FUNCION: beginWiFi()
 *  Crea un punto de acceso WiFi (Access Point).
 * ================================================================ */

/**
 * @brief Inicia un Access Point WiFi con el nombre de la placa.
 * @details Crea una red WiFi abierta con el nombre definido en
 *          BOARD_VARIANT_NAME (ej: "T-Beam"). Esto permite
 *          conectarse al dispositivo desde un telefono o PC.
 *          La direccion IP del AP se imprime en serial.
 */
void beginWiFi()
{
    if (!WiFi.softAP(BOARD_VARIANT_NAME)) {    /* Crear AP con nombre de la placa */
        log_e("Soft AP creation failed.");     /* Error: AP no se pudo crear */
    }
    IPAddress myIP = WiFi.softAPIP();          /* Obtener IP del AP (tipicamente 192.168.4.1) */
    Serial.print("AP IP address: ");
    Serial.println(myIP);
}


/* ================================================================
 *  FUNCION: printWakeupReason()
 *  Muestra la razon por la que el ESP32 se desperto del deep sleep.
 * ================================================================ */

/**
 * @brief Imprime en serial la causa del despertar del ESP32.
 * @details Util para depuracion: indica si el ESP32 se desperto por:
 *          - Timer (deep sleep normal)
 *          - Senal externa (RTC_IO o RTC_CNTL)
 *          - Touchpad
 *          - Programa ULP (Ultra Low Power)
 *          - Reset normal (no desde deep sleep)
 */
void printWakeupReason()
{
#ifdef ESP32
    Serial.print("Reset reason:");
    esp_sleep_wakeup_cause_t wakeup_reason;    /* Variable para la causa del despertar */
    wakeup_reason = esp_sleep_get_wakeup_cause();  /* Obtener causa del despertar */
    switch (wakeup_reason) {
    case ESP_SLEEP_WAKEUP_UNDEFINED:
        Serial.println(" In case of deep sleep, reset was not caused by exit from deep sleep");
        break;
    case ESP_SLEEP_WAKEUP_ALL :
        break;
    case ESP_SLEEP_WAKEUP_EXT0 :
        Serial.println("Wakeup caused by external signal using RTC_IO");
        break;
    case ESP_SLEEP_WAKEUP_EXT1 :
        Serial.println("Wakeup caused by external signal using RTC_CNTL");
        break;
    case ESP_SLEEP_WAKEUP_TIMER :
        Serial.println("Wakeup caused by timer");
        break;
    case ESP_SLEEP_WAKEUP_TOUCHPAD :
        Serial.println("Wakeup caused by touchpad");
        break;
    case ESP_SLEEP_WAKEUP_ULP :
        Serial.println("Wakeup caused by ULP program");
        break;
    default :
        Serial.printf("Wakeup was not caused by deep sleep: %d\n", wakeup_reason);
        break;
    }
#endif
}


/* ================================================================
 *  FUNCION: getChipInfo()
 *  Obtiene y muestra informacion del hardware ESP32/STM32.
 * ================================================================ */

/**
 * @brief Obtiene informacion del chip y la imprime en serial.
 * @details Para ESP32: modelo, revision, frecuencia, flash, PSRAM, MAC.
 *          Para STM32: UID unico del chip.
 *          Esta informacion se usa para depuracion y se almacena en devInfo.
 */
void getChipInfo()
{
#if defined(ARDUINO_ARCH_ESP32)

    Serial.println("-----------------------------------");

    printWakeupReason();    /* Imprimir razon del despertar */

#if defined(CONFIG_IDF_TARGET_ESP32)  ||  defined(CONFIG_IDF_TARGET_ESP32S3)
    /* Solo ESP32 y ESP32-S3 tienen PSRAM externa */
    if (psramFound()) {
        uint32_t psram = ESP.getPsramSize();                    /* Obtener tamano PSRAM en bytes */
        devInfo.psramSize = psram / 1024.0 / 1024.0;            /* Convertir a MB */
        Serial.printf("PSRAM is enable! PSRAM: %.2fMB\n", devInfo.psramSize);
    } else {
        Serial.println("PSRAM is disable!");
        devInfo.psramSize = 0;
    }
#endif

    /* Obtener informacion de la memoria flash */
    Serial.print("Flash:");
    devInfo.flashSize       = ESP.getFlashChipSize() / 1024.0 / 1024.0;  /* Tamano en MB */
    devInfo.flashSpeed      = ESP.getFlashChipSpeed() / 1000 / 1000;      /* Velocidad en MHz */
    devInfo.chipModel       = ESP.getChipModel();          /* Modelo del chip (string) */
    devInfo.chipModelRev    = ESP.getChipRevision();       /* Revision del silicon */
    devInfo.chipFreq        = ESP.getCpuFreqMHz();         /* Frecuencia del CPU */

    Serial.print(devInfo.flashSize);
    Serial.println(" MB");
    Serial.print("Flash speed:");
    Serial.print(devInfo.flashSpeed);
    Serial.println(" M");
    Serial.print("Model:");

    Serial.println(devInfo.chipModel);
    Serial.print("Chip Revision:");
    Serial.println(devInfo.chipModelRev);
    Serial.print("Freq:");
    Serial.print(devInfo.chipFreq);
    Serial.println(" MHZ");
    Serial.print("SDK Ver:");
    Serial.println(ESP.getSdkVersion());    /* Version de ESP-IDF */
    Serial.print("DATE:");
    Serial.println(__DATE__);               /* Fecha de compilacion */
    Serial.print("TIME:");
    Serial.println(__TIME__);               /* Hora de compilacion */

    Serial.print("EFUSE MAC: ");
    Serial.print( ESP.getEfuseMac(), HEX);  /* MAC address unica del chip */
    Serial.println();

    Serial.println("-----------------------------------");

#elif defined(ARDUINO_ARCH_STM32)
    /* En STM32, obtener UID unico de 96 bits */
    uint32_t uid[3];                        /* Arreglo de 3 palabras de 32 bits */

    uid[0] = HAL_GetUIDw0();               /* Palabra 0 del UID */
    uid[1] = HAL_GetUIDw1();               /* Palabra 1 del UID */
    uid[2] = HAL_GetUIDw2();               /* Palabra 2 del UID */
    Serial.print("STM UID: 0X");
    Serial.print( uid[0], HEX);            /* Imprimir UID en hexadecimal */
    Serial.print( uid[1], HEX);
    Serial.print( uid[2], HEX);
    Serial.println();
#endif
}



/* ================================================================
 *  FUNCION: setupBoards() - PUNTO DE ENTRADA PRINCIPAL
 *  Orquesta la inicializacion completa del hardware.
 * ================================================================ */

/**
 * @brief Funcion principal de inicializacion del hardware.
 * @param[in] disable_u8g2  Si es true, omite la inicializacion del display OLED.
 * @details Secuencia de inicializacion completa:
 *            1. Serial a 115200 baud (monitor serial)
 *            2. getChipInfo(): imprime info del chip
 *            3. SPI: configura pines para LoRa
 *            4. SPI SD: configura bus SPI dedicado para SD (si existe)
 *            5. I2C: inicializa bus I2C y escanea dispositivos
 *            6. GPS: configura UART para modulo GPS
 *            7. OLED_RST: secuencia de reset del display (si tiene pin de reset)
 *            8. LED: configura LED indicador
 *            9. GPS_EN/RST: habilita y resetea modulo GPS
 *           10. PMU: inicializa gestion de energia
 *           11. SD: inicializa tarjeta SD
 *           12. Display: muestra pantalla de bienvenida
 *           13. WiFi: crea Access Point
 *           14. GPS: inicializa modulo GPS (solo en T-Beam BPF)
 */
void setupBoards(bool disable_u8g2 )
{
    Serial.begin(115200);           /* Iniciar monitor serial a 115200 baud */

    // while (!Serial);              /* Esperar a que se abra el monitor (descomentar para depuracion) */

    Serial.println("setupBoards"); /* Indiciar inicio de configuracion */

    getChipInfo();                  /* Imprimir informacion del chip */

    /* --- Inicializar bus SPI para LoRa --- */
#if defined(ARDUINO_ARCH_ESP32)
    SPI.begin(RADIO_SCLK_PIN, RADIO_MISO_PIN, RADIO_MOSI_PIN);  /* Configurar SPI con pines del LoRa */
#elif defined(ARDUINO_ARCH_STM32)
    SPI.setMISO(RADIO_MISO_PIN);    /* Configurar MISO */
    SPI.setMOSI(RADIO_MOSI_PIN);    /* Configurar MOSI */
    SPI.setSCLK(RADIO_SCLK_PIN);   /* Configurar SCLK */
    SPI.begin();                    /* Iniciar bus SPI */
#endif

    /* --- Inicializar bus SPI para SD (si la placa la tiene) --- */
#ifdef HAS_SDCARD
    SDCardSPI.begin(SDCARD_SCLK, SDCARD_MISO, SDCARD_MOSI);  /* SPI dedicado a la SD */
#endif

    /* --- Inicializar bus I2C primario y escanear dispositivos --- */
#ifdef I2C_SDA
    Wire.begin(I2C_SDA, I2C_SCL);  /* Iniciar I2C con pines configurados */
    scanDevices(&Wire);             /* Escanear y listar dispositivos I2C detectados */
#endif

    /* --- Inicializar bus I2C secundario (si la placa lo tiene) --- */
#ifdef I2C1_SDA
    Wire1.begin(I2C1_SDA, I2C1_SCL);   /* Bus I2C secundario (ej: PMU en S3 Supreme) */
#endif

    /* --- Inicializar UART para GPS --- */
#ifdef HAS_GPS
#if defined(ARDUINO_ARCH_ESP32)
    SerialGPS.begin(GPS_BAUD_RATE, SERIAL_8N1, GPS_RX_PIN, GPS_TX_PIN);  /* Configurar UART GPS */
#elif defined(ARDUINO_ARCH_STM32)
    SerialGPS.setRx(GPS_RX_PIN);    /* Configurar pin RX */
    SerialGPS.setTx(GPS_TX_PIN);    /* Configurar pin TX */
    SerialGPS.begin(GPS_BAUD_RATE); /* Iniciar UART GPS */
#endif // ARDUINO_ARCH_
#endif // HAS_GPS

    /* --- Reset del display OLED (si tiene pin de reset dedicado) --- */
#if OLED_RST
    pinMode(OLED_RST, OUTPUT);          /* Configurar pin como salida */
    digitalWrite(OLED_RST, HIGH); delay(20);  /* HIGH: estado normal */
    digitalWrite(OLED_RST, LOW);  delay(20);  /* LOW: reset activo */
    digitalWrite(OLED_RST, HIGH); delay(20);  /* HIGH: liberar reset */
#endif

    /* --- Configurar LED indicador --- */
#ifdef BOARD_LED
    /*
    * T-Beam LED defaults to low level as turn on,
    * so it needs to be forced to pull up
    * * * * */
#if LED_ON == LOW
    /* En T-Beam, el LED se enciende con LOW. Liberar hold del GPIO */
#if defined(ARDUINO_ARCH_ESP32)
    gpio_hold_dis((gpio_num_t)BOARD_LED);  /* Liberar pin retenido por deep sleep */
#endif //ARDUINO_ARCH_ESP32
#endif

    pinMode(BOARD_LED, OUTPUT);             /* Configurar pin LED como salida */
    digitalWrite(BOARD_LED, LED_ON);        /* Encender LED (indica que arranco) */
#endif

    /* --- Habilitar modulo GPS --- */
#ifdef GPS_EN_PIN
    pinMode(GPS_EN_PIN, OUTPUT);            /* Configurar pin de habilitacion */
    digitalWrite(GPS_EN_PIN, HIGH);         /* HIGH: GPS habilitado */
#endif

    /* --- Resetear modulo GPS --- */
#ifdef GPS_RST_PIN
    pinMode(GPS_RST_PIN, OUTPUT);           /* Configurar pin de reset */
    digitalWrite(GPS_RST_PIN, HIGH);        /* HIGH: GPS operativo */
#endif


    /* --- Comandos de reinicio para GPS en STM32 --- */
#if defined(ARDUINO_ARCH_STM32)
    SerialGPS.println("@GSR"); delay(300);  /* Enviar comando @GSR 5 veces */
    SerialGPS.println("@GSR"); delay(300);  /* (requisito del modulo GPS en T-Motion) */
    SerialGPS.println("@GSR"); delay(300);
    SerialGPS.println("@GSR"); delay(300);
    SerialGPS.println("@GSR"); delay(300);
#endif


    /* --- Habilitar regulador LDO para LoRa --- */
#ifdef RADIO_LDO_EN
    pinMode(RADIO_LDO_EN, OUTPUT);          /* Configurar pin de habilitacion LDO */
    digitalWrite(RADIO_LDO_EN, HIGH);       /* HIGH: LDO habilitado (alimenta al LoRa) */
#endif

    beginPower();       /* Inicializar PMU (AXP2101/AXP192) */

    beginSDCard();      /* Inicializar tarjeta SD (si la placa la tiene) */

    if (!disable_u8g2) {
        beginDisplay(); /* Inicializar display OLED y mostrar bienvenida */
    }

    beginWiFi();        /* Crear Access Point WiFi */

    /* Inicializar GPS solo en T-Beam BPF (otros modelos lo inicializan en setup()) */
#ifdef HAS_GPS
#ifdef T_BEAM_S3_BPF
    find_gps = beginGPS();  /* Intentar detectar e inicializar modulo GPS L76K */
#endif
#endif

    Serial.println("init done . ");    /* Indicar que la inicializacion se completo */
}


/* ================================================================
 *  FUNCION: printResult()
 *  Muestra el estado de los perifericos en serial y OLED.
 * ================================================================ */

/**
 * @brief Imprime en serial y muestra en OLED el estado de todos los perifericos.
 * @param[in] radio_online  Estado del modulo LoRa (true = detectado y funcionando).
 * @details En el OLED muestra: nombre de la placa, estado de Display, SD, Radio, PMU.
 *          Mantiene la pantalla 2 segundos antes de continuar.
 */
void printResult(bool radio_online)
{
    Serial.print("Radio        : ");
    Serial.println((radio_online) ? "+" : "-");    /* "+" = detectado, "-" = no detectado */

#if defined(CONFIG_IDF_TARGET_ESP32)  ||  defined(CONFIG_IDF_TARGET_ESP32S3)

    Serial.print("PSRAM        : ");
    Serial.println((psramFound()) ? "+" : "-");

    Serial.print("Display      : ");
    Serial.println(( u8g2) ? "+" : "-");    /* u8g2 es NULL si no se detecto display */

#ifdef HAS_SDCARD
    Serial.print("Sd Card      : ");
    Serial.println((SD.cardSize() != 0) ? "+" : "-");  /* cardSize() == 0 si no hay SD */
#endif

#ifdef HAS_PMU
    Serial.print("Power        : ");
    Serial.println(( PMU ) ? "+" : "-");    /* PMU es NULL si no se detecto */
#endif

#ifdef HAS_GPS
#ifdef T_BEAM_S3_BPF
    Serial.print("GPS          : ");
    Serial.println(( find_gps ) ? "+" : "-");  /* find_gps = true si GPS inicializado */
#endif
#endif

    /* Mostrar estado en el display OLED */
    if (u8g2) {

        u8g2->clearBuffer();                         /* Limpiar buffer grafico */

        /* Titulo: nombre de la placa centrado */
        u8g2->setFont(u8g2_font_NokiaLargeBold_tf);  /* Fuente Nokia bold */
        uint16_t str_w =  u8g2->getStrWidth(BOARD_VARIANT_NAME);
        u8g2->drawStr((u8g2->getWidth() - str_w) / 2, 16, BOARD_VARIANT_NAME);  /* Centrado */
        u8g2->drawHLine(5, 21, u8g2->getWidth() - 5);  /* Linea horizontal separadora */

        /* Primera columna: Display y SD */
        u8g2->drawStr( 0, 38, "Disp:");     u8g2->drawStr( 45, 38, ( u8g2) ? "+" : "-");

#ifdef HAS_SDCARD
        u8g2->drawStr( 0, 54, "SD :");      u8g2->drawStr( 45, 54, (SD.cardSize() != 0) ? "+" : "-");
#endif

        /* Segunda columna: Radio y PMU */
        u8g2->drawStr( 62, 38, "Radio:");    u8g2->drawStr( 120, 38, ( radio_online ) ? "+" : "-");

#ifdef HAS_PMU
        u8g2->drawStr( 62, 54, "Power:");    u8g2->drawStr( 120, 54, ( PMU ) ? "+" : "-");
#endif

        u8g2->sendBuffer();         /* Enviar buffer al display */

        delay(2000);                /* Mantener pantalla 2 segundos */
    }
#endif
}



/* ================================================================
 *  FUNCION: flashLed()
 *  Parpadea el LED de la placa con debounce.
 * ================================================================ */

/* Variables estaticas para el debounce del LED */
static uint8_t ledState = LOW;                     /* Estado actual del LED */
static const uint32_t debounceDelay = 50;          /* Delay de debounce: 50ms */
static uint32_t lastDebounceTime = 0;              /* Timestamp del ultimo cambio */

/**
 * @brief Alterna el estado del LED con debounce de 50ms.
 * @details Si ha pasado mas de 50ms desde el ultimo cambio,
 *          invierte el estado del LED. Esto crea un efecto
 *          de parpadeo cuando se llama repetidamente.
 */
void flashLed()
{
#ifdef BOARD_LED
    if ((millis() - lastDebounceTime) > debounceDelay) {
        ledState = !ledState;              /* Invertir estado del LED */
        if (ledState) {
            digitalWrite(BOARD_LED, LED_ON);   /* Encender LED */
        } else {
            digitalWrite(BOARD_LED, !LED_ON);  /* Apagar LED (invertir nivel) */
        }
        lastDebounceTime = millis();        /* Actualizar timestamp */
    }
#endif
}


/* ================================================================
 *  FUNCION: scanDevices()
 *  Escanea el bus I2C buscando dispositivos conectados.
 * ================================================================ */

/**
 * @brief Escanea un bus I2C en busca de dispositivos conectados.
 * @param[in] w  Puntero al bus I2C a escanear (Wire o Wire1).
 * @details Recorre todas las direcciones I2C (1-126) y verifica
 *          si hay un dispositivo respondiendo (ACK). Para cada
 *          dispositivo encontrado, identifica el tipo por su direccion:
 *            - 0x76/0x77: Sensor BMX280 (temperatura/presion)
 *            - 0x34: PMU AXP192/AXP2101 (gestion de energia)
 *            - 0x3C: Display SSD1306/SH1106
 *            - 0x51: RTC PCF8563 (reloj en tiempo real)
 *            - 0x1C: Sensor magnetometro QMC6310
 */
void scanDevices(TwoWire *w)
{
    uint8_t err, addr;                      /* Variables para codigo de error y direccion */
    int nDevices = 0;                       /* Contador de dispositivos encontrados */
    uint32_t start = 0;                     /* Timestamp para timeout */

    Serial.println("I2C Devices scanning");
    for (addr = 1; addr < 127; addr++) {    /* Recorrer direcciones 1 a 126 */
        start = millis();
        w->beginTransmission(addr);         /* Iniciar transmision I2C a esta direccion */
        delay(2);                           /* Esperar 2ms para estabilizacion */
        err = w->endTransmission();         /* Finalizar transmision y leer respuesta */
        if (err == 0) {                     /* 0 = ACK recibido: dispositivo encontrado */
            nDevices++;
            switch (addr) {
            case 0x77:
            case 0x76:
                Serial.println("\tFind BMX280 Sensor!");       /* Sensor de temperatura/presion */
                break;
            case 0x34:
                Serial.println("\tFind AXP192/AXP2101 PMU!");  /* Power Management Unit */
                break;
            case 0x3C:
                Serial.println("\tFind SSD1306/SH1106 dispaly!");  /* Display OLED */
                break;
            case 0x51:
                Serial.println("\tFind PCF8563 RTC!");         /* Reloj en tiempo real */
                break;
            case 0x1C:
                Serial.println("\tFind QMC6310 MAG Sensor!");  /* Magnetometro */
                break;
            default:
                Serial.print("\tI2C device found at address 0x");
                if (addr < 16) {
                    Serial.print("0");     /* Prefijo cero para direcciones de 1 digito */
                }
                Serial.print(addr, HEX);   /* Imprimir direccion en hexadecimal */
                Serial.println(" !");
                break;
            }

        } else if (err == 4) {
            /* err == 4: error desconocido en la transmision I2C */
            Serial.print("Unknow error at address 0x");
            if (addr < 16) {
                Serial.print("0");
            }
            Serial.println(addr, HEX);
        }
    }
    if (nDevices == 0)
        Serial.println("No I2C devices found\n");

    Serial.println("Scan devices done.");
    Serial.println("\n");
}


/* ================================================================
 *  FUNCION: beginGPS()
 *  Inicializa el modulo GPS L76K via comandos NMEA.
 * ================================================================ */

#ifdef HAS_GPS
/**
 * @brief Inicializa el modulo GPS L76K via comandos NMEA via UART.
 * @return true si el GPS respondio correctamente (detecto L76K).
 *
 * @details Flujo de inicializacion:
 *            1. Abrir UART a 9600 baud (velocidad por defecto del L76K).
 *            2. Intentar 3 veces detectar el modulo:
 *               a. Enviar $PCAS03 para detener transmision NMEA.
 *               b. Enviar $PCAS06 para obtener version del firmware.
 *               c. Esperar respuesta que empiece con "$GPTXT,01,01,02".
 *            3. Si se detecto, configurar:
 *               - $PCAS04,5: habilitar GPS + GLONASS (dual-constelacion).
 *               - $PCAS03,1,0,0,0,1: solicitar solo sentencias RMC y GGA.
 *               - $PCAS11,3: modo vehiculo (mejor precision en movimiento).
 *            4. Retornar true si el L76K fue detectado.
 *
 *          Comandos NMEA usados:
 *            - $PCAS03: habilita/deshabilita sentencias NMEA.
 *            - $PCAS06: solicita informacion de version del firmware.
 *            - $PCAS04: selecciona constelaciones GNSS.
 *            - $PCAS11: configura el modo de operacion.
 */
bool beginGPS()
{
    /* Abrir UART para comunicacion con el GPS */
    SerialGPS.begin(GPS_BAUD_RATE, SERIAL_8N1, GPS_RX_PIN, GPS_TX_PIN);

    bool result = false;        /* Flag de exito */
    uint32_t startTimeout;      /* Timeout para cada intento */

    /* Intentar detectar el modulo GPS (maximo 3 intentos) */
    for (int i = 0; i < 3; ++i) {
        /* Detener todas las sentencias NMEA activas */
        SerialGPS.write("$PCAS03,0,0,0,0,0,0,0,0,0,0,,,0,0*02\r\n");
        delay(5);   /* Esperar 5ms para que el GPS procese el comando */

        /* Obtener informacion de version del firmware */
        startTimeout = millis() + 3000;    /* Timeout: 3 segundos */
        Serial.print("Try to init L76K . Wait stop .");

        /* Vaciar buffer de recepcion mientras se espera */
        while (SerialGPS.available()) {
            Serial.print(".");
            SerialGPS.readString();        /* Leer y descartar datos pendientes */
            if (millis() > startTimeout) {
                Serial.println("Wait L76K stop NMEA timeout!");  /* Timeout: GPS no responde */
                return false;
            }
        };
        Serial.println();
        SerialGPS.flush();                 /* Esperar a que se envien todos los bytes */
        delay(200);                        /* Esperar 200ms */

        /* Enviar comando para obtener version del firmware */
        SerialGPS.write("$PCAS06,0*1B\r\n");
        startTimeout = millis() + 500;     /* Timeout: 500ms */
        String ver = "";

        /* Esperar respuesta del GPS */
        while (!SerialGPS.available()) {
            if (millis() > startTimeout) {
                Serial.println("Get L76K timeout!");  /* GPS no respondio */
                return false;
            }
        }
        SerialGPS.setTimeout(10);          /* Timeout de lectura: 10ms */
        ver = SerialGPS.readStringUntil('\n');  /* Leer hasta salto de linea */

        /* Verificar si la respuesta indica un L76K */
        if (ver.startsWith("$GPTXT,01,01,02")) {
            Serial.println("L76K GNSS init succeeded, using L76K GNSS Module\n");
            result = true;
            break;  /* GPS detectado: salir del loop de reintentos */
        }
        delay(500);    /* Esperar 500ms antes del siguiente intento */
    }

    /* Configurar el GPS despues de la deteccion exitosa */
    SerialGPS.write("$PCAS04,5*1C\r\n");   /* Habilitar GPS + GLONASS (dual-constelacion) */
    delay(250);

    SerialGPS.write("$PCAS03,1,0,0,0,1,0,0,0,0,0,,,0,0*02\r\n");
    /* Solo solicitar sentencias RMC (posicion) y GGA (calidad de fix) */
    delay(250);

    SerialGPS.write("$PCAS11,3*1E\r\n");   /* Modo vehiculo: mejor precision en movimiento */
    return result;  /* Retornar si el GPS fue detectado correctamente */
}
#endif