#include "FE_Read_Manager.h"


FirmwareReadEvent hardwareConfig;
FE_Sent groupConfigs[MAX_GROUPS];
ReadSignal dynamicStates[MAX_SIGNALS];

// --- NOUVEAU : Tables et variables statiques ---
SensorCustomConfig sensorCustomConfigs[MAX_SIGNALS];
StepNote sequenceBuffer[MAX_RECORDED_NOTES];
byte recordedNotesCount = 0;
bool isLooperRecording = false;
bool isLooperPlaying = false;
unsigned long looperStartTime = 0;

// --- ÉTAT DE LECTURE LOOPER (PORTÉE MODULE) ---
static unsigned long looperPlayStart = 0;
static bool wasPlaying = false;
static byte nextOnIdx = 0;
static bool noteOnSent[MAX_RECORDED_NOTES] = {false};
static bool noteOffSent[MAX_RECORDED_NOTES] = {false};

bool isConnected = false;
bool isStreamingActive = false;
unsigned long lastReportTime = 0;
unsigned long lastHeartbeatTime = 0;

float TEMPS_PAR_CAPTEUR_US = 200.0;

static void flushLooperActiveNoteOffs()
{
    for (byte k = 0; k < recordedNotesCount; k++)
    {
        if (noteOnSent[k] && !noteOffSent[k])
        {
            StepNote sn = sequenceBuffer[k];
            byte ch = (sn.channel > 0) ? (sn.channel - 1) : 0;

            Serial.print(F("M 0 0 MIDI "));
            Serial.print(ch);
            Serial.print(F(" NOTE_OFF "));
            Serial.print(sn.note);
            Serial.println(F(" 0"));

            noteOffSent[k] = true;
        }
    }
}

static void resetLooperPlaybackState()
{
    looperPlayStart = millis();
    nextOnIdx = 0;
    for (byte k = 0; k < MAX_RECORDED_NOTES; k++)
    {
        noteOnSent[k] = false;
        noteOffSent[k] = false;
    }
}

static void triggerPanicAllOff()
{
    isLooperPlaying = false;
    isLooperRecording = false;
    flushLooperActiveNoteOffs();
    wasPlaying = false;
    nextOnIdx = 0;

    for (uint16_t i = 0; i < MAX_SIGNALS; i++)
    {
        if (dynamicStates[i].isTriggered)
        {
            byte midiNote = sensorCustomConfigs[i].baseNote;
            byte midiChan = (sensorCustomConfigs[i].midiChannel > 0) ? (sensorCustomConfigs[i].midiChannel - 1) : 0;

            Serial.print(F("M 0 "));
            Serial.print(i);
            Serial.print(F(" MIDI "));
            Serial.print(midiChan);
            Serial.print(F(" NOTE_OFF "));
            Serial.print(midiNote);
            Serial.println(F(" 0"));

            dynamicStates[i].isTriggered = false;
        }
    }

    Serial.println(F("ACK X PANIC"));
}

void skipSpaces()
{
    while (Serial.available() > 0 && (isSpace(Serial.peek()) || Serial.peek() == '\r' || Serial.peek() == '\n'))
    {
        Serial.read();
    }
}

