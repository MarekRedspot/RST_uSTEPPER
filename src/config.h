#ifndef CONFIG_H
#define CONFIG_H

#include <Arduino.h>
#include <EEPROM.h>

#define CONFIG_MAGIC 0xDEADBEEF
#define CONFIG_EEPROM_ADDR 0

struct Settings {
    uint32_t magic;
    float    stepsPerMm;
    float    maxSpeedMmS;
    float    accelerationMmS2;
    float    homingSpeedMmS;
    uint8_t  stepPin;
    uint8_t  dirPin;
    int8_t   enablePin;
    int8_t   limitSwitchPin;
    bool     limitSwitchNC;
    bool     invertDir;
    uint8_t  ip[4];
    uint8_t  gateway[4];
    uint8_t  subnet[4];
    uint8_t  mac[6];
};

extern Settings settings;

void configLoadDefaults();
bool configLoad();
bool configSave();

#endif
