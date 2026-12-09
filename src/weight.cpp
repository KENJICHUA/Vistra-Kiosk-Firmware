#include "weight.h"

// ---- Shared weight sensor object (actual storage) ----
HX711 weightSensor;

// ---- Shared weight sensor health flag (actual storage) ----
bool g_weightReady = false;

// ---- Bounded raw read ----
// HX711::read() calls wait_ready(), which waits forever when the chip is not
// connected. Always wait with a timeout first so a missing scale cannot hang.
bool readRawWeight(long& raw, unsigned long timeoutMs) {
  if (!weightSensor.wait_ready_timeout(timeoutMs)) {
    return false;
  }
  raw = weightSensor.read();
  return true;
}

// ---- Weight sensor initialisation ----
bool initWeightSensor() {
  Serial.println(F("Initializing HX711 weight sensor..."));

  weightSensor.begin(HX711_DOUT_PIN, HX711_SCK_PIN);

  // Apply persisted calibration
  weightSensor.set_scale(g_weightScaleFactor);
  weightSensor.set_offset(static_cast<long>(g_weightOffset));

  // Quick sanity read: if the sensor answers in time, mark it ready.
  // The raw value can be zero or negative at rest, so only the timeout decides.
  long raw = 0;
  if (!readRawWeight(raw, WEIGHT_READ_TIMEOUT_MS)) {
    Serial.println(F("HX711 NOT FOUND"));
    g_weightReady = false;
    return false;
  }

  g_weightReady = true;
  Serial.println(F("HX711 READY"));
  return true;
}

// ---- Read weight in kg ----
float readWeightKg(byte samples) {
  if (!g_weightReady || samples == 0) {
    return -999.0f;
  }

  // Average the raw samples, but stop at the first read that times out.
  long total = 0;
  byte taken = 0;
  for (byte i = 0; i < samples; i++) {
    long raw = 0;
    if (!readRawWeight(raw, WEIGHT_READ_TIMEOUT_MS)) {
      break;
    }
    total += raw;
    taken++;
    if (i + 1 < samples) {
      delay(10); // settle time between samples
    }
  }

  if (taken == 0) {
    return -999.0f;
  }

  float scale = weightSensor.get_scale();
  if (scale == 0.0f) {
    return -999.0f;
  }

  double average = static_cast<double>(total) / static_cast<double>(taken);
  float weight = static_cast<float>(
      (average - static_cast<double>(weightSensor.get_offset())) /
      static_cast<double>(scale));

  // Sanity check: slight negative drift after tare is allowed (down to -2.0 kg).
  if (weight < -2.0f || weight > MAX_WEIGHT_KG) {
    return -999.0f;
  }

  return weight;
}

// ---- Tare / zero the scale ----
bool tareWeight(byte samples) {
  if (!g_weightReady || samples == 0) {
    return false;
  }

  // Average raw samples with a timeout instead of the blocking HX711::tare().
  long total = 0;
  byte taken = 0;
  for (byte i = 0; i < samples; i++) {
    long raw = 0;
    if (!readRawWeight(raw, WEIGHT_READ_TIMEOUT_MS)) {
      break;
    }
    total += raw;
    taken++;
  }

  if (taken == 0) {
    return false;
  }

  weightSensor.set_offset(total / static_cast<long>(taken));

  // Keep the RAM calibration values in sync
  g_weightOffset = static_cast<float>(weightSensor.get_offset());
  g_weightScaleFactor = weightSensor.get_scale();

  return true;
}

// ---- WEIGHT command ----
void measureWeight() {
  if (!g_weightReady) {
    Serial.println(F("{\"type\":\"weight\",\"status\":\"sensor_error\"}"));
    return;
  }

  long raw = 0;
  if (!readRawWeight(raw, WEIGHT_READ_TIMEOUT_MS)) {
    Serial.println(F("{\"type\":\"weight\",\"status\":\"read_error\"}"));
    return;
  }

  float weight = readWeightKg(WEIGHT_SAMPLES);
  if (weight == -999.0f) {
    Serial.println(F("{\"type\":\"weight\",\"status\":\"read_error\"}"));
    return;
  }

  Serial.print(F("{\"type\":\"weight\",\"status\":\"success\",\"weight_kg\":"));
  Serial.print(weight, 2);
  Serial.print(F(",\"raw\":"));
  Serial.print(raw);
  Serial.print(F(",\"samples\":"));
  Serial.print(WEIGHT_SAMPLES);
  Serial.println(F("}"));
}