void handleSerialCommands()
{
    if (Serial.available() == 0)
        return;

    skipSpaces();
    if (Serial.available() == 0)
        return;

    char c = Serial.peek();

    switch (c)
    {
    case 'H':
    {
        Serial.read();
        Serial.println(F("--- HELP / PROTOCOL REFERENCE ---"));
        Serial.println(F("H                        -- Message d'aide"));
        Serial.println(F("C <0|1>                  -- Connect/Disconnect"));
        Serial.println(F("B                        -- Specs hardware"));
        Serial.println(F("S <0|1>                  -- Stream on/off"));
        Serial.println(F("T <interval_ms>          -- Intervalle de rapport"));
        Serial.println(F("M <G|I|E|M>              -- Mode de sortie (Group, Index, Event, Mapping)"));
        Serial.println(F("F <gId> <Acq> <Type> ... -- Config des broches"));
        Serial.println(F("P <gId> <OutMode> ...    -- Config DSP/Event/Mapping"));
        Serial.println(F("I S <id> <chan> <note> <thresh> -- Config individuelle capteur"));
        Serial.println(F("R <0|1>                  -- Rec Looper Off/On"));
        Serial.println(F("P <0|1>                  -- Play Looper Off/On"));
        Serial.println(F("X                        -- Panic (Stop Looper & Note Off)"));
        Serial.println(F("-----------------------------------"));
        
        while (Serial.available() > 0 && (Serial.peek() == '\r' || Serial.peek() == '\n'))
        {
            Serial.read();
        }
        break;
    }

    case 'X':
    {
        Serial.read();
        triggerPanicAllOff();
        while (Serial.available() > 0 && (Serial.peek() == '\r' || Serial.peek() == '\n'))
        {
            Serial.read();
        }
        break;
    }

    // --- NOUVEAU : Configuration individuelle d'un capteur ---
    case 'I':
    {
        Serial.read(); // Consomme le 'I'
        skipSpaces();
        char subCmd = Serial.read();
        
        if (subCmd == 'S') // Syntaxe : I S <id> <chan> <note> <thresh>
        {
            int id = Serial.parseInt();
            int chan = Serial.parseInt();
            int note = Serial.parseInt();
            int thresh = Serial.parseInt();
            
            if (id >= 0 && id < MAX_SIGNALS)
            {
                if (chan > 0) sensorCustomConfigs[id].midiChannel = (byte)chan;
                if (note >= 0) sensorCustomConfigs[id].baseNote = (byte)note;
                if (thresh > 0) sensorCustomConfigs[id].threshold = (byte)thresh;
                
                Serial.print(F("ACK I S "));
                Serial.print(id);
                Serial.print(F(" Chan "));
                Serial.print(sensorCustomConfigs[id].midiChannel);
                Serial.print(F(" Note "));
                Serial.print(sensorCustomConfigs[id].baseNote);
                Serial.print(F(" Thresh "));
                Serial.println(sensorCustomConfigs[id].threshold);
            }
        }
        
        while (Serial.available() > 0 && (Serial.peek() == '\r' || Serial.peek() == '\n'))
        {
            Serial.read();
        }
        break;
    }

    // --- NOUVEAU : Controle de l'Enregistrement Looper ---
    case 'R':
    {
        Serial.read(); // Consomme le 'R'
        skipSpaces();
        int state = Serial.parseInt();
        isLooperRecording = (state == 1);
        
        if (isLooperRecording)
        {
            recordedNotesCount = 0; // Reset du buffer au demarrage
            looperStartTime = millis();
            Serial.println(F("ACK R 1 REC_START"));
        }
        else
        {
            Serial.print(F("ACK R 0 REC_STOP Notes "));
            Serial.println(recordedNotesCount);
        }
        
        while (Serial.available() > 0 && (Serial.peek() == '\r' || Serial.peek() == '\n'))
        {
            Serial.read();
        }
        break;
    }

    case 'M':
    {
        Serial.read(); // Consomme 'M'
        while (Serial.available() > 0 && (isSpace(Serial.peek()) || Serial.peek() == '!'))
        {
            Serial.read();
        }

        if (Serial.available() > 0)
        {
            char nextMode = Serial.read();
            if (nextMode == 'I' || nextMode == 'G' || nextMode == 'E' || nextMode == 'M')
            {
                groupConfigs[0].outMode = nextMode;
                Serial.print(F("ACK M OutMode "));
                Serial.println(groupConfigs[0].outMode);
            }
        }

        while (Serial.available() > 0 && (Serial.peek() == '\r' || Serial.peek() == '\n'))
        {
            Serial.read();
        }
        break;
    }

    case 'B':
    {
        Serial.read();
        Serial.println(F("ACK B DigitalIO 22"));
        Serial.println(F("ACK B AnalogIn 8"));
        Serial.println(F("ACK B RXTX 2 0 1"));
        break;
    }

    case 'P':
    {
        Serial.read();
        String line = Serial.readStringUntil('\n');
        line.trim();

        if (line.length() > 0)
        {
            for (unsigned int i = 0; i < line.length(); i++)
            {
                if (line[i] == '!') line[i] = ' ';
            }

            String tokens[24];
            int tokenCount = 0;
            size_t idx = 0;

            while (idx < line.length() && tokenCount < 24)
            {
                while (idx < line.length() && isSpace(line[idx])) idx++;
                if (idx >= line.length()) break;

                size_t nextSpace = idx;
                while (nextSpace < line.length() && !isSpace(line[nextSpace])) nextSpace++;

                String token = line.substring(idx, nextSpace);
                token.trim();

                if (token.length() > 0) tokens[tokenCount++] = token;
                idx = nextSpace;
            }

            // Commande courte du Looper : "P 0" ou "P 1" (un seul jeton 0 ou 1)
            if (tokenCount == 1 && (tokens[0] == "0" || tokens[0] == "1"))
            {
                isLooperPlaying = (tokens[0].toInt() == 1);
                if (!isLooperPlaying)
                {
                    flushLooperActiveNoteOffs();
                    wasPlaying = false;
                    nextOnIdx = 0;
                }
                Serial.print(F("ACK P PLAY "));
                Serial.println(isLooperPlaying ? 1 : 0);
            }
            // Sinon configuration complète : "P <gId> <OutMode> ..."
            else if (tokenCount >= 2)
            {
                int gId = tokens[0].toInt();
                char targetMode = tokens[1][0];

                if (gId >= 0 && gId < MAX_GROUPS)
                {
                    groupConfigs[gId].outMode = targetMode;

                    if (tokenCount > 2) groupConfigs[gId].DSPType = tokens[2][0];
                    if (tokenCount > 3) groupConfigs[gId].DSPSubType = tokens[3][0];
                    for (int i = 0; i < 4; i++)
                    {
                        if (tokenCount > 4 + i) groupConfigs[gId].DSP_params[i] = tokens[4 + i].toInt();
                    }

                    if (tokenCount > 8) groupConfigs[gId].EventType = tokens[8][0];
                    if (tokenCount > 9) groupConfigs[gId].EventSubType = tokens[9][0];
                    for (int i = 0; i < 4; i++)
                    {
                        if (tokenCount > 10 + i) groupConfigs[gId].Event_params[i] = tokens[10 + i].toInt();
                    }

                    if (tokenCount > 14) groupConfigs[gId].MappingCat = tokens[14][0];
                    if (tokenCount > 15) groupConfigs[gId].MappingType = tokens[15][0];
                    if (tokenCount > 16) groupConfigs[gId].MappingSubType = tokens[16][0];
                    for (int i = 0; i < 4; i++)
                    {
                        if (tokenCount > 17 + i) groupConfigs[gId].Mapping_params[i] = tokens[17 + i].toInt();
                    }

                    Serial.print(F("ACK P "));
                    Serial.print(gId);
                    Serial.print(F(" OutMode "));
                    Serial.print(groupConfigs[gId].outMode);
                    Serial.print(F(" SustThresh "));
                    Serial.println(groupConfigs[gId].Event_params[3]);
                }
            }
        }

        while (Serial.available() > 0 && (Serial.peek() == '\r' || Serial.peek() == '\n'))
        {
            Serial.read();
        }
        break;
    }

    case 'C':
    {
        Serial.read();
        skipSpaces();
        isConnected = (Serial.parseInt() == 1);
        Serial.print(F("ACK C "));
        if (isConnected)
        {
            Serial.print(F("1 "));
            Serial.print(F(BOARD_NAME));
            Serial.print(F(" 115200 "));
            Serial.println(F(FIRMWARE_VERSION));

            uint8_t defBits = groupConfigs[0].DSP_params[2];
            if (defBits < 8) defBits = 10;

            Serial.print(F("STATE "));
            Serial.print(groupConfigs[0].outMode);
            Serial.write(' ');
            Serial.print(hardwareConfig.AcquisitionMode);
            Serial.write(' ');
            Serial.print(hardwareConfig.sigReadType);
            Serial.write(' ');
            Serial.print(defBits);
            Serial.write(' ');
            Serial.print(groupConfigs[0].Event_params[3]);
            Serial.write(' ');
            Serial.print(groupConfigs[0].reportInterval);
            Serial.write(' ');
            Serial.print(hardwareConfig.readNb);
            for (uint8_t i = 0; i < hardwareConfig.readNb; i++)
            {
                Serial.write(' ');
                Serial.print(hardwareConfig.readPins[i]);
            }
            Serial.println();
        }
        else
        {
            Serial.println(F("0"));
        }
        break;
    }

    case 'F':
    {
        Serial.read();
        int gId = Serial.parseInt();
        if (gId < 0 || gId >= MAX_GROUPS) break;

        String line = Serial.readStringUntil('\n');
        line.trim();

        if (line.length() < 3)
        {
            Serial.print(F("ACK F "));
            Serial.print(gId);
            Serial.write(' ');
            Serial.print(hardwareConfig.AcquisitionMode);
            Serial.write(' ');
            Serial.println(hardwareConfig.sigReadNb);
            break;
        }

        char acqMode = 'M';
        char readType = 'A';
        int valeurs[25] = {0};
        int nbValeurs = 0;
        int startIdx = 0;
        int tokenCount = 0;

        for (unsigned int i = 0; i <= line.length(); i++)
        {
            if (i == line.length() || isSpace(line[i]) || line[i] == '!')
            {
                String token = line.substring(startIdx, i);
                token.trim();

                if (token.length() > 0)
                {
                    if (tokenCount == 0) acqMode = token[0];
                    else if (tokenCount == 1) readType = token[0];
                    else if (nbValeurs < 25) valeurs[nbValeurs++] = token.toInt();
                    tokenCount++;
                }
                startIdx = i + 1;
            }
        }

        bool isConfigValide = false;

        if (acqMode == 'D' && nbValeurs >= 1)
        {
            int rNb = valeurs[0];
            if (nbValeurs >= 1 + rNb)
            {
                for (uint8_t i = 0; i < hardwareConfig.feedNb; i++) pinMode(hardwareConfig.feedPins[i], INPUT);
                hardwareConfig.AcquisitionMode = acqMode;
                hardwareConfig.sigReadType = readType;
                hardwareConfig.readNb = rNb;
                hardwareConfig.feedNb = 0;
                hardwareConfig.sigReadNb = rNb;

                for (uint8_t i = 0; i < 8; i++) hardwareConfig.readPins[i] = (i < rNb) ? valeurs[1 + i] : 0;
                isConfigValide = true;
            }
        }
        else if (acqMode == 'M' && nbValeurs >= 2)
        {
            int rNb = valeurs[0];
            int idxFNb = 1 + rNb;

            if (nbValeurs > idxFNb)
            {
                int fNb = valeurs[idxFNb];
                if (nbValeurs >= 2 + rNb + fNb)
                {
                    hardwareConfig.AcquisitionMode = acqMode;
                    hardwareConfig.sigReadType = readType;
                    hardwareConfig.readNb = rNb;
                    hardwareConfig.feedNb = fNb;
                    hardwareConfig.sigReadNb = (nbValeurs > 2 + rNb + fNb) ? valeurs[2 + rNb + fNb] : (rNb * fNb);

                    for (uint8_t i = 0; i < 8; i++) hardwareConfig.readPins[i] = (i < rNb) ? valeurs[1 + i] : 0;
                    for (uint8_t i = 0; i < 12; i++) hardwareConfig.feedPins[i] = (i < fNb) ? valeurs[2 + rNb + i] : 0;
                    isConfigValide = true;
                }
            }
        }

        if (isConfigValide)
        {
            if (hardwareConfig.AcquisitionMode == 'M' && hardwareConfig.feedNb > 0)
            {
                for (uint8_t i = 0; i < hardwareConfig.feedNb; i++)
                {
                    pinMode(hardwareConfig.feedPins[i], OUTPUT);
                    digitalWrite(hardwareConfig.feedPins[i], LOW);
                }
            }

            for (uint8_t i = 0; i < hardwareConfig.readNb; i++)
            {
                pinMode(hardwareConfig.readPins[i], (hardwareConfig.sigReadType == 'D') ? INPUT_PULLUP : INPUT);
            }
        }

        Serial.print(F("ACK F "));
        Serial.print(gId);
        Serial.write(' ');
        Serial.println(hardwareConfig.AcquisitionMode);
        break;
    }

    case 'T':
    {
        Serial.read();
        String line = Serial.readStringUntil('\n');
        line.trim();
        if (line.length() > 0)
        {
            int last = line.lastIndexOf('!');
            String valStr = (last != -1) ? line.substring(last + 1) : line;
            valStr.trim();
            if (valStr.length() > 0) groupConfigs[0].reportInterval = valStr.toInt();
        }
        Serial.print(F("ACK T 0 Interval "));
        Serial.println(groupConfigs[0].reportInterval);
        break;
    }

    case 'S':
    {
        Serial.read();
        isStreamingActive = (Serial.parseInt() == 1);
        if (isStreamingActive) lastReportTime = millis();
        Serial.print(F("ACK S "));
        Serial.println(isStreamingActive ? 1 : 0);
        break;
    }

    default:
    {
        Serial.read();
        break;
    }
    }
    skipSpaces();
}

