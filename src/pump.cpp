#include <Arduino.h>

#include "pump.h"


// ======================================================
// PUMP
// ======================================================

// GPIO20 -> 100...220 Ohm -> Gate IRLZ44N
static constexpr uint8_t PUMP_PIN = 20;

static bool pumpState = false;


// ======================================================
// INIT
// ======================================================

void initPump()
{
    pinMode(
        PUMP_PIN,
        OUTPUT
    );

    // При старте насос обязательно выключен.
    digitalWrite(
        PUMP_PIN,
        LOW
    );

    pumpState = false;

    Serial.println(
        "Pump: initialized, OFF"
    );
}


// ======================================================
// ON
// ======================================================

void pumpOn()
{
    digitalWrite(
        PUMP_PIN,
        HIGH
    );

    pumpState = true;

    Serial.println(
        "Pump: ON"
    );
}


// ======================================================
// OFF
// ======================================================

void pumpOff()
{
    digitalWrite(
        PUMP_PIN,
        LOW
    );

    pumpState = false;

    Serial.println(
        "Pump: OFF"
    );
}


// ======================================================
// STATE
// ======================================================

bool isPumpOn()
{
    return pumpState;
}