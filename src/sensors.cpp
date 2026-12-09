#include "sensors.h"
#include "weight.h"

// ---- Shared sensor objects (actual storage) ----
Adafruit_VL53L1X vl53l1x;
MAX30105         max30102;

// ---- Shared sensor health flags (actual storage) ----
bool g_tofReady  = false;
bool g_heartReady = false;
bool g_mlxReady  = false;

// ---- JSON status line (shared by STATUS and the periodic refresh) ----
void printSensorStatus(const char* status) {
  Serial.print(F("{\"type\":\"status\","));
  if (status != nullptr) {
    Serial.print(F("\"status\":\""));
    Serial.print(status);
    Serial.print(F("\","));
  }
  Serial.print(F("\"tof\":"));
  Serial.print(g_tofReady ? F("true") : F("false"));
  Serial.print(F(",\"heart\":"));
  Serial.print(g_heartReady ? F("true") : F("false"));
  Serial.print(F(",\"temperature\":"));
  Serial.print(g_mlxReady ? F("true") : F("false"));
  Serial.print(F(",\"weight\":"));
  Serial.print(g_weightReady ? F("true") : F("false"));
  Serial.println(F("}"));
}

// ---- I2C device probe (public for rescan) ----
bool i2cDeviceExists(uint8_t address) {
  Wire.beginTransmission(address);
  return Wire.endTransmission() == 0;
}

// ---- Sensor initialisation ----
bool initSensors() {
  // VL53L1X
  Serial.println(F("Initializing VL53L1X..."));
  if (vl53l1x.begin(VL53L1X_ADDR, &Wire)) {
    if (vl53l1x.startRanging()) {
      vl53l1x.setTimingBudget(100);
      g_tofReady = true;
      Serial.println(F("VL53L1X READY"));
    } else {
      Serial.println(F("VL53L1X RANGING FAILED"));
    }
  } else {
    Serial.println(F("VL53L1X NOT FOUND"));
  }

  // MLX90614
  Serial.println(F("Checking MLX90614..."));
  g_mlxReady = i2cDeviceExists(MLX90614_ADDR);
  Serial.println(g_mlxReady ? F("MLX90614 READY") : F("MLX90614 NOT FOUND"));

  // MAX30102
  Serial.println(F("Initializing MAX30102..."));
  if (max30102.begin(Wire, I2C_SPEED_STANDARD)) {
    max30102.setup(0x2A, 4, 2, 100, 411, 4096);
    max30102.setPulseAmplitudeRed(0x2A);
    max30102.setPulseAmplitudeIR(0x2A);
    max30102.setPulseAmplitudeGreen(0);
    g_heartReady = true;
    Serial.println(F("MAX30102 READY"));
  } else {
    Serial.println(F("MAX30102 NOT FOUND"));
  }

  // HX711 weight sensor
  initWeightSensor();

  return g_tofReady && g_heartReady && g_mlxReady && g_weightReady;
}

// ---- MLX90614 read (direct I2C with PEC byte) ----
float readMLXTemperature(uint8_t reg) {
  Wire.beginTransmission(MLX90614_ADDR);
  Wire.write(reg);
  byte error = Wire.endTransmission(false);
  if (error != 0) {
    return -999.0f;
  }

  Wire.requestFrom((uint8_t)MLX90614_ADDR, (uint8_t)3);
  if (Wire.available() < 3) {
    return -999.0f;
  }

  byte lowByte  = Wire.read();
  byte highByte = Wire.read();
  Wire.read(); // PEC byte

  uint16_t raw = ((uint16_t)highByte << 8) | lowByte;
  return (raw * 0.02f) - 273.15f;
}

// ---- VL53L1X single distance (cm) ----
float readDistanceCM() {
  unsigned long timeout = millis();
  while (!vl53l1x.dataReady()) {
    if (millis() - timeout > 1000) {
      return -1.0f;
    }
    delay(5);
  }

  int16_t distanceMM = vl53l1x.distance();
  vl53l1x.clearInterrupt();

  if (distanceMM <= 0) {
    return -1.0f;
  }
  return distanceMM / 10.0f;
}

// ---- Per-sensor re-initialisation ----
// Only run these on sensors that are missing: a re-init restarts ranging or
// clears the FIFO, which would abort a measurement that is in progress.

