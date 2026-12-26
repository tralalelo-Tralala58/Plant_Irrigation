#pragma once


// ======================================================
// SOIL MOISTURE SENSOR
// ======================================================

// AOUT capacitive soil sensor
#define SOIL_PIN 19


// ======================================================
// I2C SENSORS
// BME280 + BH1750
// ======================================================

#define SENSOR_SDA 1
#define SENSOR_SCL 2


// ======================================================
// ST7789
// ======================================================

#define TFT_CS    40
#define TFT_DC    41
#define TFT_RST   42
#define TFT_MOSI  48
#define TFT_SCLK  47


// ======================================================
// OV5640 CAMERA
// ======================================================

#define CAM_PWDN   -1
#define CAM_RESET  -1

#define CAM_XCLK   15

#define CAM_SIOD    4
#define CAM_SIOC    5

// Parallel data bus
#define CAM_D0     11   // Y2
#define CAM_D1      9   // Y3
#define CAM_D2      8   // Y4
#define CAM_D3     10   // Y5
#define CAM_D4     12   // Y6
#define CAM_D5     18   // Y7
#define CAM_D6     17   // Y8
#define CAM_D7     16   // Y9

#define CAM_VSYNC   6
#define CAM_HREF    7
#define CAM_PCLK   13


// ======================================================
// PUMP
// ======================================================

#define PUMP_PIN 20


// ======================================================
// CAMERA SETTINGS
// ======================================================

#define CAMERA_INTERVAL_MS 2000