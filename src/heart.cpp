#include "heart.h"
#include "calibration.h"
#include "json.h"

// ---- Module-internal sample buffers (800 bytes static RAM) ----
static uint32_t g_irBuffer[HEART_BUFFER_SIZE];
static uint32_t g_redBuffer[HEART_BUFFER_SIZE];

// ---- Outcome of one measurement attempt ----
enum HeartStage : uint8_t {
  HEART_OK = 0,
  HEART_INSUFFICIENT,      // too few valid windows
  HEART_UNSTABLE_FILTER,   // too few windows after the outlier filter
  HEART_UNSTABLE_SPREAD,   // spread above the accepted limits
  HEART_TRANSIENT          // finger removed, saturated or read error (line printed)
};

struct HeartResult {
  HeartStage stage;
  uint8_t    validWindows;
  uint8_t    filteredCount;
  int        bpmSpread;
  int        spo2Spread;
  int        finalBPM;
  int        finalSPO2;
};

// ---- Internal: acquire one red/IR sample from the FIFO head with timeout ----
// Use getFIFORed/getFIFOIR + nextSample, so each sample is used exactly once
// and stays in acquisition order. getRed/getIR return the newest sample, which
// gives duplicates and breaks the rate assumption of the SpO2 algorithm.
static bool getHeartSample(uint32_t& red, uint32_t& ir, unsigned long timeoutMs = 1000) {
  unsigned long start = millis();
  while (millis() - start < timeoutMs) {
    max30102.check();
    if (max30102.available()) {
      red = max30102.getFIFORed();
      ir = max30102.getFIFOIR();
      max30102.nextSample();
      return true;
    }
  }
  return false;
}

// ---- Internal: accept one sample during measurement ----
// Prints the matching status line and returns false on a bad sample.
static bool acceptHeartSample(uint32_t ir) {
  if (ir < FINGER_REMOVED_THRESHOLD) {
    printJsonStatus(F("heart"), F("finger_removed"));
    return false;
  }
  if (ir > FINGER_IR_MAX) {
    printJsonStatus(F("heart"), F("sensor_saturated"));
    return false;
  }
  return true;
}

