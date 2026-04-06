#ifndef HOMING_H
#define HOMING_H

#include <Arduino.h>
#include "config.h"
#include "motion.h"

enum HomingResult {
    HOMING_OK,
    HOMING_NO_SWITCH,
    HOMING_FAIL
};

bool homingAvailable();
bool limitSwitchActive();

// Non-blocking homing state machine - call homingUpdate() in loop()
void homingStart();
bool homingInProgress();
void homingUpdate();
HomingResult homingGetResult();

#endif
