#include <Arduino.h>
#include <Wire.h>
#include <RTClib.h>

#include "rtc_clock.h"

// Эта же шина используется BME280, BH1750 и PCA9685.
extern TwoWire sensorWire;

static RTC_DS3231 rtc;
static bool rtcAvailable = false;
static bool rtcTimeValid = false;

bool initRtcClock()
{
    rtcAvailable = rtc.begin(&sensorWire);
    rtcTimeValid = false;

    if (!rtcAvailable)
    {
        Serial.println("RTC DS3231: NOT FOUND (0x68)");
        return false;
    }

    if (!rtc.lostPower())
    {
        const DateTime now = rtc.now();
        rtcTimeValid = now.isValid() &&
                       now.year() >= 2024 && now.year() <= 2099;
    }

    Serial.println(rtcTimeValid ?
        "RTC DS3231: OK" :
        "RTC DS3231: set time from web page");

    return true;
}

bool isRtcAvailable()
{
    return rtcAvailable;
}

bool isRtcTimeValid()
{
    return rtcAvailable && rtcTimeValid;
}

int getRtcHour()
{
    if (!isRtcTimeValid()) return -1;
    return rtc.now().hour();
}

String getRtcDateTime()
{
    if (!isRtcTimeValid()) return String();

    const DateTime now = rtc.now();
    char value[24];
    snprintf(value, sizeof(value), "%02u.%02u.%04u %02u:%02u:%02u",
             (unsigned)now.day(), (unsigned)now.month(),
             (unsigned)now.year(), (unsigned)now.hour(),
             (unsigned)now.minute(), (unsigned)now.second());
    return String(value);
}

bool setRtcTime(int year, int month, int day,
                int hour, int minute, int second)
{
    if (!rtcAvailable) return false;

    if (year < 2024 || year > 2099 ||
        month < 1 || month > 12 ||
        day < 1 || day > 31 ||
        hour < 0 || hour > 23 ||
        minute < 0 || minute > 59 ||
        second < 0 || second > 59)
    {
        return false;
    }

    const DateTime value(year, month, day, hour, minute, second);
    if (!value.isValid()) return false;

    rtc.adjust(value);
    rtcTimeValid = true;
    Serial.println("RTC DS3231: time synchronized from browser");
    return true;
}
