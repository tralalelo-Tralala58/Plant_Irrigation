#include <Arduino.h>

#include "esp_camera.h"
#include "esp_heap_caps.h"

#include "config.h"
#include "camera.h"


// ======================================================
// INTERNAL STATE
// ======================================================

static uint8_t* latestFrame = nullptr;

static size_t latestFrameSize = 0;
static size_t latestFrameCapacity = 0;

static uint16_t latestFrameWidth = 0;
static uint16_t latestFrameHeight = 0;

static bool frameReady = false;

static unsigned long lastCameraUpdate = 0;


// ======================================================
// CAMERA INIT
// ======================================================

bool initCamera()
{
    camera_config_t config = {};

    // --------------------------------------------------
    // Camera pins
    // --------------------------------------------------

    config.pin_pwdn = CAM_PWDN;
    config.pin_reset = CAM_RESET;

    config.pin_xclk = CAM_XCLK;

    config.pin_sccb_sda = CAM_SIOD;
    config.pin_sccb_scl = CAM_SIOC;

    config.pin_d0 = CAM_D0;
    config.pin_d1 = CAM_D1;
    config.pin_d2 = CAM_D2;
    config.pin_d3 = CAM_D3;
    config.pin_d4 = CAM_D4;
    config.pin_d5 = CAM_D5;
    config.pin_d6 = CAM_D6;
    config.pin_d7 = CAM_D7;

    config.pin_vsync = CAM_VSYNC;
    config.pin_href = CAM_HREF;
    config.pin_pclk = CAM_PCLK;


    // --------------------------------------------------
    // Camera clock
    // --------------------------------------------------

    config.xclk_freq_hz = 20000000;

    config.ledc_timer = LEDC_TIMER_0;
    config.ledc_channel = LEDC_CHANNEL_0;


    // --------------------------------------------------
    // Image format
    // --------------------------------------------------

    // OV5640 performs JPEG compression itself.
    config.pixel_format = PIXFORMAT_JPEG;

    // Start with 800x600.
    // Later we can test XGA 1024x768.
    config.frame_size = FRAMESIZE_SVGA;

    // JPEG quality:
    // smaller number = better quality / larger file
    // larger number  = worse quality / smaller file
    config.jpeg_quality = 10;


    // --------------------------------------------------
    // Frame buffers
    // --------------------------------------------------

    // We have 8 MB PSRAM, so use two frame buffers.
    config.fb_count = 1;

    config.fb_location = CAMERA_FB_IN_PSRAM;

    // We normally want the newest available image.
    config.grab_mode = CAMERA_GRAB_WHEN_EMPTY;


    // ==================================================
    // INITIALIZE CAMERA
    // ==================================================

    Serial.println();
    Serial.println("Initializing OV5640 camera...");

    esp_err_t err = esp_camera_init(&config);

    if (err != ESP_OK)
    {
        Serial.printf(
            "Camera init failed: 0x%X\n",
            err
        );

        return false;
    }


    // ==================================================
    // SENSOR
    // ==================================================

    sensor_t* sensor = esp_camera_sensor_get();

    if (sensor == nullptr)
    {
        Serial.println(
            "Camera sensor not detected!"
        );

        esp_camera_deinit();

        return false;
    }


    Serial.printf(
        "Camera PID: 0x%04X\n",
        sensor->id.PID
    );


    // --------------------------------------------------
    // Orientation
    // --------------------------------------------------

    // Пока оставляем без переворота.
    //
    // Если изображение окажется перевёрнутым,
    // поменяем оба значения на 1.
    //
    // Это намного лучше, чем вращать JPEG/RGB
    // программно на ESP32.

    int vflipResult =
        sensor->set_vflip(
            sensor,
            1
        );

    int hmirrorResult =
        sensor->set_hmirror(
            sensor,
            1
        );


    Serial.printf(
        "vflip result: %d\n",
        vflipResult
    );

    Serial.printf(
        "hmirror result: %d\n",
        hmirrorResult
    );


    // ================================================
    // OV5640 HEAT OPTIMIZATION
    // ================================================

    if (sensor->id.PID == 0x5640)
    {
        // Reduce IO drive strength
        // 0x40 = 2x drive strength
        // 0x00 = 1x (minimum)

        int result = sensor->set_reg(
            sensor,
            0x302C,
            0xC0,
            0x00
        );

        Serial.printf(
            "OV5640 IO optimization: %s\n",
            result == 0 ? "OK" : "FAILED"
        );
    }


    // ==================================================
    // RESET OUR FRAME STATE
    // ==================================================

    frameReady = false;

    latestFrameSize = 0;
    latestFrameCapacity = 0;

    latestFrameWidth = 0;
    latestFrameHeight = 0;

    lastCameraUpdate = 0;


    Serial.println(
        "Camera: OK"
    );

    return true;
}


