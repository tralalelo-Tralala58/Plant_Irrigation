#pragma once

#include <Arduino.h>


// Инициализация TensorFlow Lite Micro
bool initTinyML();


// Запуск классификации последнего кадра камеры
bool runTinyMLInference();


// Готова ли модель
bool isTinyMLReady();


// Последний результат
const char* getPredictionLabel();

float getPredictionConfidence();

float getPredictionScore(uint8_t classIndex);


// Время только самого Invoke()
float getLastInferenceTimeMs();