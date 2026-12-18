#include "commands.h"
#include "json.h"

#include <stdio.h>

// ---- Internal: CAL subcommand handlers ----
static void calShow() {
  calibrationPrint();
}

static void calSetHeight(const char* valueStr) {
  if (!valueStr || *valueStr == '\0') {
    JsonWriter json;
    json.begin(F("calibration"));
    json.field(F("status"), F("error"));
    json.field(F("message"), F("missing value"));
    json.end();
    return;
  }
  float val = atof(valueStr);
  if (val < 0.0f || val > 500.0f) {
    JsonWriter json;
    json.begin(F("calibration"));
    json.field(F("status"), F("error"));
    json.field(F("message"), F("value out of range"));
    json.end();
    return;
  }
  g_sensorToFloorCm = val;
  JsonWriter json;
  json.begin(F("calibration"));
  json.field(F("status"), F("set"));
  json.field(F("sensor_to_floor_cm"), g_sensorToFloorCm, 2);
  json.end();
}

static void calSetTempScale(const char* valueStr) {
  if (!valueStr || *valueStr == '\0') {
    JsonWriter json;
    json.begin(F("calibration"));
    json.field(F("status"), F("error"));
    json.field(F("message"), F("missing value"));
    json.end();
    return;
  }
  float val = atof(valueStr);
  if (val < 0.1f || val > 10.0f) {
    JsonWriter json;
    json.begin(F("calibration"));
    json.field(F("status"), F("error"));
    json.field(F("message"), F("value out of range"));
    json.end();
    return;
  }
  g_tempCalScale = val;
  JsonWriter json;
  json.begin(F("calibration"));
  json.field(F("status"), F("set"));
  json.field(F("temp_cal_scale"), g_tempCalScale, 3);
  json.end();
}

static void calSetTempOffset(const char* valueStr) {
  if (!valueStr || *valueStr == '\0') {
    JsonWriter json;
    json.begin(F("calibration"));
    json.field(F("status"), F("error"));
    json.field(F("message"), F("missing value"));
    json.end();
    return;
  }
  float val = atof(valueStr);
  if (val < -50.0f || val > 50.0f) {
    JsonWriter json;
    json.begin(F("calibration"));
    json.field(F("status"), F("error"));
    json.field(F("message"), F("value out of range"));
    json.end();
    return;
  }
  g_tempCalOffset = val;
  JsonWriter json;
  json.begin(F("calibration"));
  json.field(F("status"), F("set"));
  json.field(F("temp_cal_offset"), g_tempCalOffset, 2);
  json.end();
}

static void calSetWeightScale(const char* valueStr) {
  if (!valueStr || *valueStr == '\0') {
    JsonWriter json;
    json.begin(F("calibration"));
    json.field(F("status"), F("error"));
    json.field(F("message"), F("missing value"));
    json.end();
    return;
  }
  float val = atof(valueStr);
  if (val <= 0.0f || val > 100000.0f) {
    JsonWriter json;
    json.begin(F("calibration"));
    json.field(F("status"), F("error"));
    json.field(F("message"), F("value out of range"));
    json.end();
    return;
  }
  g_weightScaleFactor = val;
  weightSensor.set_scale(g_weightScaleFactor);
  JsonWriter json;
  json.begin(F("calibration"));
  json.field(F("status"), F("set"));
  json.field(F("weight_scale_factor"), g_weightScaleFactor, 4);
  json.end();
}

static void calSetWeightOffset(const char* valueStr) {
  if (!valueStr || *valueStr == '\0') {
    JsonWriter json;
    json.begin(F("calibration"));
    json.field(F("status"), F("error"));
    json.field(F("message"), F("missing value"));
    json.end();
    return;
  }
  float val = atof(valueStr);
  if (val < -1000000.0f || val > 1000000.0f) {
    JsonWriter json;
    json.begin(F("calibration"));
    json.field(F("status"), F("error"));
    json.field(F("message"), F("value out of range"));
    json.end();
    return;
  }
  g_weightOffset = val;
  weightSensor.set_offset(static_cast<long>(g_weightOffset));
  JsonWriter json;
  json.begin(F("calibration"));
  json.field(F("status"), F("set"));
  json.field(F("weight_offset"), g_weightOffset, 2);
  json.end();
}

