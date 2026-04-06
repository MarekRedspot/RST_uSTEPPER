#include "motion.h"

static IntervalTimer stepTimer;

static volatile long currentPositionSteps = 0;
static volatile long targetPositionSteps = 0;
static volatile long totalSteps = 0;
static volatile long stepsDone = 0;
static volatile long accelSteps = 0;
static volatile long decelStartStep = 0;
static volatile float currentStepInterval = 0;
static volatile float cruiseStepInterval = 0;
static volatile float startStepInterval = 0;
static volatile float accelPerStep = 0;
static volatile MotionPhase phase = PHASE_DONE;
static volatile MotionStatus status = MOTION_IDLE;
static volatile bool movementDone = false;
static volatile int8_t stepDirection = 1;
static volatile bool softStopping = false;
static volatile long softStopDecelSteps = 0;

static const float MIN_STEP_INTERVAL = 10.0f;
static const float START_SPEED_FRACTION = 0.05f;

static void stepISR();

void motionInit() {
    motionUpdatePins();
    status = MOTION_IDLE;
    phase = PHASE_DONE;
    movementDone = false;
    currentPositionSteps = 0;
}

void motionUpdatePins() {
    pinMode(settings.stepPin, OUTPUT);
    pinMode(settings.dirPin, OUTPUT);
    digitalWrite(settings.stepPin, LOW);
    digitalWrite(settings.dirPin, LOW);

    if (settings.enablePin >= 0) {
        pinMode(settings.enablePin, OUTPUT);
        digitalWrite(settings.enablePin, HIGH); // disabled (active LOW)
    }

    if (settings.limitSwitchPin >= 0) {
        pinMode(settings.limitSwitchPin, INPUT_PULLUP);
    }
}

void motionEnable() {
    if (settings.enablePin >= 0) {
        digitalWrite(settings.enablePin, LOW);
    }
}

void motionDisable() {
    if (settings.enablePin >= 0) {
        digitalWrite(settings.enablePin, HIGH);
    }
}

float motionGetPositionMm() {
    noInterrupts();
    long pos = currentPositionSteps;
    interrupts();
    return (float)pos / settings.stepsPerMm;
}

float motionGetCurrentSpeedMmS() {
    if (status == MOTION_IDLE) return 0.0f;
    noInterrupts();
    float interval = currentStepInterval;
    interrupts();
    if (interval <= 0) return 0.0f;
    return 1000000.0f / (interval * settings.stepsPerMm);
}

MotionStatus motionGetStatus() {
    return status;
}

bool motionCheckComplete() {
    if (movementDone) {
        movementDone = false;
        status = MOTION_IDLE;
        return true;
    }
    return false;
}

static void planMove(long steps) {
    if (steps == 0) {
        movementDone = true;
        return;
    }

    if (steps > 0) {
        stepDirection = 1;
        bool dirLevel = settings.invertDir ? LOW : HIGH;
        digitalWrite(settings.dirPin, dirLevel);
    } else {
        stepDirection = -1;
        steps = -steps;
        bool dirLevel = settings.invertDir ? HIGH : LOW;
        digitalWrite(settings.dirPin, dirLevel);
    }
    delayMicroseconds(5); // DIR setup time

    totalSteps = steps;
    stepsDone = 0;

    float maxSpeedStepsS = settings.maxSpeedMmS * settings.stepsPerMm;
    float startSpeedStepsS = maxSpeedStepsS * START_SPEED_FRACTION;
    if (startSpeedStepsS < 100.0f) startSpeedStepsS = 100.0f;
    float accelStepsS2 = settings.accelerationMmS2 * settings.stepsPerMm;

    cruiseStepInterval = 1000000.0f / maxSpeedStepsS;
    startStepInterval = 1000000.0f / startSpeedStepsS;

    if (cruiseStepInterval < MIN_STEP_INTERVAL) cruiseStepInterval = MIN_STEP_INTERVAL;

    // Steps needed to accelerate from start speed to max speed
    // v^2 = v0^2 + 2*a*s  =>  s = (v^2 - v0^2) / (2*a)
    float accelDist = (maxSpeedStepsS * maxSpeedStepsS - startSpeedStepsS * startSpeedStepsS) / (2.0f * accelStepsS2);
    accelSteps = (long)accelDist;

    if (accelSteps * 2 >= totalSteps) {
        // Triangle profile
        accelSteps = totalSteps / 2;
        decelStartStep = totalSteps - accelSteps;
    } else {
        decelStartStep = totalSteps - accelSteps;
    }

    // Precompute acceleration factor per step (change in interval)
    if (accelSteps > 0) {
        accelPerStep = (startStepInterval - cruiseStepInterval) / (float)accelSteps;
    } else {
        accelPerStep = 0;
    }

    currentStepInterval = startStepInterval;
    phase = PHASE_ACCEL;
    softStopping = false;
    status = MOTION_MOVING;

    motionEnable();
    stepTimer.begin(stepISR, currentStepInterval);
}

