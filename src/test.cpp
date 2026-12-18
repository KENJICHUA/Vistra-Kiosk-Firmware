#include "test.h"
#include "sensors.h"
#include "calibration.h"
#include "weight.h"
#include "json.h"

// ---- JSON printing helpers ----

void printTestResult(const char* sensor, const TestResult& r) {
  const __FlashStringHelper* status = F("skip");
  switch (r.status) {
    case TEST_PASS: status = F("pass"); break;
    case TEST_FAIL: status = F("fail"); break;
    case TEST_SKIP: break;
  }

  JsonWriter json;
  json.begin(F("test"));
  json.field(F("sensor"), sensor);
  json.field(F("status"), status);

  if (r.status == TEST_SKIP && r.value == -1.0f) {
    json.field(F("value"), -1);
  } else if (r.status == TEST_FAIL && r.value == -999.0f) {
    json.field(F("value"), -999);
  } else {
    json.field(F("value"), r.value, 2);
  }

  json.field(F("message"), r.message);
  json.end();
}

void printTestSummary(uint8_t passed, uint8_t failed, uint8_t skipped) {
  const __FlashStringHelper* status = F("pass");
  if (failed > 0) {
    status = F("fail");
  } else if (skipped > 0) {
    status = F("partial");
  }

  static char msgBuf[40];
  snprintf(msgBuf, sizeof(msgBuf), "%u passed, %u failed, %u skipped",
           (unsigned)passed, (unsigned)failed, (unsigned)skipped);

  JsonWriter json;
  json.begin(F("test"));
  json.field(F("sensor"), F("all"));
  json.field(F("status"), status);
  json.field(F("value"), (int)passed);
  json.field(F("message"), msgBuf);
  json.end();
}

// ---- JSON printing helpers ----

TestResult testTof() {
  if (!g_tofReady) {
    return {TEST_SKIP, -1.0f, "tof sensor not ready"};
  }

  float distance = readDistanceCM();  // bounded 1000ms internally

  if (!isValidTofDistance(distance)) {
    return {TEST_FAIL, distance, "tof read failed or out of range"};
  }

  char distBuf[16];
  dtostrf(distance, 0, 1, distBuf);
  static char msgBuf[64];
  snprintf(msgBuf, sizeof(msgBuf), "tof distance %s cm", distBuf);
  return {TEST_PASS, distance, msgBuf};
}

TestResult testTemp() {
  if (!g_mlxReady) {
    return {TEST_SKIP, -999.0f, "temp sensor not ready"};
  }

  float ambient = readMLXTemperature(MLX_AMBIENT_REG);
  float objectTemp = readMLXTemperature(MLX_OBJECT_REG);

  if (ambient == -999.0f || objectTemp == -999.0f) {
    return {TEST_FAIL, -999.0f, "temp read failed"};
  }

  if (!isValidTempReading(ambient, objectTemp)) {
    return {TEST_FAIL, objectTemp, "temp out of valid range"};
  }

  char ambientBuf[16];
  char objectBuf[16];
  dtostrf(ambient, 0, 1, ambientBuf);
  dtostrf(objectTemp, 0, 1, objectBuf);
  static char msgBuf[64];
  snprintf(msgBuf, sizeof(msgBuf), "temp ambient %s C object %s C", ambientBuf, objectBuf);
  return {TEST_PASS, objectTemp, msgBuf};
}

TestResult testHeart() {
  if (!g_heartReady) {
    return {TEST_SKIP, 0.0f, "heart sensor not ready"};
  }

  // Bounded finger detection: max TEST_HEART_TIMEOUT_MS
  unsigned long start = millis();
  uint32_t ir = 0;

  while (millis() - start < TEST_HEART_TIMEOUT_MS) {
    max30102.check();
    if (max30102.available()) {
      ir = max30102.getFIFOIR();
      max30102.nextSample();
    }
    if (ir > FINGER_THRESHOLD) {
      break;
    }
    delay(10);
  }

  if (ir <= FINGER_THRESHOLD) {
    return {TEST_SKIP, (float)ir, "heart no finger within 5000ms"};
  }

  static char msgBuf[48];
  snprintf(msgBuf, sizeof(msgBuf), "heart finger detected IR=%lu", (unsigned long)ir);
  return {TEST_PASS, (float)ir, msgBuf};
}