bool reinitTof(bool verbose) {
  if (verbose) {
    Serial.println(F("Re-initializing VL53L1X..."));
  }
  if (vl53l1x.begin(VL53L1X_ADDR, &Wire)) {
    if (vl53l1x.startRanging()) {
      vl53l1x.setTimingBudget(100);
      g_tofReady = true;
      if (verbose) {
        Serial.println(F("VL53L1X READY"));
      }
      return true;
    }
  }
  g_tofReady = false;
  if (verbose) {
    Serial.println(F("VL53L1X NOT FOUND"));
  }
  return false;
}

bool reinitMlx(bool verbose) {
  if (verbose) {
    Serial.println(F("Re-initializing MLX90614..."));
  }
  g_mlxReady = i2cDeviceExists(MLX90614_ADDR);
  if (verbose) {
    Serial.println(g_mlxReady ? F("MLX90614 READY") : F("MLX90614 NOT FOUND"));
  }
  return g_mlxReady;
}

bool reinitHeart(bool verbose) {
  if (verbose) {
    Serial.println(F("Re-initializing MAX30102..."));
  }
  if (max30102.begin(Wire, I2C_SPEED_STANDARD)) {
    max30102.setup(0x2A, 4, 2, 100, 411, 4096);
    max30102.setPulseAmplitudeRed(0x2A);
    max30102.setPulseAmplitudeIR(0x2A);
    max30102.setPulseAmplitudeGreen(0);
    g_heartReady = true;
    if (verbose) {
      Serial.println(F("MAX30102 READY"));
    }
    return true;
  }
  g_heartReady = false;
  if (verbose) {
    Serial.println(F("MAX30102 NOT FOUND"));
  }
  return false;
}

bool reinitWeight(bool verbose) {
  if (verbose) {
    Serial.println(F("Re-initializing HX711 weight sensor..."));
  }
  weightSensor.begin(HX711_DOUT_PIN, HX711_SCK_PIN);
  weightSensor.set_scale(g_weightScaleFactor);
  weightSensor.set_offset(static_cast<long>(g_weightOffset));

  // Bounded read: a missing HX711 must not block the firmware.
  long raw = 0;
  if (!readRawWeight(raw, WEIGHT_READ_TIMEOUT_MS)) {
    g_weightReady = false;
    if (verbose) {
      Serial.println(F("HX711 NOT FOUND"));
    }
    return false;
  }
  g_weightReady = true;
  if (verbose) {
    Serial.println(F("HX711 READY"));
  }
  return true;
}

// ---- Rescan: probe, then re-init only the sensors that are missing ----
bool rescanSensors(bool verbose) {
  if (verbose) {
    Serial.println(F("Rescanning sensors..."));
  }

  bool oldTof = g_tofReady;
  bool oldHeart = g_heartReady;
  bool oldMlx = g_mlxReady;
  bool oldWeight = g_weightReady;

  // Detect sensors that have gone away without touching the ones that work.
  if (g_tofReady && !i2cDeviceExists(VL53L1X_ADDR)) {
    g_tofReady = false;
  }
  if (g_mlxReady && !i2cDeviceExists(MLX90614_ADDR)) {
    g_mlxReady = false;
  }
  if (g_heartReady && !i2cDeviceExists(MAX30105_ADDRESS)) {
    g_heartReady = false;
  }

  if (!g_tofReady) {
    reinitTof(verbose);
  }
  if (!g_mlxReady) {
    reinitMlx(verbose);
  }
  if (!g_heartReady) {
    reinitHeart(verbose);
  }
  if (!g_weightReady) {
    reinitWeight(verbose);
  }

  bool anyChanged = false;
  if (oldTof != g_tofReady) anyChanged = true;
  if (oldHeart != g_heartReady) anyChanged = true;
  if (oldMlx != g_mlxReady) anyChanged = true;
  if (oldWeight != g_weightReady) anyChanged = true;

  if (verbose) {
    Serial.println(F("Rescan complete."));
  }
  return anyChanged;
}

// ---- Quiet periodic refresh: JSON output only when a flag changes ----
bool autoRefreshSensors() {
  bool changed = rescanSensors(false);
  if (changed) {
    printSensorStatus("changed");
  }
  return changed;
}
