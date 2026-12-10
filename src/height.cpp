#include "height.h"
#include "json.h"

// ---- Internal: person-under-sensor detection ----
bool personUnderHeightSensor() {
  float distance = readDistanceCM();
  if (distance <= 0) {
    return false;
  }
  float calculatedHeight = g_sensorToFloorCm - distance;
  return (calculatedHeight >= MIN_PERSON_HEIGHT_CM &&
          calculatedHeight <= MAX_PERSON_HEIGHT_CM);
}

// ---- HEIGHT command ----
void measureHeight() {
  if (!g_tofReady) {
    printJsonStatus(F("height"), F("sensor_error"));
    return;
  }

  printJsonStatus(F("height"), F("waiting_for_person"));

  unsigned long startWait = millis();
  while (!personUnderHeightSensor()) {
    if (millis() - startWait > HEIGHT_WAIT_TIMEOUT) {
      printJsonStatus(F("height"), F("no_person"));
      return;
    }
    delay(100);
  }

  printJsonStatus(F("height"), F("measuring"));

  for (byte attempt = 1; attempt <= HEIGHT_MAX_ATTEMPTS; attempt++) {
    float samples[HEIGHT_SAMPLES];
    bool failed = false;

    for (byte i = 0; i < HEIGHT_SAMPLES; i++) {
      float distance = readDistanceCM();
      if (distance <= 0) {
        failed = true;
        break;
      }
      samples[i] = distance;
      delay(70);
    }

    if (failed) {
      printJsonStatus(F("height"), F("read_error"));
      return;
    }

    float sortedSamples[HEIGHT_SAMPLES];
    for (byte i = 0; i < HEIGHT_SAMPLES; i++) {
      sortedSamples[i] = samples[i];
    }
    sortFloatArray(sortedSamples, HEIGHT_SAMPLES);

    float minDistance = sortedSamples[0];
    float maxDistance = sortedSamples[HEIGHT_SAMPLES - 1];
    float spread = maxDistance - minDistance;
    float medianDistance = medianFloat(samples, HEIGHT_SAMPLES);
    float height = g_sensorToFloorCm - medianDistance;

    // Height range check
    if (height < MIN_PERSON_HEIGHT_CM || height > MAX_PERSON_HEIGHT_CM) {
      printJsonStatus(F("height"), F("invalid_position"));
      return;
    }

    // Height stability
    if (spread > HEIGHT_MAX_SPREAD_CM) {
      if (attempt < HEIGHT_MAX_ATTEMPTS) {
        JsonWriter json;
        json.begin(F("height"));
        json.field(F("status"), F("retrying"));
        json.field(F("attempt"), attempt);
        json.field(F("spread_cm"), spread, 1);
        json.end();
        delay(500);
        continue;
      }
      JsonWriter json;
      json.begin(F("height"));
      json.field(F("status"), F("unstable"));
      json.field(F("spread_cm"), spread, 1);
      json.end();
      return;
    }

    // Stability label
    const char* stability;
    if (spread <= 0.5f) {
      stability = "excellent";
    } else if (spread <= 1.0f) {
      stability = "good";
    } else {
      stability = "acceptable";
    }

    // Height success
    JsonWriter json;
    json.begin(F("height"));
    json.field(F("status"), F("success"));
    json.field(F("distance_cm"), medianDistance, 1);
    json.field(F("height_cm"), height, 1);
    json.field(F("samples"), HEIGHT_SAMPLES);
    json.field(F("spread_cm"), spread, 1);
    json.field(F("stability"), stability);
    json.end();
    return;
  }
}
