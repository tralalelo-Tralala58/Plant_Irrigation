
#include <Arduino.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>

#include "config.h"
#include "sensors.h"
#include "display.h"
#include "tinyml.h"

Adafruit_ST7735 tft(TFT_CS, TFT_DC, TFT_RST);

static unsigned long lastDisplayUpdate = 0;
static const unsigned long DISPLAY_INTERVAL_MS = 1000;

void initDisplay()
{
    SPI.begin(
        TFT_SCLK,
        -1,
        TFT_MOSI,
        -1
    );

    // Standard ST7735 128x160
    tft.initR(INITR_BLACKTAB);

    tft.setSPISpeed(16000000);

    // Landscape: 160x128
    tft.setRotation(2);

    tft.fillScreen(ST77XX_BLACK);

    tft.setTextSize(1);
    tft.setTextColor(ST77XX_CYAN);

    tft.setCursor(2, 3);
    tft.print("PLANT MONITOR");

    Serial.println("ST7735 initialized");
}

void updateDisplay()
{
    unsigned long now = millis();

    if (now - lastDisplayUpdate < DISPLAY_INTERVAL_MS)
    {
        return;
    }

    lastDisplayUpdate = now;

    const SensorData& data = getSensorData();

    tft.fillRect(
        0, 23,
        tft.width(),
        tft.height() - 23,
        ST77XX_BLACK
    );

    tft.setTextSize(1);
    tft.setTextColor(ST77XX_WHITE);

    tft.setCursor(4, 27);
    tft.print("Temp: ");
    tft.print(data.temperature, 1);
    tft.print(" C");

    tft.setCursor(4, 41);
    tft.print("Humidity: ");
    tft.print(data.humidity, 1);
    tft.print(" %");

    tft.setCursor(4, 55);
    tft.print("Pressure: ");
    tft.print(data.pressure, 1);

    tft.setCursor(4, 69);
    tft.print("Light: ");
    tft.print(data.lux, 0);
    tft.print(" lux");

    tft.setCursor(4, 83);
    tft.print("Soil raw: ");
    tft.print(data.soilRaw);

    tft.setTextColor(ST77XX_GREEN);

    tft.setCursor(4, 99);
    tft.print("Plant: ");
    tft.print(getPredictionLabel());

    tft.setCursor(4, 113);
    tft.print("Confidence: ");
    tft.print(
        getPredictionConfidence() * 100.0f,
        1
    );
    tft.print("%");
}
