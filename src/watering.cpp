
#include <Arduino.h>

#include "watering.h"
#include "pump.h"
#include "servo.h"

// Maximum duration of one test watering
static constexpr unsigned long WATERING_TIME_MS = 3000;

static bool watering = false;
static unsigned long wateringStart = 0;


// ======================================================
// START WATERING
// ======================================================

bool startWatering()
{
    if (watering)
    {
        Serial.println("Watering already active");
        return false;
    }

    if (!isServoReady())
    {
        Serial.println("Watering cancelled: servo not ready");
        return false;
    }

    if (!startServoSweep())
        return false;

    wateringStart = millis();
    watering = true;

    pumpOn();

    Serial.println("WATERING STARTED");

    return true;
}


// ======================================================
// STOP WATERING
// ======================================================

void stopWatering()
{
    if (!watering)
        return;

    // Turn off water first
    pumpOff();

    // Return the tube to the center
    stopServoSweep();

    watering = false;

    Serial.println("WATERING FINISHED");
}


// ======================================================
// UPDATE WATERING
// ======================================================

void updateWatering()
{
    if (!watering)
        return;

    if (millis() - wateringStart >= WATERING_TIME_MS)
    {
        stopWatering();
    }
}


// ======================================================
// STATUS
// ======================================================

bool isWatering()
{
    return watering;
}