TestResult testWeight() {
  if (!g_weightReady) {
    return {TEST_SKIP, -999.0f, "weight sensor not ready"};
  }

  long raw = 0;
  if (!readRawWeight(raw, TEST_WEIGHT_TIMEOUT_MS)) {
    return {TEST_FAIL, -999.0f, "weight sensor not connected"};
  }

  float weightKg = readWeightKg(WEIGHT_SAMPLES);

  if (!isValidWeightKg(weightKg)) {
    return {TEST_FAIL, (float)raw, "weight out of range"};
  }

  char weightBuf[16];
  dtostrf(weightKg, 0, 2, weightBuf);
  static char msgBuf[48];
  snprintf(msgBuf, sizeof(msgBuf), "weight %s kg raw %ld", weightBuf, raw);
  return {TEST_PASS, weightKg, msgBuf};
}

TestResult testCal() {
  if (!calibrationIsValid()) {
    return {TEST_FAIL, 0.0f, "cal EEPROM calibration invalid"};
  }

  // The AVR vfprintf does not format floats, so convert them with dtostrf.
  static char msgBuf[96];
  char floorBuf[16];
  char tempBuf[16];
  char weightBuf[16];
  dtostrf(g_sensorToFloorCm, 0, 2, floorBuf);
  dtostrf(g_tempCalScale, 0, 3, tempBuf);
  dtostrf(g_weightScaleFactor, 0, 4, weightBuf);
  snprintf(msgBuf, sizeof(msgBuf),
           "cal EEPROM valid v%u floor=%s temp_scale=%s weight_scale=%s",
           (unsigned)kCalVersion, floorBuf, tempBuf, weightBuf);
  return {TEST_PASS, (float)kCalVersion, msgBuf};
}

// ---- Command dispatcher ----

void handleTestCommand(const char* rest) {
  if (!rest || *rest == '\0') {
    JsonWriter json;
    json.begin(F("test"));
    json.field(F("status"), F("error"));
    json.field(F("message"), F("missing subcommand"));
    json.end();
    return;
  }

  // Skip leading spaces
  while (*rest == ' ') {
    rest++;
  }

  // Extract subcommand (first word)
  static char sub[16];
  int i = 0;
  while (*rest && *rest != ' ' && i < 15) {
    sub[i++] = static_cast<char>(*rest++);
  }
  sub[i] = '\0';

  // Skip to arguments
  while (*rest == ' ') {
    rest++;
  }

  if (strcmp(sub, "ALL") == 0) {
    // Run all five tests sequentially, print each result, then summary
    uint8_t passed = 0, failed = 0, skipped = 0;

    TestResult r = testTof();
    printTestResult("tof", r);
    if (r.status == TEST_PASS) passed++;
    else if (r.status == TEST_FAIL) failed++;
    else skipped++;

    r = testTemp();
    printTestResult("temp", r);
    if (r.status == TEST_PASS) passed++;
    else if (r.status == TEST_FAIL) failed++;
    else skipped++;

    r = testHeart();
    printTestResult("heart", r);
    if (r.status == TEST_PASS) passed++;
    else if (r.status == TEST_FAIL) failed++;
    else skipped++;

    r = testWeight();
    printTestResult("weight", r);
    if (r.status == TEST_PASS) passed++;
    else if (r.status == TEST_FAIL) failed++;
    else skipped++;

    r = testCal();
    printTestResult("cal", r);
    if (r.status == TEST_PASS) passed++;
    else if (r.status == TEST_FAIL) failed++;
    else skipped++;

    printTestSummary(passed, failed, skipped);

  } else if (strcmp(sub, "TOF") == 0) {
    printTestResult("tof", testTof());
  } else if (strcmp(sub, "TEMP") == 0) {
    printTestResult("temp", testTemp());
  } else if (strcmp(sub, "HEART") == 0) {
    printTestResult("heart", testHeart());
  } else if (strcmp(sub, "WEIGHT") == 0) {
    printTestResult("weight", testWeight());
  } else if (strcmp(sub, "CAL") == 0) {
    printTestResult("cal", testCal());
  } else {
    static char msgBuf[40];
    snprintf(msgBuf, sizeof(msgBuf), "unknown subcommand: '%s'", sub);
    JsonWriter json;
    json.begin(F("test"));
    json.field(F("status"), F("error"));
    json.field(F("message"), msgBuf);
    json.end();
  }
}
