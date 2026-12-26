#include <Arduino.h>
#include <string.h>

#include "plant_profiles.h"

// ================================================
// PLANT PROFILES
// ================================================

static const PlantProfile profiles[] =
{
    // OTHER: provisional houseplant profile
    {
        "other",
        "Houseplant",
        30, 55,
        18.0f, 29.0f,
        45.0f, 70.0f,
        1000.0f,
        "Bright indirect light"
    },

    // TOMATO
    {
        "tomato",
        "Tomato",
        40, 65,
        20.0f, 27.0f,
        50.0f, 70.0f,
        15000.0f,
        "Strong daylight or grow light"
    },

    // CUCUMBER
    {
        "cucumber",
        "Cucumber",
        50, 70,
        22.0f, 28.0f,
        60.0f, 80.0f,
        12000.0f,
        "Strong daylight or grow light"
    }
};

static constexpr uint8_t PROFILE_COUNT = 3;

// Default: other
static uint8_t activeProfile = 0;

// Manual mode by default
static bool automaticProfile = false;

// Require 3 confident predictions in a row
static int candidateProfile = -1;
static uint8_t candidateCount = 0;


// ================================================
// FIND PROFILE
// ================================================

static int findProfile(const char* id)
{
    if (id == nullptr)
        return -1;

    for (uint8_t i = 0; i < PROFILE_COUNT; i++)
    {
        if (strcmp(profiles[i].id, id) == 0)
            return i;
    }

    return -1;
}


// ================================================
// ACTIVE PROFILE
// ================================================

const PlantProfile& getActivePlantProfile()
{
    return profiles[activeProfile];
}


// ================================================
// MANUAL SELECTION
// ================================================

bool setManualPlantProfile(const String& id)
{
    int index = findProfile(id.c_str());

    if (index < 0)
        return false;

    activeProfile = index;
    automaticProfile = false;

    candidateProfile = -1;
    candidateCount = 0;

    Serial.printf(
        "Plant profile: %s (manual)\n",
        profiles[activeProfile].id
    );

    return true;
}


// ================================================
// AUTOMATIC MODE
// ================================================

void setAutomaticPlantProfile(bool enabled)
{
    automaticProfile = enabled;

    candidateProfile = -1;
    candidateCount = 0;

    Serial.printf(
        "Plant auto profile: %s\n",
        enabled ? "ON" : "OFF"
    );
}

bool isAutomaticPlantProfile()
{
    return automaticProfile;
}


// ================================================
// UPDATE FROM TINYML
// ================================================

void updatePlantProfileFromTinyML(
    const char* label,
    float confidence
)
{
    if (!automaticProfile)
        return;

    if (!(confidence >= 0.80f &&
          confidence <= 1.0f))
    {
        candidateProfile = -1;
        candidateCount = 0;
        return;
    }

    int index = findProfile(label);

    if (index < 0)
        return;

    if (index != candidateProfile)
    {
        candidateProfile = index;
        candidateCount = 1;
    }
    else if (candidateCount < 3)
    {
        candidateCount++;
    }

    if (candidateCount >= 3 &&
        activeProfile != index)
    {
        activeProfile = index;

        Serial.printf(
            "Plant profile changed: %s\n",
            profiles[activeProfile].id
        );
    }
}
