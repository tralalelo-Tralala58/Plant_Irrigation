#include <Arduino.h>

#include "plant_profiles.h"
#include "servo.h"
#include "rtc_clock.h"
#include "watering.h"
#include "sensors.h"
#include "display.h"
#include "camera.h"
#include "web_server.h"
#include "pump.h"
#include "tinyml.h"


void setup()
{
    Serial.begin(115200);
    delay(1000);

    initSensors();
    initRtcClock();

    if (!initServo())
    {
        Serial.println("Servo initialization failed");
    }

    initDisplay();

    if (!initCamera())
    {
        Serial.println("Camera initialization failed");
    }

    initWiFi();
    initWebServer();

    initPump();

    if (!initTinyML())
    {
        Serial.println("TinyML initialization failed");
    }
}


void loop()
{
    updateWatering();
    updateServo();
    
    updateSensors();

    updateDisplay();
    updateCamera();
    updateWebServer();


    // ==================================================
    // SENSOR LOG
    // ==================================================

    static unsigned long lastDataPrint = 0;

    if (millis() - lastDataPrint >= 1000)
    {
        lastDataPrint = millis();

        const SensorData& data = getSensorData();

        Serial.printf(
            "DATA,%lu,%.2f,%.2f,%.2f,%.2f,%u,%.2f\n",
            millis(),
            data.temperature,
            data.humidity,
            data.pressure,
            data.lux,
            data.soilRaw,
            data.soilFiltered
        );
    }


    // ==================================================
    // TINYML INFERENCE
    // Every 5 seconds
    // ==================================================

    static unsigned long lastTinyMLUpdate = 0;

    const unsigned long now = millis();

    if (
        isTinyMLReady() &&
        isFrameReady() &&
        now - lastTinyMLUpdate >= 5000
    )
    {
        lastTinyMLUpdate = now;

        if (runTinyMLInference())
        {
            updatePlantProfileFromTinyML(
                getPredictionLabel(),
                getPredictionConfidence()
            );
        }
    }


    delay(2);
}