#pragma once

struct SensorData
{
    float temperature;
    float humidity;
    float pressure;
    float lux;

    uint16_t soilRaw;
    float soilFiltered;

    bool bmeOk;
    bool bh1750Ok;
};

void initSensors();
void updateSensors();

const SensorData& getSensorData();

int getSoilMoisturePercent();