// ---- Internal: one measurement attempt ----
// The finger is already present and stable.
static HeartResult measureHeartOnce() {
  HeartResult res = {};
  res.stage = HEART_TRANSIENT;

  // Clear the sensor FIFO and the samples the library still holds.
  max30102.clearFIFO();
  while (max30102.available()) {
    max30102.nextSample();
  }
  delay(100);

  // The library reads one slot behind its write head. The first read after a
  // clear therefore returns an old slot. Drop that sample.
  uint32_t red;
  uint32_t ir;
  getHeartSample(red, ir, 250);

  printJsonStatus(F("heart"), F("measuring"));

  // Initial 100 samples
  for (int i = 0; i < HEART_BUFFER_SIZE; i++) {
    uint32_t red;
    uint32_t ir;
    if (!getHeartSample(red, ir)) {
      printJsonStatus(F("heart"), F("read_error"));
      return res;
    }
    if (!acceptHeartSample(ir)) {
      return res;
    }
    g_redBuffer[i] = red;
    g_irBuffer[i] = ir;
  }

  int bpmResults[HEART_WINDOWS];
  int spo2Results[HEART_WINDOWS];
  byte validWindows = 0;

  // Five overlapping windows
  for (byte window = 0; window < HEART_WINDOWS; window++) {
    int32_t spo2;
    int8_t  validSPO2;
    int32_t heartRate;
    int8_t  validHeartRate;

    maxim_heart_rate_and_oxygen_saturation(
      g_irBuffer, HEART_BUFFER_SIZE, g_redBuffer,
      &spo2, &validSPO2, &heartRate, &validHeartRate);

    // Store valid window
    if (validHeartRate && validSPO2 &&
        heartRate >= MIN_BPM && heartRate <= MAX_BPM &&
        spo2 >= MIN_SPO2 && spo2 <= MAX_SPO2) {
      bpmResults[validWindows] = (int)heartRate;
      spo2Results[validWindows] = (int)spo2;
      validWindows++;
    }

    // Shift 75 + collect 25 new
    if (window < HEART_WINDOWS - 1) {
      for (int i = 25; i < HEART_BUFFER_SIZE; i++) {
        g_redBuffer[i - 25] = g_redBuffer[i];
        g_irBuffer[i - 25] = g_irBuffer[i];
      }
      for (int i = 75; i < HEART_BUFFER_SIZE; i++) {
        uint32_t red;
        uint32_t ir;
        if (!getHeartSample(red, ir)) {
          printJsonStatus(F("heart"), F("read_error"));
          return res;
        }
        if (!acceptHeartSample(ir)) {
          return res;
        }
        g_redBuffer[i] = red;
        g_irBuffer[i] = ir;
      }
    }
  }

  res.validWindows = validWindows;

  // Minimum valid windows
  if (validWindows < MIN_VALID_HEART_WINDOWS) {
    res.stage = HEART_INSUFFICIENT;
    return res;
  }

  // Median before filtering
  int medianBPM = medianInt(bpmResults, validWindows);
  int medianSPO2 = medianInt(spo2Results, validWindows);

  // Outlier filter
  int filteredBPM[HEART_WINDOWS];
  int filteredSPO2[HEART_WINDOWS];
  byte filteredCount = 0;

  for (byte i = 0; i < validWindows; i++) {
    int bpmDifference = abs(bpmResults[i] - medianBPM);
    int spo2Difference = abs(spo2Results[i] - medianSPO2);
    if (bpmDifference <= BPM_OUTLIER_LIMIT && spo2Difference <= SPO2_OUTLIER_LIMIT) {
      filteredBPM[filteredCount] = bpmResults[i];
      filteredSPO2[filteredCount] = spo2Results[i];
      filteredCount++;
    }
  }

  // Require >= 3 after filtering
  if (filteredCount < MIN_VALID_HEART_WINDOWS) {
    res.stage = HEART_UNSTABLE_FILTER;
    res.filteredCount = filteredCount;
    return res;
  }

  // Sort final values
  sortIntArray(filteredBPM, filteredCount);
  sortIntArray(filteredSPO2, filteredCount);

  int minBPM = filteredBPM[0];
  int maxBPM = filteredBPM[filteredCount - 1];
  int minSpO2 = filteredSPO2[0];
  int maxSpO2 = filteredSPO2[filteredCount - 1];

  int bpmSpread = maxBPM - minBPM;
  int spo2Spread = maxSpO2 - minSpO2;

  res.filteredCount = filteredCount;
  res.bpmSpread = bpmSpread;
  res.spo2Spread = spo2Spread;

  // Final stability: relaxed limits for an accepted result.
  if (bpmSpread > HEART_ACCEPT_SPREAD_BPM || spo2Spread > SPO2_ACCEPT_SPREAD) {
    res.stage = HEART_UNSTABLE_SPREAD;
    return res;
  }

  res.finalBPM = medianInt(filteredBPM, filteredCount);
  res.finalSPO2 = medianInt(filteredSPO2, filteredCount);
  res.stage = HEART_OK;
  return res;
}

