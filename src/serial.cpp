#include "serial.h"
#include "json.h"

// ---- Shared command buffer (actual storage) ----
char g_cmdBuf[kCmdBufferSize + 1];
size_t g_cmdLen = 0;

// True while the rest of an over-long line is being thrown away.
static bool g_lineOverflow = false;

// ---- Internal helpers ----
static void toUpperInPlace(char* buf) {
  for (char* p = buf; *p; ++p) {
    if (*p >= 'a' && *p <= 'z') {
      *p = static_cast<char>(*p - 'a' + 'A');
    }
  }
}

// ---- Serial input processing ----
void processSerial() {
  while (Serial.available() > 0) {
    char c = static_cast<char>(Serial.read());

    // Newline terminates a command
    if (c == '\n' || c == '\r') {
      if (g_lineOverflow) {
        // The error was reported when the buffer filled up; drop the line.
        g_lineOverflow = false;
        g_cmdLen = 0;
        continue;
      }
      if (g_cmdLen > 0) {
        g_cmdBuf[g_cmdLen] = '\0';
        toUpperInPlace(g_cmdBuf);

        // Ignore blank lines
        if (g_cmdBuf[0] != '\0') {
          dispatchCommand(g_cmdBuf);
        }
        g_cmdLen = 0;
      }
      continue;
    }

    // Ignore other control characters
    if (c < 0x20) {
      continue;
    }

    // Drop the rest of a line that is already too long
    if (g_lineOverflow) {
      continue;
    }

    if (g_cmdLen < kCmdBufferSize) {
      g_cmdBuf[g_cmdLen++] = c;
    } else {
      // Buffer full: drop the line and report once, in JSON
      g_lineOverflow = true;
      g_cmdLen = 0;
      JsonWriter json;
      json.begin(F("error"));
      json.field(F("status"), F("command_too_long"));
      json.end();
    }
  }
}
