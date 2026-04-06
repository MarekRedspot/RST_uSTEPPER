#ifndef MOTION_H
#define MOTION_H

#include <Arduino.h>
#include "config.h"

enum MotionStatus {
    MOTION_IDLE,
    MOTION_MOVING
};

enum MotionPhase {
    PHASE_ACCEL,
    PHASE_CRUISE,
    PHASE_DECEL,
    PHASE_DONE
};

void motionInit();
void motionUpdatePins();
bool motionStartRelative(float distanceMm);
bool motionStartAbsolute(float targetMm);
void motionStop();
void motionEmergencyStop();
void motionSetZero();

MotionStatus motionGetStatus();
float motionGetPositionMm();
float motionGetCurrentSpeedMmS();
bool motionCheckComplete();

void motionEnable();
void motionDisable();

#endif
