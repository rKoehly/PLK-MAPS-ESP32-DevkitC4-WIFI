#ifndef FE_READ_MANAGER_H
#define FE_READ_MANAGER_H

#include <Arduino.h>

// =========================================================================
// HARDWARE & FIRMWARE IDENTIFICATION
// =========================================================================
#define BOARD_NAME "ESP32_WROOM_32U"
#define FIRMWARE_VERSION "v1.2.0"

// =========================================================================
// SYSTEM LIMITS & BUFFER SIZES
// =========================================================================
#define MAX_GROUPS 4
#define MAX_SIGNALS 96
#define MAX_RECORDED_NOTES 128

// =========================================================================
// DATA STRUCTURES (Matching FE_Read_Manager.cpp)
// =========================================================================

// Hardware pinout & acquisition mode configuration
struct FirmwareReadEvent {
    char AcquisitionMode;   // 'M' = Matrix (Read x Feed), 'D' = Direct
    char sigReadType;       // 'A' = Analog, 'D' = Digital
    uint8_t readNb;         // Number of read pins (max 8)
    uint8_t feedNb;         // Number of feed pins (max 12)
    uint16_t sigReadNb;     // Total active signals
    uint8_t readPins[8];
    uint8_t feedPins[12];
};

// Group DSP, Event, and MIDI Mapping configuration
struct FE_Sent {
    char outMode;           // 'G' = Group, 'I' = Index, 'E' = Event, 'M' = Mapping
    uint32_t reportInterval;

    char DSPType;
    char DSPSubType;
    int16_t DSP_params[4];

    char EventType;
    char EventSubType;
    int16_t Event_params[4];

    char MappingCat;
    char MappingType;
    char MappingSubType;
    int16_t Mapping_params[4];
};

// Per-sensor individual MIDI & threshold settings
struct SensorCustomConfig {
    byte midiChannel;       // 1 - 16
    byte baseNote;          // 0 - 127
    byte threshold;         // Trigger threshold
};

// Dynamic state tracking per sensor
struct ReadSignal {
    uint16_t lastVal;
    bool isTriggered;

    void initialize() {
        lastVal = 0;
        isTriggered = false;
    }
};

// Static Looper event structure
struct StepNote {
    uint16_t stepTime;
    byte note;
    byte velocity;
    byte channel;
};

// =========================================================================
// EXTERN GLOBALS & FUNCTION PROTOTYPES
// =========================================================================
extern FirmwareReadEvent hardwareConfig;
extern FE_Sent groupConfigs[MAX_GROUPS];
extern ReadSignal dynamicStates[MAX_SIGNALS];
extern SensorCustomConfig sensorCustomConfigs[MAX_SIGNALS];
extern StepNote sequenceBuffer[MAX_RECORDED_NOTES];
extern byte recordedNotesCount;
extern bool isLooperRecording;
extern bool isLooperPlaying;
extern bool isConnected;
extern bool isStreamingActive;

void setupDefaultFirmware();
void handleSerialCommands();
void readAndProcessSignals();

#endif // FE_READ_MANAGER_H