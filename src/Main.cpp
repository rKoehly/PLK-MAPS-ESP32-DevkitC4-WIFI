#include "FE_Read_Manager.h"

#ifndef LED_BUILTIN
#define LED_BUILTIN 2 // LED intégrée bleue sur ESP32 DevKitC (GPIO 2)
#endif

void setup() {
    // Initialize USB Serial at 115200 baud
    Serial.begin(115200);
    
    // Configure ESP32 ADC to full 12-bit (0-4095) and full 0V - 3.3V range
    #if defined(ARDUINO_ARCH_ESP32)
        analogReadResolution(12);
        analogSetAttenuation(ADC_11db);
    #endif

    // Non-blocking wait (up to 2 seconds)
    unsigned long startWait = millis();
    while (!Serial && (millis() - startWait < 2000)) {
        delay(10);
    }

    // Initialize default sensor matrix, thresholds, and group configs
    setupDefaultFirmware();

    pinMode(LED_BUILTIN, OUTPUT);
    for (int i = 0; i < 3; i++) {
        digitalWrite(LED_BUILTIN, HIGH); // Active-high LED on ESP32
        delay(80);
        digitalWrite(LED_BUILTIN, LOW);
        delay(80);
    }
}

void loop() {
    // Continuously parse incoming Web Serial GUI commands & stream sensor data
    readAndProcessSignals();

    // Visual status indicator: LED ON when streaming is active
    digitalWrite(LED_BUILTIN, isStreamingActive ? HIGH : LOW);
}