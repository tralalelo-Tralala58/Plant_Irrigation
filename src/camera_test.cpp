#include <Arduino.h>

#include "camera.h"

void setup()
{
    Serial.begin(115200);

    delay(1500);

    Serial.println();
    Serial.println("==============================");
    Serial.println("OV5640 JPEG CAMERA TEST");
    Serial.println("==============================");

    Serial.printf(
        "PSRAM: %s\n",
        psramFound() ? "YES" : "NO"
    );

    if (psramFound())
    {
        Serial.printf(
            "PSRAM size: %u bytes\n",
            ESP.getPsramSize()
        );
    }

    if (!initCamera())
    {
        Serial.println("Camera initialization FAILED");
        return;
    }

    Serial.println("Camera initialization OK");
}

void loop()
{
    updateCamera();

    delay(10);
}