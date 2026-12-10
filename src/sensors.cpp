#include "sensors.h"
#include "weight.h"
#include "json.h"

// ---- Shared sensor objects (actual storage) ----
Adafruit_VL53L1X vl53l1x;
MAX30105         max30102;

// ---- Shared sensor health flags (actual storage) ----
bool g_tofReady  = false;
bool g_heartReady = false;
bool g_mlxReady  = false;

// ---- JSON status line (shared by STATUS and the periodic refresh) ----
void printSensorStatus(const char* status) {
  JsonWriter json;
  json.begin(F("status"));
  if (status != nullptr) {
    json.field(F("status"), status);
  }
  json.field(F("tof"), g_tofReady);
  json.field(F("heart"), g_heartReady);
  json.field(F("temperature"), g_mlxReady);
  json.field(F("weight"), g_weightReady);
  json.end();
}

// ---- I2C device probe (public for rescan) ----
bool i2cDeviceExists(uint8_t address) {
  Wire.beginTransmission(address);
  return Wire.endTransmission() == 0;
}

// ---- Sensor initialisation ----
bool initSensors() {
  // VL53L1X
  if (vl53l1x.begin(VL53L1X_ADDR, &Wire)) {
    if (vl53l1x.startRanging()) {
      vl53l1x.setTimingBudget(100);
      g_tofReady = true;
      JsonWriter json;
      json.begin(F("init"));
      json.field(F("sensor"), F("tof"));
      json.field(F("status"), F("ready"));
      json.end();
    } else {
      JsonWriter json;
      json.begin(F("init"));
      json.field(F("sensor"), F("tof"));
      json.field(F("status"), F("ranging_failed"));
      json.end();
    }
  } else {
    JsonWriter json;
    json.begin(F("init"));
    json.field(F("sensor"), F("tof"));
    json.field(F("status"), F("not_found"));
    json.end();
  }

  // MLX90614
  g_mlxReady = i2cDeviceExists(MLX90614_ADDR);
  {
    JsonWriter json;
    json.begin(F("init"));
    json.field(F("sensor"), F("temperature"));
    json.field(F("status"), g_mlxReady ? F("ready") : F("not_found"));
    json.end();
  }

  // MAX30102
  if (max30102.begin(Wire, I2C_SPEED_STANDARD)) {
    max30102.setup(0x2A, 4, 2, 100, 411, 4096);
    max30102.setPulseAmplitudeRed(0x2A);
    max30102.setPulseAmplitudeIR(0x2A);
    max30102.setPulseAmplitudeGreen(0);
    g_heartReady = true;
    JsonWriter json;
    json.begin(F("init"));
    json.field(F("sensor"), F("heart"));
    json.field(F("status"), F("ready"));
    json.end();
  } else {
    JsonWriter json;
    json.begin(F("init"));
    json.field(F("sensor"), F("heart"));
    json.field(F("status"), F("not_found"));
    json.end();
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

bool reinitTof() {
  if (vl53l1x.begin(VL53L1X_ADDR, &Wire) && vl53l1x.startRanging()) {
    vl53l1x.setTimingBudget(100);
    g_tofReady = true;
    return true;
  }
  g_tofReady = false;
  return false;
}

bool reinitMlx() {
  g_mlxReady = i2cDeviceExists(MLX90614_ADDR);
  return g_mlxReady;
}

bool reinitHeart() {
  if (max30102.begin(Wire, I2C_SPEED_STANDARD)) {
    max30102.setup(0x2A, 4, 2, 100, 411, 4096);
    max30102.setPulseAmplitudeRed(0x2A);
    max30102.setPulseAmplitudeIR(0x2A);
    max30102.setPulseAmplitudeGreen(0);
    g_heartReady = true;
    return true;
  }
  g_heartReady = false;
  return false;
}

bool reinitWeight() {
  weightSensor.begin(HX711_DOUT_PIN, HX711_SCK_PIN);
  weightSensor.set_scale(g_weightScaleFactor);
  weightSensor.set_offset(static_cast<long>(g_weightOffset));

  // Bounded read: a missing HX711 must not block the firmware.
  long raw = 0;
  g_weightReady = readRawWeight(raw, WEIGHT_READ_TIMEOUT_MS);
  return g_weightReady;
}

// ---- Rescan: probe, then re-init only the sensors that are missing ----
bool rescanSensors() {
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
    reinitTof();
  }
  if (!g_mlxReady) {
    reinitMlx();
  }
  if (!g_heartReady) {
    reinitHeart();
  }
  if (!g_weightReady) {
    reinitWeight();
  }

  return oldTof != g_tofReady ||
         oldHeart != g_heartReady ||
         oldMlx != g_mlxReady ||
         oldWeight != g_weightReady;
}