static void calSetHeartScale(const char* valueStr) {
  if (!valueStr || *valueStr == '\0') {
    JsonWriter json;
    json.begin(F("calibration"));
    json.field(F("status"), F("error"));
    json.field(F("message"), F("missing value"));
    json.end();
    return;
  }
  float val = atof(valueStr);
  if (val < 0.1f || val > 10.0f) {
    JsonWriter json;
    json.begin(F("calibration"));
    json.field(F("status"), F("error"));
    json.field(F("message"), F("value out of range"));
    json.end();
    return;
  }
  g_heartCalScale = val;
  JsonWriter json;
  json.begin(F("calibration"));
  json.field(F("status"), F("set"));
  json.field(F("heart_cal_scale"), g_heartCalScale, 3);
  json.end();
}

static void calSetHeartOffset(const char* valueStr) {
  if (!valueStr || *valueStr == '\0') {
    JsonWriter json;
    json.begin(F("calibration"));
    json.field(F("status"), F("error"));
    json.field(F("message"), F("missing value"));
    json.end();
    return;
  }
  float val = atof(valueStr);
  if (val < -50.0f || val > 50.0f) {
    JsonWriter json;
    json.begin(F("calibration"));
    json.field(F("status"), F("error"));
    json.field(F("message"), F("value out of range"));
    json.end();
    return;
  }
  g_heartCalOffset = val;
  JsonWriter json;
  json.begin(F("calibration"));
  json.field(F("status"), F("set"));
  json.field(F("heart_cal_offset"), g_heartCalOffset, 1);
  json.end();
}

static void calSave() {
  if (calibrationSave()) {
    printJsonStatus(F("calibration"), F("saved"));
  } else {
    JsonWriter json;
    json.begin(F("calibration"));
    json.field(F("status"), F("error"));
    json.field(F("message"), F("save failed"));
    json.end();
  }
}

// Keep the weight sensor in RAM in step with the calibration values.
static void applyWeightCalibration() {
  weightSensor.set_scale(g_weightScaleFactor);
  weightSensor.set_offset(static_cast<long>(g_weightOffset));
}

static void calLoad() {
  calibrationInit();
  applyWeightCalibration();
}

static void calReset() {
  calibrationReset();
  applyWeightCalibration();
  printJsonStatus(F("calibration"), F("reset"));
}

