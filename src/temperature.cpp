#include "temperature.h"
#include "json.h"

// ---- Internal: hand detection ----
bool detectHand(float& ambient, float& objectTemp) {
  ambient = readMLXTemperature(MLX_AMBIENT_REG);
  objectTemp = readMLXTemperature(MLX_OBJECT_REG);
  if (ambient == -999.0f || objectTemp == -999.0f) {
    return false;
  }
  float difference = objectTemp - ambient;
  // Reject fire/extreme heat (delta too large = not a hand)
  if (difference > HAND_MAX_DELTA_C) {
    return false;
  }
  return difference >= HAND_MIN_DELTA_C;
}

// ---- TEMPERATURE command ----
void measureTemperature() {
  if (!g_mlxReady) {
    printJsonStatus(F("temperature"), F("sensor_error"));
    return;
  }

  printJsonStatus(F("temperature"), F("waiting_for_hand"));

  unsigned long waitStart = millis();
  float ambient = 0.0f;
  float handTemperature = 0.0f;

  // Wait for hand
  while (!detectHand(ambient, handTemperature)) {
    if (millis() - waitStart > HAND_WAIT_TIMEOUT) {
      printJsonStatus(F("temperature"), F("no_hand"));
      return;
    }
    delay(100);
  }

  // Hand stabilization
  printJsonStatus(F("temperature"), F("stabilizing"));
  unsigned long stabilizeStart = millis();
  while (millis() - stabilizeStart < HAND_STABILIZE_MS) {
    float currentAmbient;
    float currentObject;
    if (!detectHand(currentAmbient, currentObject)) {
      printJsonStatus(F("temperature"), F("hand_removed"));
      return;
    }
    delay(100);
  }

  printJsonStatus(F("temperature"), F("measuring"));

  // Collect temperature samples
  float temperatureSamples[TEMP_SAMPLES];
  float ambientSamples[TEMP_SAMPLES];

  for (byte i = 0; i < TEMP_SAMPLES; i++) {
    float currentAmbient = readMLXTemperature(MLX_AMBIENT_REG);
    float currentObject = readMLXTemperature(MLX_OBJECT_REG);
    if (currentAmbient == -999.0f || currentObject == -999.0f) {
      printJsonStatus(F("temperature"), F("read_error"));
      return;
    }
    float difference = currentObject - currentAmbient;
    if (difference < HAND_MIN_DELTA_C || difference > HAND_MAX_DELTA_C) {
      printJsonStatus(F("temperature"), F("hand_removed"));
      return;
    }
    ambientSamples[i] = currentAmbient;
    temperatureSamples[i] = currentObject;
    delay(100);
  }

  // Temperature medians
  float rawTemperature = medianFloat(temperatureSamples, TEMP_SAMPLES);
  float medianAmbient = medianFloat(ambientSamples, TEMP_SAMPLES);

  // Temperature spread
  float sortedTemps[TEMP_SAMPLES];
  for (byte i = 0; i < TEMP_SAMPLES; i++) {
    sortedTemps[i] = temperatureSamples[i];
  }
  sortFloatArray(sortedTemps, TEMP_SAMPLES);
  float spread = sortedTemps[TEMP_SAMPLES - 1] - sortedTemps[0];

  // Temperature stability check
  if (spread > TEMP_MAX_SPREAD_C) {
    JsonWriter json;
    json.begin(F("temperature"));
    json.field(F("status"), F("unstable"));
    json.field(F("spread"), spread, 2);
    json.end();
    return;
  }

  // Temperature calibration
  float calibratedTemperature = (rawTemperature * g_tempCalScale) + g_tempCalOffset;

  // Stability label
  const char* stability;
  if (spread <= 0.15f) {
    stability = "excellent";
  } else if (spread <= 0.40f) {
    stability = "good";
  } else {
    stability = "acceptable";
  }

  // Temperature success
  JsonWriter json;
  json.begin(F("temperature"));
  json.field(F("status"), F("success"));
  json.field(F("measurement"), F("hand_skin"));
  json.field(F("ambient"), medianAmbient, 2);
  json.field(F("raw_temperature"), rawTemperature, 2);
  json.field(F("temperature"), calibratedTemperature, 2);
  json.field(F("samples"), TEMP_SAMPLES);
  json.field(F("spread"), spread, 2);
  json.field(F("stability"), stability);
  json.end();
}
