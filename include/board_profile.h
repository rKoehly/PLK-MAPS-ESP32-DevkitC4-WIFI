#pragma once
#include <Arduino.h>

#if defined(ARDUINO_ARCH_ESP32)
    #define BOARD_NAME_STR      "ESP32"
    #define LOGIC_VOLTAGE_MV    3300
    #define DEFAULT_ADC_BITS    12
    #define MAX_READ_PINS       8
    #define MAX_FEED_PINS       12
    #define MAX_SENSORS         96
    #define MAX_LOOP_EVENTS     512
    #define SERIAL_RX_BUF_SIZE  256

    static const uint8_t DEFAULT_READ_PINS[] = {34, 35, 32, 33};
    static const uint8_t DEFAULT_FEED_PINS[] = {25, 26, 27, 14};
    #define DEFAULT_READ_COUNT  4
    #define DEFAULT_FEED_COUNT  4

#elif defined(__AVR_ATmega2560__)
    #define BOARD_NAME_STR      "MEGA2560"
    #define LOGIC_VOLTAGE_MV    5000
    #define DEFAULT_ADC_BITS    10
    #define MAX_READ_PINS       8
    #define MAX_FEED_PINS       8
    #define MAX_SENSORS         64
    #define MAX_LOOP_EVENTS     192
    #define SERIAL_RX_BUF_SIZE  128

    static const uint8_t DEFAULT_READ_PINS[] = {A0, A1, A2, A3};
    static const uint8_t DEFAULT_FEED_PINS[] = {22, 23, 24, 25};
    #define DEFAULT_READ_COUNT  4
    #define DEFAULT_FEED_COUNT  4

#elif defined(__AVR_ATmega328P__)
    #ifdef BOARD_TAG
        #define BOARD_NAME_STR  BOARD_TAG
    #else
        #define BOARD_NAME_STR  "NANO_UNO"
    #endif
    #define LOGIC_VOLTAGE_MV    5000
    #define DEFAULT_ADC_BITS    10
    #define MAX_READ_PINS       4
    #define MAX_FEED_PINS       4
    #define MAX_SENSORS         16
    #define MAX_LOOP_EVENTS     32
    #define SERIAL_RX_BUF_SIZE  96

    // A0..A3 = broches 14..17 sur ATmega328P (évite A6/A7 en sortie et D0/D1 série)
    static const uint8_t DEFAULT_READ_PINS[] = {A0, A1, A2, A3};
    static const uint8_t DEFAULT_FEED_PINS[] = {2, 3, 4, 5};
    #define DEFAULT_READ_COUNT  4
    #define DEFAULT_FEED_COUNT  4

#else
    #define BOARD_NAME_STR      "GENERIC"
    #define LOGIC_VOLTAGE_MV    5000
    #define DEFAULT_ADC_BITS    10
    #define MAX_READ_PINS       4
    #define MAX_FEED_PINS       4
    #define MAX_SENSORS         16
    #define MAX_LOOP_EVENTS     32
    #define SERIAL_RX_BUF_SIZE  96

    static const uint8_t DEFAULT_READ_PINS[] = {A0, A1, A2, A3};
    static const uint8_t DEFAULT_FEED_PINS[] = {2, 3, 4, 5};
    #define DEFAULT_READ_COUNT  4
    #define DEFAULT_FEED_COUNT  4
#endif

// Helper pour connaître la SRAM libre au démarrage (utile dans ACK B)
inline int getFreeRamBytes() {
#if defined(ARDUINO_ARCH_ESP32)
    return (int)ESP.getFreeHeap();
#elif defined(__AVR__)
    extern int __heap_start, *__brkval;
    int v;
    return (int)&v - (__brkval == 0 ? (int)&__heap_start : (int)__brkval);
#else
    return -1;
#endif
}