// ======================================================
// CAMERA UPDATE
// ======================================================

void updateCamera()
{
    const unsigned long now = millis();


    // --------------------------------------------------
    // Capture interval
    // --------------------------------------------------

    if (
        frameReady &&
        now - lastCameraUpdate <
            CAMERA_INTERVAL_MS
    )
    {
        return;
    }

    lastCameraUpdate = now;


    // ==================================================
    // GET FRAME FROM CAMERA
    // ==================================================

    camera_fb_t* fb =
        esp_camera_fb_get();

    if (fb == nullptr)
    {
        Serial.println(
            "Camera capture failed"
        );

        return;
    }


    // ==================================================
    // VERIFY FORMAT
    // ==================================================

    if (fb->format != PIXFORMAT_JPEG)
    {
        Serial.printf(
            "Unexpected camera format: %d\n",
            fb->format
        );

        esp_camera_fb_return(fb);

        return;
    }


    Serial.printf(
        "JPEG frame: %ux%u, %u bytes\n",
        fb->width,
        fb->height,
        (unsigned int)fb->len
    );


    // ==================================================
    // ALLOCATE / EXPAND JPEG BUFFER
    // ==================================================

    if (fb->len > latestFrameCapacity)
    {
        // Allocate a little more than currently required,
        // so we don't realloc on every slightly larger JPEG.

        size_t newCapacity =
            fb->len + 16 * 1024;


        uint8_t* newBuffer =
            (uint8_t*)heap_caps_malloc(
                newCapacity,
                MALLOC_CAP_SPIRAM |
                MALLOC_CAP_8BIT
            );


        if (newBuffer == nullptr)
        {
            Serial.printf(
                "Cannot allocate JPEG buffer: %u bytes\n",
                (unsigned int)newCapacity
            );

            esp_camera_fb_return(fb);

            return;
        }


        // Old frame is no longer needed.
        if (latestFrame != nullptr)
        {
            heap_caps_free(
                latestFrame
            );
        }


        latestFrame =
            newBuffer;

        latestFrameCapacity =
            newCapacity;


        Serial.printf(
            "JPEG buffer allocated: %u bytes\n",
            (unsigned int)latestFrameCapacity
        );
    }


    // ==================================================
    // COPY JPEG TO OUR PSRAM BUFFER
    // ==================================================

    memcpy(
        latestFrame,
        fb->buf,
        fb->len
    );


    latestFrameSize =
        fb->len;

    latestFrameWidth =
        fb->width;

    latestFrameHeight =
        fb->height;

    frameReady = true;


    // ==================================================
    // RETURN CAMERA FRAMEBUFFER
    // ==================================================

    esp_camera_fb_return(
        fb
    );


    Serial.println(
        "New JPEG frame stored"
    );
}


// ======================================================
// FRAME STATUS
// ======================================================

bool isFrameReady()
{
    return frameReady;
}


// ======================================================
// GET JPEG DATA
// ======================================================

const uint8_t* getLatestFrame()
{
    return latestFrame;
}


// ======================================================
// GET JPEG SIZE
// ======================================================

size_t getLatestFrameSize()
{
    return latestFrameSize;
}


// ======================================================
// GET FRAME WIDTH
// ======================================================

uint16_t getLatestFrameWidth()
{
    return latestFrameWidth;
}


// ======================================================
// GET FRAME HEIGHT
// ======================================================

uint16_t getLatestFrameHeight()
{
    return latestFrameHeight;
}