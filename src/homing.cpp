#include "homing.h"

enum HomingState {
    HS_IDLE,
    HS_FAST_APPROACH,
    HS_BACKOFF,
    HS_SLOW_APPROACH,
    HS_DONE
};

static HomingState homingState = HS_IDLE;
static HomingResult lastResult = HOMING_OK;
static float homingMaxDistanceMm = 300.0f;
static float homingBackoffMm = 2.0f;

bool homingAvailable() {
    return settings.limitSwitchPin >= 0;
}

bool limitSwitchActive() {
    if (settings.limitSwitchPin < 0) return false;
    bool raw = digitalRead(settings.limitSwitchPin) == LOW;
    return settings.limitSwitchNC ? !raw : raw;
}

void homingStart() {
    if (!homingAvailable()) {
        lastResult = HOMING_NO_SWITCH;
        homingState = HS_DONE;
        return;
    }

    Serial.println("[HOMING] Starting homing sequence");

    // Save current speed, set homing speed
    float savedSpeed = settings.maxSpeedMmS;
    settings.maxSpeedMmS = settings.homingSpeedMmS;

    // Fast approach: move negative direction
    motionStartRelative(-homingMaxDistanceMm);
    settings.maxSpeedMmS = savedSpeed;

    homingState = HS_FAST_APPROACH;
    lastResult = HOMING_FAIL;
}

bool homingInProgress() {
    return homingState != HS_IDLE && homingState != HS_DONE;
}

void homingUpdate() {
    if (homingState == HS_IDLE || homingState == HS_DONE) return;

    switch (homingState) {
        case HS_FAST_APPROACH:
            if (limitSwitchActive()) {
                motionEmergencyStop();
                Serial.println("[HOMING] Switch hit (fast), backing off");
                // Backoff
                float savedSpeed1;
                savedSpeed1 = settings.maxSpeedMmS;
                settings.maxSpeedMmS = settings.homingSpeedMmS;
                motionStartRelative(homingBackoffMm);
                settings.maxSpeedMmS = savedSpeed1;
                homingState = HS_BACKOFF;
            } else if (motionCheckComplete()) {
                // Traveled max distance without hitting switch
                Serial.println("[HOMING] FAIL - switch not found");
                lastResult = HOMING_FAIL;
                homingState = HS_DONE;
            }
            break;

        case HS_BACKOFF:
            if (motionCheckComplete()) {
                Serial.println("[HOMING] Backoff complete, slow approach");
                float savedSpeed2;
                savedSpeed2 = settings.maxSpeedMmS;
                settings.maxSpeedMmS = settings.homingSpeedMmS * 0.25f;
                motionStartRelative(-homingMaxDistanceMm);
                settings.maxSpeedMmS = savedSpeed2;
                homingState = HS_SLOW_APPROACH;
            }
            break;

        case HS_SLOW_APPROACH:
            if (limitSwitchActive()) {
                motionEmergencyStop();
                motionSetZero();
                Serial.println("[HOMING] Complete - position zeroed");
                lastResult = HOMING_OK;
                homingState = HS_DONE;
            } else if (motionCheckComplete()) {
                Serial.println("[HOMING] FAIL - switch not found on slow approach");
                lastResult = HOMING_FAIL;
                homingState = HS_DONE;
            }
            break;

        default:
            break;
    }
}

HomingResult homingGetResult() {
    HomingResult r = lastResult;
    if (homingState == HS_DONE) {
        homingState = HS_IDLE;
    }
    return r;
}