bool motionStartRelative(float distanceMm) {
    if (status == MOTION_MOVING) return false;

    long steps = (long)(distanceMm * settings.stepsPerMm);
    Serial.print("[MOTION] Relative move: ");
    Serial.print(distanceMm, 4);
    Serial.print(" mm (");
    Serial.print(steps);
    Serial.println(" steps)");

    planMove(steps);
    return true;
}

bool motionStartAbsolute(float targetMm) {
    if (status == MOTION_MOVING) return false;

    long targetSteps = (long)(targetMm * settings.stepsPerMm);
    noInterrupts();
    long current = currentPositionSteps;
    interrupts();
    long steps = targetSteps - current;

    Serial.print("[MOTION] Absolute move to: ");
    Serial.print(targetMm, 4);
    Serial.print(" mm (");
    Serial.print(steps);
    Serial.println(" steps)");

    planMove(steps);
    return true;
}

void motionStop() {
    if (status != MOTION_MOVING) return;

    Serial.println("[MOTION] Soft stop requested");

    noInterrupts();
    if (phase == PHASE_DONE) {
        interrupts();
        return;
    }

    // Calculate steps needed to decelerate from current speed
    float currentSpeedStepsS = 1000000.0f / currentStepInterval;
    float accelStepsS2 = settings.accelerationMmS2 * settings.stepsPerMm;
    softStopDecelSteps = (long)((currentSpeedStepsS * currentSpeedStepsS) / (2.0f * accelStepsS2));
    if (softStopDecelSteps < 1) softStopDecelSteps = 1;

    // Adjust total steps so we decelerate from current position
    totalSteps = stepsDone + softStopDecelSteps;
    decelStartStep = stepsDone;
    phase = PHASE_DECEL;
    softStopping = true;
    interrupts();
}

void motionEmergencyStop() {
    Serial.println("[MOTION] EMERGENCY STOP");
    stepTimer.end();
    phase = PHASE_DONE;
    status = MOTION_IDLE;
    movementDone = false;
    softStopping = false;
}

void motionSetZero() {
    noInterrupts();
    currentPositionSteps = 0;
    interrupts();
    Serial.println("[MOTION] Position zeroed");
}

static void stepISR() {
    if (phase == PHASE_DONE) {
        stepTimer.end();
        movementDone = true;
        return;
    }

    // Generate STEP pulse
    digitalWriteFast(settings.stepPin, HIGH);
    delayMicroseconds(2);
    digitalWriteFast(settings.stepPin, LOW);

    currentPositionSteps += stepDirection;
    stepsDone++;

    if (stepsDone >= totalSteps) {
        phase = PHASE_DONE;
        stepTimer.end();
        movementDone = true;
        return;
    }

    // Update phase and interval
    if (stepsDone < accelSteps && phase == PHASE_ACCEL) {
        // Accelerating
        currentStepInterval = startStepInterval - accelPerStep * (float)stepsDone;
        if (currentStepInterval < cruiseStepInterval) {
            currentStepInterval = cruiseStepInterval;
            phase = PHASE_CRUISE;
        }
    } else if (stepsDone >= decelStartStep) {
        // Decelerating
        phase = PHASE_DECEL;
        long stepsRemaining = totalSteps - stepsDone;
        if (accelSteps > 0) {
            currentStepInterval = startStepInterval - accelPerStep * (float)stepsRemaining;
        }
        if (currentStepInterval > startStepInterval) currentStepInterval = startStepInterval;
    } else if (phase == PHASE_ACCEL) {
        phase = PHASE_CRUISE;
        currentStepInterval = cruiseStepInterval;
    }

    if (currentStepInterval < MIN_STEP_INTERVAL) currentStepInterval = MIN_STEP_INTERVAL;

    stepTimer.update((unsigned long)currentStepInterval);
}
