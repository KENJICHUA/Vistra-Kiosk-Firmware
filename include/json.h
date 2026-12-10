#ifndef VISTRA_JSON_H
#define VISTRA_JSON_H

#include <Arduino.h>

// ---- Minimal JSON object writer ----
// Writes one line: {"type":"<type>","key":value,...}
// Strings go out as they are, with no escaping. Every value used in this
// project is a fixed keyword, so quotes and backslashes never occur.
class JsonWriter {
 public:
  void begin(const __FlashStringHelper* type) {
    Serial.print(F("{\"type\":\""));
    Serial.print(type);
    Serial.print('"');
    first_ = false;
  }

  void field(const __FlashStringHelper* key, const char* value) {
    keyName(key);
    Serial.print('"');
    Serial.print(value);
    Serial.print('"');
  }

  void field(const __FlashStringHelper* key, const __FlashStringHelper* value) {
    keyName(key);
    Serial.print('"');
    Serial.print(value);
    Serial.print('"');
  }

  void field(const __FlashStringHelper* key, bool value) {
    keyName(key);
    Serial.print(value ? F("true") : F("false"));
  }

  void field(const __FlashStringHelper* key, int value) {
    keyName(key);
    Serial.print(value);
  }

  void field(const __FlashStringHelper* key, float value, uint8_t decimals = 2) {
    keyName(key);
    Serial.print(value, decimals);
  }

  void end() {
    Serial.println(F("}"));
  }

 private:
  void keyName(const __FlashStringHelper* key) {
    if (!first_) {
      Serial.print(',');
    }
    first_ = false;
    Serial.print('"');
    Serial.print(key);
    Serial.print(F("\":"));
  }

  bool first_ = true;
};

// ---- Short reply helper ----
// Print {"type":<type>,"status":<status>} as one line.
inline void printJsonStatus(const __FlashStringHelper* type,
                            const __FlashStringHelper* status) {
  JsonWriter json;
  json.begin(type);
  json.field(F("status"), status);
  json.end();
}

#endif // VISTRA_JSON_H
