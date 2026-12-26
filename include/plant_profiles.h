#ifndef PLANT_PROFILES_H
#define PLANT_PROFILES_H

#include <Arduino.h>

struct PlantProfile
{
    const char* id;
    const char* name;

    int soilStart;
    int soilMax;

    float tempMin;
    float tempMax;

    float humidityMin;
    float humidityMax;

    float lightMinLux;

    const char* lightAdvice;
};

const PlantProfile& getActivePlantProfile();

bool setManualPlantProfile(const String& id);

void setAutomaticPlantProfile(bool enabled);
bool isAutomaticPlantProfile();

void updatePlantProfileFromTinyML(
    const char* label,
    float confidence
);

#endif
