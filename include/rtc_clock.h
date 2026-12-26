#ifndef RTC_CLOCK_H
#define RTC_CLOCK_H

#include <Arduino.h>

// Вызвать после initSensors(): он уже запускает общую шину sensorWire.
bool initRtcClock();
bool isRtcAvailable();
bool isRtcTimeValid();
int getRtcHour();                 // -1, если часы отсутствуют/не настроены
String getRtcDateTime();         // ДД.ММ.ГГГГ ЧЧ:ММ:СС или пустая строка
bool setRtcTime(int year, int month, int day,
                int hour, int minute, int second);

#endif
