#include "calibration.h"
#include "json.h"

// ---- Runtime calibration values (actual storage) ----
float g_sensorToFloorCm  = DEFAULT_SENSOR_TO_FLOOR_CM;
float g_tempCalScale     = DEFAULT_TEMP_CAL_SCALE;
float g_tempCalOffset    = DEFAULT_TEMP_CAL_OFFSET;
float g_weightScaleFactor = DEFAULT_WEIGHT_SCALE_FACTOR;
float g_weightOffset     = DEFAULT_WEIGHT_OFFSET;
float g_heartCalScale     = DEFAULT_HEART_CAL_SCALE;
float g_heartCalOffset    = DEFAULT_HEART_CAL_OFFSET;

// ---- Checksum: sum of all bytes except the checksum field itself ----
// (defined as static inline in calibration.h for testability)

bool calibrationIsValid() {
  CalibrationRecord rec;
  EEPROM.get(kEepromAddr, rec);
  if (rec.magic != kCalMagic || rec.version != kCalVersion) {
    return false;
  }
  return rec.checksum == computeChecksum(rec);
}

void calibrationInit() {
  if (calibrationIsValid()) {
    CalibrationRecord rec;
    EEPROM.get(kEepromAddr, rec);
    g_sensorToFloorCm  = rec.sensorToFloorCm;
    g_tempCalScale     = rec.tempCalScale;
    g_tempCalOffset    = rec.tempCalOffset;
    g_weightScaleFactor = rec.weightScaleFactor;
    g_weightOffset     = rec.weightOffset;
    g_heartCalScale     = rec.heartCalScale;
    g_heartCalOffset    = rec.heartCalOffset;
    JsonWriter json;
    json.begin(F("calibration"));
    json.field(F("status"), F("loaded"));
    json.end();
  } else {
    calibrationReset();
    JsonWriter json;
    json.begin(F("calibration"));
    json.field(F("status"), F("defaults"));
    json.end();
  }
}

bool calibrationSave() {
  // Zero-init so the padding bytes are part of the checksum in a fixed state.
  CalibrationRecord rec = {};
  rec.magic          = kCalMagic;
  rec.version        = kCalVersion;
  rec.sensorToFloorCm = g_sensorToFloorCm;
  rec.tempCalScale    = g_tempCalScale;
  rec.tempCalOffset   = g_tempCalOffset;
  rec.weightScaleFactor = g_weightScaleFactor;
  rec.weightOffset    = g_weightOffset;
  rec.heartCalScale   = g_heartCalScale;
  rec.heartCalOffset  = g_heartCalOffset;
  rec.checksum        = computeChecksum(rec);
  EEPROM.put(kEepromAddr, rec);

  // Read back: report success only when the stored record is valid.
  return calibrationIsValid();
}

void calibrationReset() {
  g_sensorToFloorCm  = DEFAULT_SENSOR_TO_FLOOR_CM;
  g_tempCalScale     = DEFAULT_TEMP_CAL_SCALE;
  g_tempCalOffset    = DEFAULT_TEMP_CAL_OFFSET;
  g_weightScaleFactor = DEFAULT_WEIGHT_SCALE_FACTOR;
  g_weightOffset     = DEFAULT_WEIGHT_OFFSET;
  g_heartCalScale     = DEFAULT_HEART_CAL_SCALE;
  g_heartCalOffset    = DEFAULT_HEART_CAL_OFFSET;
}

void calibrationPrint() {
  JsonWriter json;
  json.begin(F("calibration"));
  json.field(F("sensor_to_floor_cm"), g_sensorToFloorCm, 2);
  json.field(F("temp_cal_scale"), g_tempCalScale, 3);
  json.field(F("temp_cal_offset"), g_tempCalOffset, 2);
  json.field(F("weight_scale_factor"), g_weightScaleFactor, 4);
  json.field(F("weight_offset"), g_weightOffset, 2);
  json.field(F("heart_cal_scale"), g_heartCalScale, 3);
  json.field(F("heart_cal_offset"), g_heartCalOffset, 2);
  json.field(F("eeprom_valid"), calibrationIsValid());
  json.end();
}