void readAndProcessSignals()
{
    handleSerialCommands();

    unsigned long currentTime = millis();

    // --- LECTURE LOOPER STATIQUE (QUAND P 1 EST ACTIF) ---
    if (isLooperPlaying)
    {
        if (!wasPlaying)
        {
            resetLooperPlaybackState();
            wasPlaying = true;
        }

        if (recordedNotesCount > 0)
        {
            unsigned long elapsed = currentTime - looperPlayStart;
            const unsigned long defaultGateMs = 200;
            unsigned long totalDur = sequenceBuffer[recordedNotesCount - 1].stepTime + defaultGateMs + 200;
            if (totalDur < 600) totalDur = 600;

            if (elapsed >= totalDur)
            {
                flushLooperActiveNoteOffs();
                resetLooperPlaybackState();
                elapsed = 0;
            }

            while (nextOnIdx < recordedNotesCount && elapsed >= sequenceBuffer[nextOnIdx].stepTime)
            {
                StepNote sn = sequenceBuffer[nextOnIdx];
                byte ch = (sn.channel > 0) ? (sn.channel - 1) : 0;

                Serial.print(F("M 0 0 MIDI "));
                Serial.print(ch);
                Serial.print(F(" NOTE_ON "));
                Serial.print(sn.note);
                Serial.write(' ');
                Serial.println(sn.velocity);

                noteOnSent[nextOnIdx] = true;
                nextOnIdx++;
            }

            for (byte k = 0; k < recordedNotesCount; k++)
            {
                if (noteOnSent[k] && !noteOffSent[k])
                {
                    unsigned long offTime = (unsigned long)sequenceBuffer[k].stepTime + defaultGateMs;
                    if (elapsed >= offTime)
                    {
                        StepNote sn = sequenceBuffer[k];
                        byte ch = (sn.channel > 0) ? (sn.channel - 1) : 0;

                        Serial.print(F("M 0 0 MIDI "));
                        Serial.print(ch);
                        Serial.print(F(" NOTE_OFF "));
                        Serial.print(sn.note);
                        Serial.println(F(" 0"));

                        noteOffSent[k] = true;
                    }
                }
            }
        }
    }
    else if (wasPlaying)
    {
        flushLooperActiveNoteOffs();
        wasPlaying = false;
        nextOnIdx = 0;
    }

    if (!isStreamingActive)
        return;

    if (currentTime - lastHeartbeatTime >= 5000)
    {
        lastHeartbeatTime = currentTime;
        uint32_t toSend = groupConfigs[0].reportInterval;
        if (toSend == 0) toSend = 40;
        Serial.print(F("T "));
        Serial.println(toSend);
    }

    uint16_t activeSignals = (hardwareConfig.AcquisitionMode == 'D') 
                             ? hardwareConfig.readNb 
                             : hardwareConfig.sigReadNb;

    uint32_t baseIntervalMs = (uint32_t)((activeSignals * TEMPS_PAR_CAPTEUR_US) / 1000.0);
    if (baseIntervalMs == 0) baseIntervalMs = 1;

    uint32_t effectiveInterval = groupConfigs[0].reportInterval;
    if (effectiveInterval < baseIntervalMs)
    {
        effectiveInterval = baseIntervalMs;
    }

    if (currentTime - lastReportTime >= effectiveInterval)
    {
        lastReportTime = currentTime;

        uint16_t currentVals[96] = {0};

        // --- ACQUISITION ---
        if (hardwareConfig.AcquisitionMode == 'M')
        {
            for (uint8_t r = 0; r < hardwareConfig.readNb; r++)
            {
                for (uint8_t f = 0; f < hardwareConfig.feedNb; f++)
                {
                    int idx = (r * hardwareConfig.feedNb) + f;
                    if (idx >= MAX_SIGNALS) continue;

                    pinMode(hardwareConfig.feedPins[f], OUTPUT);
                    digitalWrite(hardwareConfig.feedPins[f], HIGH);
                    delayMicroseconds(15);

                    uint16_t raw = analogRead(hardwareConfig.readPins[r]);

                    digitalWrite(hardwareConfig.feedPins[f], LOW);
                    pinMode(hardwareConfig.feedPins[f], INPUT);

                    currentVals[idx] = raw;
                }
                delayMicroseconds(5);
            }
        }
        else if (hardwareConfig.AcquisitionMode == 'D')
        {
            for (uint8_t r = 0; r < hardwareConfig.readNb; r++)
            {
                currentVals[r] = (hardwareConfig.sigReadType == 'D') 
                                 ? digitalRead(hardwareConfig.readPins[r]) 
                                 : analogRead(hardwareConfig.readPins[r]);
            }
        }

        char mode = groupConfigs[0].outMode;
        uint8_t outBits = groupConfigs[0].DSP_params[2];
        if (outBits < 8) outBits = 10;
        uint16_t outputMax = (1 << outBits) - 1;

        // --- TRAITEMENT DSP STANDARD ---
        // Sur ESP32, l'ADC natif est sur 12 bits (0 - 4095) contre 10 bits (0 - 1023) sur Arduino AVR
        #if defined(ESP32)
            const uint32_t ADC_MAX_VAL = 4095UL;
        #else
            const uint32_t ADC_MAX_VAL = 1023UL;
        #endif

        for (uint16_t i = 0; i < activeSignals; i++)
        {
            uint32_t val = currentVals[i];
            val = (val * outputMax) / ADC_MAX_VAL;
            if (val > outputMax) val = outputMax;
            currentVals[i] = (uint16_t)val;
        }

        // --- MODE G : GROUPE ---
        if (mode == 'G')
        {
            Serial.print(F("G 0 "));
            for (uint16_t i = 0; i < activeSignals; i++)
            {
                Serial.print(currentVals[i]);
                if (i < activeSignals - 1) Serial.write(' ');
            }
            Serial.println();
        }
        // --- MODE I : INDEX ---
        else if (mode == 'I')
        {
            for (uint16_t i = 0; i < activeSignals; i++)
            {
                uint16_t localSeuil = sensorCustomConfigs[i].threshold;
                if (currentVals[i] >= localSeuil)
                {
                    Serial.print(F("I 0 "));
                    Serial.print(i);
                    Serial.write(' ');
                    Serial.println(currentVals[i]);
                }
                else if (dynamicStates[i].lastVal >= localSeuil)
                {
                    Serial.print(F("I 0 "));
                    Serial.print(i);
                    Serial.println(F(" 0"));
                }
            }
        }
        // --- MODE E & M : ÉVÉNEMENTS ET MAPPING EXPRESSIF ---
        else if (mode == 'E' || mode == 'M')
        {
            uint16_t sustainThresh = groupConfigs[0].Event_params[3];

            for (uint16_t i = 0; i < activeSignals; i++)
            {
                // Utilisation du seuil individuel du capteur
                uint16_t thresholdIn = sensorCustomConfigs[i].threshold;

                // 1. FRONT MONTANT (TRIGGER / NOTE ON)
                if (currentVals[i] >= thresholdIn && dynamicStates[i].lastVal < thresholdIn)
                {
                    int attackDelta = currentVals[i] - dynamicStates[i].lastVal;
                    int velocity = map(attackDelta, 1, 50, 20, 127);
                    velocity = constrain(velocity, 1, 127);

                    if (mode == 'E')
                    {
                        Serial.print(F("E 0 "));
                        Serial.print(i);
                        Serial.print(F(" TRIGGER "));
                        Serial.println(currentVals[i]);
                    }
                    else if (mode == 'M')
                    {
                        // Dynamic Note et Channel personnalises par capteur
                        byte midiNote = sensorCustomConfigs[i].baseNote;
                        byte midiChan = sensorCustomConfigs[i].midiChannel - 1; // 0-15

                        // Reset Pitch Bend
                        Serial.print(F("M 0 "));
                        Serial.print(i);
                        Serial.print(F(" MIDI "));
                        Serial.print(midiChan);
                        Serial.println(F(" PITCH_BEND 0"));

                        // Envoi NOTE_ON
                        Serial.print(F("M 0 "));
                        Serial.print(i);
                        Serial.print(F(" MIDI "));
                        Serial.print(midiChan);
                        Serial.print(F(" NOTE_ON "));
                        Serial.print(midiNote);
                        Serial.write(' ');
                        Serial.println(velocity);

                        // --- ENREGISTREMENT LOOPER STATIQUE ---
                        if (isLooperRecording && recordedNotesCount < MAX_RECORDED_NOTES)
                        {
                            sequenceBuffer[recordedNotesCount].stepTime = (uint16_t)(millis() - looperStartTime);
                            sequenceBuffer[recordedNotesCount].note = midiNote;
                            sequenceBuffer[recordedNotesCount].velocity = (byte)velocity;
                            sequenceBuffer[recordedNotesCount].channel = midiChan + 1;
                            recordedNotesCount++;
                        }
                    }
                    
                    dynamicStates[i].isTriggered = true;
                }
                
                // 2. PRESSION / PITCH BEND CONTINU
                else if (dynamicStates[i].isTriggered && currentVals[i] >= thresholdIn)
                {
                    if (sustainThresh > 0 && currentVals[i] > sustainThresh)
                    {
                        int bendValue = map(currentVals[i], sustainThresh, outputMax, 0, 512);
                        bendValue = constrain(bendValue, 0, 511);

                        if (mode == 'M')
                        {
                            byte midiChan = sensorCustomConfigs[i].midiChannel - 1;
                            Serial.print(F("M 0 "));
                            Serial.print(i);
                            Serial.print(F(" MIDI "));
                            Serial.print(midiChan);
                            Serial.print(F(" PITCH_BEND "));
                            Serial.println(bendValue);
                        }
                    }
                }

                // 3. FRONT DESCENDANT (RELEASE / NOTE OFF)
                else if (dynamicStates[i].isTriggered && currentVals[i] < thresholdIn)
                {
                    if (mode == 'E')
                    {
                        Serial.print(F("E 0 "));
                        Serial.print(i);
                        Serial.println(F(" RELEASE 0"));
                    }
                    else if (mode == 'M')
                    {
                        byte midiNote = sensorCustomConfigs[i].baseNote;
                        byte midiChan = sensorCustomConfigs[i].midiChannel - 1;

                        Serial.print(F("M 0 "));
                        Serial.print(i);
                        Serial.print(F(" MIDI "));
                        Serial.print(midiChan);
                        Serial.print(F(" NOTE_OFF "));
                        Serial.print(midiNote);
                        Serial.println(F(" 0"));
                    }

                    dynamicStates[i].isTriggered = false;
                }
            }
        }

        // --- HISTORISATION ---
        for (uint16_t i = 0; i < activeSignals; i++)
        {
            dynamicStates[i].lastVal = currentVals[i];
        }
    }
}

