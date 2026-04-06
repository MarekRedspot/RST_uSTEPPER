#include "config.h"

Settings settings;

void configLoadDefaults() {
    settings.magic = CONFIG_MAGIC;
    settings.stepsPerMm = 800.0f;
    settings.maxSpeedMmS = 50.0f;
    settings.accelerationMmS2 = 200.0f;
    settings.homingSpeedMmS = 5.0f;
    settings.stepPin = 2;
    settings.dirPin = 3;
    settings.enablePin = 4;
    settings.limitSwitchPin = -1;
    settings.limitSwitchNC = false;
    settings.invertDir = false;
    settings.ip[0] = 192; settings.ip[1] = 168; settings.ip[2] = 1; settings.ip[3] = 100;
    settings.gateway[0] = 192; settings.gateway[1] = 168; settings.gateway[2] = 1; settings.gateway[3] = 1;
    settings.subnet[0] = 255; settings.subnet[1] = 255; settings.subnet[2] = 255; settings.subnet[3] = 0;
    settings.mac[0] = 0xDE; settings.mac[1] = 0xAD; settings.mac[2] = 0xBE;
    settings.mac[3] = 0xEF; settings.mac[4] = 0xFE; settings.mac[5] = 0xED;
}

bool configLoad() {
    Settings tmp;
    EEPROM.get(CONFIG_EEPROM_ADDR, tmp);
    if (tmp.magic != CONFIG_MAGIC) {
        Serial.println("[CONFIG] No valid data in EEPROM, loading defaults");
        configLoadDefaults();
        return configSave();
    }
    settings = tmp;
    Serial.println("[CONFIG] Loaded settings from EEPROM");
    return true;
}

bool configSave() {
    settings.magic = CONFIG_MAGIC;
    EEPROM.put(CONFIG_EEPROM_ADDR, settings);
    Serial.println("[CONFIG] Settings saved to EEPROM");
    return true;
}
