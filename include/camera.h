#pragma once

#include <Arduino.h>

bool initCamera();

void updateCamera();

bool isFrameReady();

const uint8_t* getLatestFrame();

size_t getLatestFrameSize();

uint16_t getLatestFrameWidth();

uint16_t getLatestFrameHeight();