void setupDefaultFirmware()
{
    Serial.setTimeout(50);

    hardwareConfig.AcquisitionMode = 'D';
    hardwareConfig.sigReadType = 'A';
    hardwareConfig.readNb = 4;
    hardwareConfig.feedNb = 0;

    hardwareConfig.readPins[0] = 34;
    hardwareConfig.readPins[1] = 35;
    hardwareConfig.readPins[2] = 32;
    hardwareConfig.readPins[3] = 33;
   
    hardwareConfig.sigReadNb = hardwareConfig.readNb;

    // Initialisation des configurations individuelles par capteur
    for (uint16_t i = 0; i < MAX_SIGNALS; i++)
    {
        sensorCustomConfigs[i].midiChannel = 1;
        sensorCustomConfigs[i].baseNote = 36 + (i % 24); // Accord chromatique par defaut
        sensorCustomConfigs[i].threshold = 80;           // Seuil par defaut
    }

    for (int g = 0; g < MAX_GROUPS; g++)
    {
        groupConfigs[g].outMode = 'I';
        groupConfigs[g].reportInterval = 10;

        groupConfigs[g].DSPType = 'R';  
        groupConfigs[g].DSPSubType = 'F';  
        groupConfigs[g].DSP_params[0] = 80;  
        groupConfigs[g].DSP_params[1] = 75;  
        groupConfigs[g].DSP_params[2] = 10;  
        groupConfigs[g].DSP_params[3] = 0;   

        groupConfigs[g].EventType = 'T';  
        groupConfigs[g].EventSubType = 'L';  
        groupConfigs[g].Event_params[0] = 2;   
        groupConfigs[g].Event_params[1] = 30;  
        groupConfigs[g].Event_params[2] = 127; 
        groupConfigs[g].Event_params[3] = 0;   

        groupConfigs[g].MappingCat = 'M';  
        groupConfigs[g].MappingType = 'R';  
        groupConfigs[g].MappingSubType = 'F';  
        groupConfigs[g].Mapping_params[0] = 60; 
        groupConfigs[g].Mapping_params[1] = 127; 
        groupConfigs[g].Mapping_params[2] = 1;   
        groupConfigs[g].Mapping_params[3] = 0;   
    }

    for (uint16_t i = 0; i < MAX_SIGNALS; i++)
    {
        dynamicStates[i].initialize();
    }

    lastHeartbeatTime = millis();
}