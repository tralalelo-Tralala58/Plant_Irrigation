#ifndef SERVO_H
#define SERVO_H

bool initServo();
void updateServo();

bool startServoSweep();
void stopServoSweep();

bool isServoReady();

#endif
