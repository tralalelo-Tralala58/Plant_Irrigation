#include <Arduino.h>
#include <Wire.h>

#include <Adafruit_Sensor.h>
#include <Adafruit_BME280.h>
#include <BH1750.h>

#include "config.h"
#include "sensors.h"

TwoWire sensorWire(0);

Adafruit_BME280 bme;
BH1750 lightMeter;

static SensorData sensorData = {};

static unsigned long lastSensorUpdate = 0;
static const unsigned long SENSOR_INTERVAL_MS = 1000;

static constexpr int SOIL_FILTER_SIZE = 5;

static uint16_t soilBuffer[SOIL_FILTER_SIZE] = {0};

static int soilIndex = 0;
static int soilCount = 0;

static bool i2cDeviceExists(uint8_t address)
{
    sensorWire.beginTransmission(address);
    return sensorWire.endTransmission() == 0;
}

static float filterSoil(uint16_t newValue)
{
    soilBuffer[soilIndex] = newValue;

    soilIndex++;

    if (soilIndex >= SOIL_FILTER_SIZE)
    {
        soilIndex = 0;
    }


    if (soilCount < SOIL_FILTER_SIZE)
    {
        soilCount++;
    }


    uint32_t sum = 0;

    for (int i = 0; i < soilCount; i++)
    {
        sum += soilBuffer[i];
    }


    return static_cast<float>(sum) / soilCount;
}

void initSensors()
{

    pinMode(SOIL_PIN, INPUT);

    analogReadResolution(12);

    analogRead(SOIL_PIN);

    analogSetPinAttenuation(
        SOIL_PIN,
        ADC_11db
    );

    sensorWire.begin(
        SENSOR_SDA,
        SENSOR_SCL,
        100000
    );

    delay(100);

    if (i2cDeviceExists(0x76))
    {
        sensorData.bmeOk = bme.begin(0x76, &sensorWire);
    }
    else if (i2cDeviceExists(0x77))
    {
        sensorData.bmeOk = bme.begin(0x77, &sensorWire);
    }

    uint8_t bh1750Address = 0;

    if (i2cDeviceExists(0x23))
    {
        bh1750Address = 0x23;
    }
    else if (i2cDeviceExists(0x5C))
    {
        bh1750Address = 0x5C;
    }

    if (bh1750Address != 0)
    {
        sensorData.bh1750Ok = lightMeter.begin(BH1750::CONTINUOUS_HIGH_RES_MODE, bh1750Address, &sensorWire);
    }

    if (sensorData.bh1750Ok)
    {
        Serial.printf("BH1750: OK at 0x%02X\n", bh1750Address);
    }
    else
    {
        Serial.println("BH1750: NOT FOUND");
    }
}

void updateSensors()
{
    unsigned long now = millis();

    if (now - lastSensorUpdate < SENSOR_INTERVAL_MS)
    {
        return;
    }

    lastSensorUpdate = now;

    if (sensorData.bmeOk)
    {
        sensorData.temperature = bme.readTemperature();
        sensorData.humidity = bme.readHumidity();
        sensorData.pressure = bme.readPressure() / 100.0F;
    }

    if (sensorData.bh1750Ok)
    {
        sensorData.lux = lightMeter.readLightLevel();
    }

    sensorData.soilRaw = analogRead(SOIL_PIN);

    sensorData.soilFiltered = filterSoil(sensorData.soilRaw);
}

const SensorData& getSensorData()
{
    return sensorData;
}


int getSoilMoisturePercent()
{
    // Preliminary calibration
    const float SOIL_DRY = 2750.0f;
    const float SOIL_WET = 1000.0f;

    // Wait for the moving average to fill
    if (soilCount < SOIL_FILTER_SIZE)
    {
        return -1;
    }

    float raw = sensorData.soilFiltered;

    // Detect obvious ADC errors
    if (raw < 50.0f || raw > 4000.0f)
    {
        return -1;
    }

    float percent =
        (SOIL_DRY - raw) * 100.0f /
        (SOIL_DRY - SOIL_WET);

    percent = constrain(
        percent,
        0.0f,
        100.0f
    );

    return (int)(percent + 0.5f);
}
