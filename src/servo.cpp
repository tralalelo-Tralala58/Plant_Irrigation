
#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_PWMServoDriver.h>

#include "servo.h"

// Already initialized in sensors.cpp
extern TwoWire sensorWire;

static Adafruit_PWMServoDriver pwm(0x40, sensorWire);

static constexpr uint8_t SERVO_CHANNEL = 0;
static constexpr uint16_t SERVO_FREQ = 50;

// Angles for our flower pot
static constexpr int LEFT_ANGLE = 45;
static constexpr int CENTER_ANGLE = 90;
static constexpr int RIGHT_ANGLE = 135;

// SG90 pulse calibration
static constexpr int MIN_PULSE_US = 1000;
static constexpr int MAX_PULSE_US = 2000;

// Smooth movement
static constexpr int ANGLE_STEP = 2;
static constexpr unsigned long SERVO_INTERVAL_MS = 30;

static bool servoReady = false;
static bool sweeping = false;

static int currentAngle = CENTER_ANGLE;
static int targetAngle = CENTER_ANGLE;

static unsigned long lastServoUpdate = 0;


// ======================================================
// WRITE ANGLE
// ======================================================

static void writeAngle(int angle)
{
    if (!servoReady)
        return;

    angle = constrain(angle, 0, 180);

    uint16_t pulse = map(
        angle,
        0, 180,
        MIN_PULSE_US,
        MAX_PULSE_US
    );

    pwm.writeMicroseconds(
        SERVO_CHANNEL,
        pulse
    );
}


// ======================================================
// INITIALIZATION
// ======================================================

bool initServo()
{
    Serial.println("Initializing PCA9685...");

    sensorWire.beginTransmission(0x40);

    if (sensorWire.endTransmission() != 0)
    {
        Serial.println("PCA9685 NOT FOUND");
        return false;
    }

    if (!pwm.begin())
    {
        Serial.println("PCA9685 initialization FAILED");
        return false;
    }

    pwm.setPWMFreq(SERVO_FREQ);
    delay(10);

    servoReady = true;
    sweeping = false;

    currentAngle = CENTER_ANGLE;
    targetAngle = CENTER_ANGLE;

    lastServoUpdate = millis();

    writeAngle(CENTER_ANGLE);

    Serial.println("PCA9685: OK");
    Serial.println("Servo: center 90 degrees");

    return true;
}


// ======================================================
// START SWEEP
// ======================================================

bool startServoSweep()
{
    if (!servoReady)
        return false;

    sweeping = true;

    // First move to the left
    targetAngle = LEFT_ANGLE;

    Serial.println("Servo sweep started");

    return true;
}


// ======================================================
// STOP SWEEP
// ======================================================

void stopServoSweep()
{
    sweeping = false;

    // Smoothly return to center
    targetAngle = CENTER_ANGLE;

    Serial.println("Servo returning to center");
}


// ======================================================
// UPDATE SERVO
// ======================================================

void updateServo()
{
    if (!servoReady)
        return;

    unsigned long now = millis();

    if (now - lastServoUpdate < SERVO_INTERVAL_MS)
        return;

    lastServoUpdate = now;

    int previousAngle = currentAngle;

    if (currentAngle < targetAngle)
    {
        currentAngle += ANGLE_STEP;

        if (currentAngle > targetAngle)
            currentAngle = targetAngle;
    }
    else if (currentAngle > targetAngle)
    {
        currentAngle -= ANGLE_STEP;

        if (currentAngle < targetAngle)
            currentAngle = targetAngle;
    }

    if (currentAngle != previousAngle)
    {
        writeAngle(currentAngle);
    }

    // Change direction at the edge
    if (sweeping && currentAngle == targetAngle)
    {
        if (targetAngle == LEFT_ANGLE)
        {
            targetAngle = RIGHT_ANGLE;
        }
        else
        {
            targetAngle = LEFT_ANGLE;
        }
    }
}


// ======================================================
// STATUS
// ======================================================

bool isServoReady()
{
    return servoReady;
}
