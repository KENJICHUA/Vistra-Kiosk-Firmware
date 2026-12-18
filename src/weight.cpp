#include "weight.h"
#include "json.h"

// ---- Shared weight sensor object (actual storage) ----
HX711 weightSensor;

// ---- Shared weight sensor health flag (actual storage) ----
bool g_weightReady = false;

// ---- Bounded raw read ----
// HX711::read() calls wait_ready(), which waits forever when the chip is not
// connected. Always wait with a timeout first so a missing scale cannot hang.
bool readRawWeight(long& raw, unsigned long timeoutMs) {
  if (!weightSensor.wait_ready_timeout(timeoutMs)) {
    // A missing HX711 must be reported so RESCAN can find it again.
    g_weightReady = false;
    return false;
  }
  raw = weightSensor.read();
  return true;
}

// ---- Average of `samples` bounded raw reads ----
// Stops at the first timed-out read and keeps the samples taken so far.
static bool averageRawWeight(byte samples, long& average) {
  if (!g_weightReady || samples == 0) {
    return false;
  }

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
  average = total / static_cast<long>(taken);
  return true;
}

// ---- Shared HX711 setup: pins and persisted calibration (no output) ----
void beginWeightSensor() {
  weightSensor.begin(HX711_DOUT_PIN, HX711_SCK_PIN);

  // The HX711 library sets DOUT to plain INPUT on AVR (its #ifdef ARCH_ESPRESSIF
  // check is always true), so a missing board leaves the pin floating and
  // is_ready() sees LOW. Enable the pull-up so an absent chip reads HIGH.
  pinMode(HX711_DOUT_PIN, INPUT_PULLUP);
  weightSensor.set_scale(g_weightScaleFactor);
  weightSensor.set_offset(static_cast<long>(g_weightOffset));
}

// ---- Weight sensor initialisation ----
bool initWeightSensor() {
  beginWeightSensor();

  // If the sensor answers in time, it is ready. The raw value can be zero or
  // negative at rest, so only the timeout decides.
  long raw = 0;
  if (!readRawWeight(raw, WEIGHT_READ_TIMEOUT_MS)) {
    g_weightReady = false;
    printInit(F("weight"), F("not_found"));
    return false;
  }

  g_weightReady = true;
  printInit(F("weight"), F("ready"));
  return true;
}

// ---- Read weight in kg ----
float readWeightKg(byte samples) {
  long average = 0;
  if (!averageRawWeight(samples, average)) {
    return -999.0f;
  }

  float scale = weightSensor.get_scale();
  if (scale == 0.0f) {
    return -999.0f;
  }

  float weight = static_cast<float>(
      static_cast<double>(average - weightSensor.get_offset()) /
      static_cast<double>(scale));

  // Slight negative drift after tare is allowed (down to -2.0 kg).
  if (weight < -2.0f || weight > MAX_WEIGHT_KG) {
    return -999.0f;
  }

  return weight;
}

// ---- Tare / zero the scale ----
bool tareWeight(byte samples) {
  long average = 0;
  if (!averageRawWeight(samples, average)) {
    return false;
  }

  weightSensor.set_offset(average);

  // Keep the RAM calibration value in sync
  g_weightOffset = static_cast<float>(average);

  return true;
}

// ---- TARE command ----
void tareScale() {
  if (!g_weightReady) {
    printJsonStatus(F("tare"), F("sensor_error"));
    return;
  }

  if (!tareWeight(WEIGHT_SAMPLES)) {
    printJsonStatus(F("tare"), F("read_error"));
    return;
  }

  // Persist the new offset so it survives a reboot
  bool saved = calibrationSave();

  JsonWriter json;
  json.begin(F("tare"));
  json.field(F("status"), F("success"));
  json.field(F("offset"), static_cast<long>(g_weightOffset));
  json.field(F("saved"), saved);
  json.end();
}

// ---- WEIGHT command ----
void measureWeight() {
  if (!g_weightReady) {
    printJsonStatus(F("weight"), F("sensor_error"));
    return;
  }

  long raw = 0;
  if (!readRawWeight(raw, WEIGHT_READ_TIMEOUT_MS)) {
    printJsonStatus(F("weight"), F("read_error"));
    return;
  }

  float weight = readWeightKg(WEIGHT_SAMPLES);
  if (weight == -999.0f) {
    printJsonStatus(F("weight"), F("read_error"));
    return;
  }

  JsonWriter json;
  json.begin(F("weight"));
  json.field(F("status"), F("success"));
  json.field(F("weight_kg"), weight, 2);
  json.field(F("raw"), raw);
  json.field(F("samples"), WEIGHT_SAMPLES);
  json.end();
}
