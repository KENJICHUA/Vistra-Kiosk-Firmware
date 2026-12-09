#ifndef VISTRA_SENSORS_H
#define VISTRA_SENSORS_H

#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_VL53L1X.h>
#include <MAX30105.h>

#include "config.h"

// ---- Shared sensor objects (defined in sensors.cpp) ----
extern Adafruit_VL53L1X vl53l1x;
extern MAX30105         max30102;

// ---- Shared sensor health flags (defined in sensors.cpp) ----
extern bool g_tofReady;
extern bool g_heartReady;
extern bool g_mlxReady;

// ---- Cross-module sensor operations ----
bool initSensors();
float readMLXTemperature(uint8_t reg);
float readDistanceCM();

// ---- Status output ----
void printSensorStatus(const char* status = nullptr);  // one JSON line

// ---- Hot-swap / rescan ----
// `verbose` prints human-readable progress lines. Use false on the periodic
// check, which must not add non-JSON text to the protocol stream.
bool rescanSensors(bool verbose = true);   // probe, then re-init only missing sensors
bool autoRefreshSensors();                 // quiet periodic probe, JSON only on change
bool reinitTof(bool verbose = true);       // re-init VL53L1X only
bool reinitMlx(bool verbose = true);       // re-init MLX90614 only
bool reinitHeart(bool verbose = true);     // re-init MAX30102 only
bool reinitWeight(bool verbose = true);    // re-init HX711 only
bool i2cDeviceExists(uint8_t address);     // I2C device probe (public for rescan)

#endif // VISTRA_SENSORS_H
