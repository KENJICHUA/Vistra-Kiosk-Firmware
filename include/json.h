#ifndef VISTRA_JSON_H
#define VISTRA_JSON_H

#include <Arduino.h>

// ---- Minimal JSON object writer ----
// Writes one line: {"type":"<type>","key":value,...}
// String values are escaped. Keys and types are constants, but they go through
// the same escape path so the writer cannot produce broken JSON.
class JsonWriter {
 public:
  void begin(const __FlashStringHelper* type) {
    Serial.print(F("{\"type\":\""));
    writeFlashString(type);
    Serial.print('"');
    first_ = false;
  }

  void field(const __FlashStringHelper* key, const char* value) {
    keyName(key);
    Serial.print('"');
    for (const char* p = value; *p; ++p) {
      writeChar(*p);
    }
    Serial.print('"');
  }

  void field(const __FlashStringHelper* key, const __FlashStringHelper* value) {
    keyName(key);
    Serial.print('"');
    writeFlashString(value);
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

  void field(const __FlashStringHelper* key, long value) {
    keyName(key);
    Serial.print(value);
  }

  void field(const __FlashStringHelper* key, float value, uint8_t decimals) {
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
    writeFlashString(key);
    Serial.print(F("\":"));
  }

  static void writeFlashString(const __FlashStringHelper* s) {
    const char* p = reinterpret_cast<const char*>(s);
    char c;
    while ((c = static_cast<char>(pgm_read_byte(p++))) != '\0') {
      writeChar(c);
    }
  }

  static void writeChar(char c) {
    if (c == '"' || c == '\\') {
      Serial.print('\\');
      Serial.print(c);
    } else if (static_cast<uint8_t>(c) < 0x20) {
      uint8_t v = static_cast<uint8_t>(c);
      Serial.print(F("\\u00"));
      Serial.print(hexDigit(static_cast<uint8_t>(v >> 4)));
      Serial.print(hexDigit(static_cast<uint8_t>(v & 0x0F)));
    } else {
      Serial.print(c);
    }
  }

  static char hexDigit(uint8_t v) {
    return static_cast<char>(v < 10 ? '0' + v : 'a' + v - 10);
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