// ---- HEART command ----
void measureHeart() {
  if (!g_heartReady) {
    printJsonStatus(F("heart"), F("sensor_error"));
    return;
  }

  printJsonStatus(F("heart"), F("waiting_for_finger"));

  // Sustained finger detection with an upper saturation limit.
  uint32_t red;
  uint32_t ir;
  uint8_t fingerCount = 0;
  unsigned long fingerWait = millis();
  while (true) {
    if (getHeartSample(red, ir, 250) &&
        ir > FINGER_THRESHOLD && ir <= FINGER_IR_MAX) {
      if (++fingerCount >= HEART_FINGER_CONFIRM_SAMPLES) {
        break;
      }
    } else {
      fingerCount = 0;
    }
    if (millis() - fingerWait > 15000) {
      printJsonStatus(F("heart"), F("no_finger"));
      return;
    }
  }

  // Stabilize finger
  printJsonStatus(F("heart"), F("stabilizing"));
  unsigned long stabilizeTimer = millis();
  while (millis() - stabilizeTimer < 2000) {
    if (getHeartSample(red, ir, 250) && !acceptHeartSample(ir)) {
      return;
    }
  }

  // Retry once when the collected windows are unstable.
  HeartResult res;
  for (uint8_t attempt = 0; attempt < 2; attempt++) {
    res = measureHeartOnce();
    if (res.stage != HEART_UNSTABLE_FILTER &&
        res.stage != HEART_UNSTABLE_SPREAD) {
      break;
    }
  }

  if (res.stage == HEART_TRANSIENT) {
    return;
  }

  if (res.stage == HEART_INSUFFICIENT) {
    JsonWriter json;
    json.begin(F("heart"));
    json.field(F("status"), F("insufficient_signal"));
    json.field(F("valid_windows"), res.validWindows);
    json.end();
    return;
  }

  if (res.stage == HEART_UNSTABLE_FILTER) {
    JsonWriter json;
    json.begin(F("heart"));
    json.field(F("status"), F("unstable"));
    json.field(F("valid_windows"), res.validWindows);
    json.field(F("filtered_windows"), res.filteredCount);
    json.end();
    return;
  }

  if (res.stage == HEART_UNSTABLE_SPREAD) {
    JsonWriter json;
    json.begin(F("heart"));
    json.field(F("status"), F("unstable"));
    json.field(F("valid_windows"), res.validWindows);
    json.field(F("filtered_windows"), res.filteredCount);
    json.field(F("bpm_spread"), res.bpmSpread);
    json.field(F("spo2_spread"), res.spo2Spread);
    json.end();
    return;
  }

  int finalBPM = res.finalBPM;
  int finalSPO2 = res.finalSPO2;

  // Apply heart calibration to BPM only; SpO2 is a percentage and stays raw.
  finalBPM = static_cast<int>(finalBPM * g_heartCalScale + g_heartCalOffset);
  if (finalBPM < MIN_BPM) finalBPM = MIN_BPM;
  if (finalBPM > MAX_BPM) finalBPM = MAX_BPM;

  // Stability label: strict limits
  const char* stability;
  if (res.bpmSpread <= 5 && res.spo2Spread <= 1) {
    stability = "excellent";
  } else if (res.bpmSpread <= 9 && res.spo2Spread <= 2) {
    stability = "good";
  } else {
    stability = "acceptable";
  }

  // BPM range
  const char* bpmRange;
  if (finalBPM < 60) {
    bpmRange = "below_typical_resting";
  } else if (finalBPM <= 100) {
    bpmRange = "typical_resting";
  } else {
    bpmRange = "above_typical_resting";
  }

  // SpO2 range
  const char* spo2Range;
  if (finalSPO2 >= 95) {
    spo2Range = "typical";
  } else if (finalSPO2 >= 90) {
    spo2Range = "below_typical";
  } else {
    spo2Range = "low";
  }

  // Heart success JSON
  JsonWriter json;
  json.begin(F("heart"));
  json.field(F("status"), F("success"));
  json.field(F("bpm"), finalBPM);
  json.field(F("spo2"), finalSPO2);
  json.field(F("valid_windows"), res.validWindows);
  json.field(F("accepted_windows"), res.filteredCount);
  json.field(F("bpm_spread"), res.bpmSpread);
  json.field(F("spo2_spread"), res.spo2Spread);
  json.field(F("stability"), stability);
  json.field(F("bpm_range"), bpmRange);
  json.field(F("spo2_range"), spo2Range);
  json.end();
}