// ---- Internal: parse CAL subcommand ----
// `rest` points to everything after "CAL " (already uppercased by serial layer)
static void handleCalCommand(const char* rest) {
  if (!rest || *rest == '\0') {
    JsonWriter json;
    json.begin(F("calibration"));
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

  if (strcmp(sub, "SHOW") == 0 || strcmp(sub, "GET") == 0) {
    calShow();
  } else if (strcmp(sub, "SAVE") == 0) {
    calSave();
  } else if (strcmp(sub, "LOAD") == 0) {
    calLoad();
  } else if (strcmp(sub, "RESET") == 0) {
    calReset();
  } else if (strcmp(sub, "SET") == 0) {
    // Expect: SET HEIGHT <value>  or  SET TEMP SCALE <value>  or  SET TEMP OFFSET <value>
    static char target[16];
    i = 0;
    while (*rest && *rest != ' ' && i < 15) {
      target[i++] = static_cast<char>(*rest++);
    }
    target[i] = '\0';
    while (*rest == ' ') {
      rest++;
    }

    if (strcmp(target, "HEIGHT") == 0) {
      calSetHeight(rest);
    } else if (strcmp(target, "TEMP") == 0) {
      static char kind[16];
      i = 0;
      while (*rest && *rest != ' ' && i < 15) {
        kind[i++] = static_cast<char>(*rest++);
      }
      kind[i] = '\0';
      while (*rest == ' ') {
        rest++;
      }
      if (strcmp(kind, "SCALE") == 0) {
        calSetTempScale(rest);
      } else if (strcmp(kind, "OFFSET") == 0) {
        calSetTempOffset(rest);
      } else {
        JsonWriter json;
        json.begin(F("calibration"));
        json.field(F("status"), F("error"));
        json.field(F("message"), F("unknown temp param"));
        json.end();
      }
    } else if (strcmp(target, "WEIGHT") == 0) {
      static char kind[16];
      i = 0;
      while (*rest && *rest != ' ' && i < 15) {
        kind[i++] = static_cast<char>(*rest++);
      }
      kind[i] = '\0';
      while (*rest == ' ') {
        rest++;
      }
      if (strcmp(kind, "SCALE") == 0) {
        calSetWeightScale(rest);
      } else if (strcmp(kind, "OFFSET") == 0) {
        calSetWeightOffset(rest);
      } else {
        JsonWriter json;
        json.begin(F("calibration"));
        json.field(F("status"), F("error"));
        json.field(F("message"), F("unknown weight param"));
        json.end();
      }
    } else if (strcmp(target, "HEART") == 0) {
      static char kind[16];
      i = 0;
      while (*rest && *rest != ' ' && i < 15) {
        kind[i++] = static_cast<char>(*rest++);
      }
      kind[i] = '\0';
      while (*rest == ' ') {
        rest++;
      }
      if (strcmp(kind, "SCALE") == 0) {
        calSetHeartScale(rest);
      } else if (strcmp(kind, "OFFSET") == 0) {
        calSetHeartOffset(rest);
      } else {
        JsonWriter json;
        json.begin(F("calibration"));
        json.field(F("status"), F("error"));
        json.field(F("message"), F("unknown heart param"));
        json.end();
      }
    } else {
      JsonWriter json;
      json.begin(F("calibration"));
      json.field(F("status"), F("error"));
      json.field(F("message"), F("unknown set target"));
      json.end();
    }
  } else {
    static char msgBuf[40];
    snprintf(msgBuf, sizeof(msgBuf), "unknown subcommand: '%s'", sub);
    JsonWriter json;
    json.begin(F("calibration"));
    json.field(F("status"), F("error"));
    json.field(F("message"), msgBuf);
    json.end();
  }
}

// ---- Command dispatch ----
void dispatchCommand(const char* cmd) {
  if (strcmp(cmd, "STATUS") == 0) {
    printSensorStatus();
  } else if (strcmp(cmd, "HEIGHT") == 0) {
    measureHeight();
  } else if (strcmp(cmd, "TEMP") == 0) {
    measureTemperature();
  } else if (strcmp(cmd, "HEART") == 0) {
    measureHeart();
  } else if (strcmp(cmd, "WEIGHT") == 0) {
    measureWeight();
  } else if (strcmp(cmd, "TARE") == 0) {
    tareScale();
  } else if (strcmp(cmd, "TEST") == 0) {
    JsonWriter json;
    json.begin(F("test"));
    json.field(F("status"), F("error"));
    json.field(F("message"), F("missing subcommand"));
    json.end();
  } else if (strncmp(cmd, "TEST ", 5) == 0) {
    handleTestCommand(cmd + 5);
  } else if (strcmp(cmd, "CAL") == 0) {
    JsonWriter json;
    json.begin(F("calibration"));
    json.field(F("status"), F("error"));
    json.field(F("message"), F("missing subcommand"));
    json.end();
  } else if (strncmp(cmd, "CAL ", 4) == 0) {
    handleCalCommand(cmd + 4);
  } else if (strcmp(cmd, "RESCAN") == 0) {
    bool changed = rescanSensors();
    JsonWriter json;
    json.begin(F("rescan"));
    json.field(F("status"), F("success"));
    json.field(F("changed"), changed);
    json.end();
  } else {
    JsonWriter json;
    json.begin(F("error"));
    json.field(F("status"), F("unknown_command"));
    json.end();
  }
}
