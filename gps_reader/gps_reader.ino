#include <Arduino.h>
#include <TinyGPSPlus.h>
#include <stdlib.h>
#include <string.h>

constexpr int GPS_RX_PIN = 16;
constexpr uint32_t GPS_BAUD = 9600;
constexpr uint32_t USB_BAUD = 115200;
constexpr uint32_t TIMEOUT_MS = 5000;
constexpr uint32_t STATUS_INTERVAL_MS = 5000;

HardwareSerial gpsSerial(2);
TinyGPSPlus gps;
TinyGPSCustom gpsInView(gps, "GPGSV", 3);
TinyGPSCustom glonassInView(gps, "GLGSV", 3);
TinyGPSCustom galileoInView(gps, "GAGSV", 3);
TinyGPSCustom beidouInView(gps, "GBGSV", 3);
TinyGPSCustom *const inViewTerms[] = {&gpsInView, &glonassInView,
                                      &galileoInView, &beidouInView};

uint32_t startedAt = 0;
uint32_t lastByteAt = 0;
uint32_t lastSentenceAt = 0;
uint32_t lastStatusAt = 0;
uint32_t navSentences = 0;
uint32_t unsupportedNavSentences = 0;
bool receivedData = false;
bool receivedSentence = false;
const char *previousStatus = nullptr;
char sentenceId[6] = "";
uint8_t sentenceIdLength = 0;
bool capturingSentenceId = false;

const char *currentStatus(uint32_t now) {
  if (!gpsSerial) {
    return "uart_error";
  }
  if (!receivedData) {
    return now - startedAt >= TIMEOUT_MS ? "no_data" : "waiting";
  }
  if (now - lastByteAt >= TIMEOUT_MS) {
    return "no_data";
  }
  if (!receivedSentence) {
    return now - startedAt >= TIMEOUT_MS ? "invalid_data" : "waiting";
  }
  if (now - lastSentenceAt >= TIMEOUT_MS) {
    return "invalid_data";
  }
  if (!gps.location.isValid()) {
    return "no_fix";
  }
  return gps.location.age() >= TIMEOUT_MS ? "stale" : "fix";
}

void formatCount(char *buffer, size_t size, bool known, unsigned long value) {
  if (known) {
    snprintf(buffer, size, "%lu", value);
  } else {
    snprintf(buffer, size, "null");
  }
}

void trackSentenceId(char value) {
  if (value == '$') {
    capturingSentenceId = true;
    sentenceIdLength = 0;
    sentenceId[0] = '\0';
  } else if (capturingSentenceId) {
    if (value == ',' || sentenceIdLength == sizeof(sentenceId) - 1) {
      capturingSentenceId = false;
    } else {
      sentenceId[sentenceIdLength++] = value;
      sentenceId[sentenceIdLength] = '\0';
    }
  }
}

void countNavSentence() {
  if (strlen(sentenceId) != 5 || (strcmp(sentenceId + 2, "RMC") != 0 &&
                                  strcmp(sentenceId + 2, "GGA") != 0)) {
    return;
  }
  // TinyGPSPlus 1.0.3 parses positions only from GP/GN RMC and GGA.
  if (strncmp(sentenceId, "GP", 2) == 0 || strncmp(sentenceId, "GN", 2) == 0) {
    ++navSentences;
  } else {
    ++unsupportedNavSentences;
  }
}

void reportStatus(uint32_t now) {
  const char *status = currentStatus(now);
  if (previousStatus == nullptr || strcmp(previousStatus, status) != 0 ||
      now - lastStatusAt >= STATUS_INTERVAL_MS) {
    unsigned long inView = 0;
    bool inViewKnown = false;
    for (TinyGPSCustom *term : inViewTerms) {
      if (term->isValid() && term->age() < TIMEOUT_MS) {
        inView += strtoul(term->value(), nullptr, 10);
        inViewKnown = true;
      }
    }
    char used[12];
    char visible[12];
    formatCount(used, sizeof(used),
                gps.satellites.isValid() && gps.satellites.age() < TIMEOUT_MS,
                gps.satellites.value());
    formatCount(visible, sizeof(visible), inViewKnown, inView);
    Serial.printf(
        "{\"type\":\"status\",\"status\":\"%s\",\"uptime_ms\":%lu,"
        "\"bytes\":%lu,\"passed_checksums\":%lu,\"failed_checksums\":%lu,"
        "\"nav_sentences\":%lu,\"unsupported_nav_sentences\":%lu,"
        "\"satellites_used\":%s,\"satellites_in_view\":%s}\n",
        status, static_cast<unsigned long>(now),
        static_cast<unsigned long>(gps.charsProcessed()),
        static_cast<unsigned long>(gps.passedChecksum()),
        static_cast<unsigned long>(gps.failedChecksum()),
        static_cast<unsigned long>(navSentences),
        static_cast<unsigned long>(unsupportedNavSentences), used, visible);
    previousStatus = status;
    lastStatusAt = now;
  }
}

void setup() {
  Serial.begin(USB_BAUD);
  // An explicit RX with TX=-1 leaves UART2 transmit unconnected.
  gpsSerial.begin(GPS_BAUD, SERIAL_8N1, GPS_RX_PIN, -1);
  startedAt = millis();
  reportStatus(startedAt);
}

void loop() {
  while (gpsSerial.available() > 0) {
    const int value = gpsSerial.read();
    if (value < 0) {
      break;
    }
    lastByteAt = millis();
    receivedData = true;
    trackSentenceId(static_cast<char>(value));
    if (gps.encode(static_cast<char>(value))) {
      lastSentenceAt = millis();
      receivedSentence = true;
      countNavSentence();
      // TinyGPSPlus commits locations only from checksum-valid, fix-bearing NMEA.
      if (gps.location.isUpdated() && gps.location.isValid() &&
          gps.location.age() < TIMEOUT_MS) {
        const uint32_t age = gps.location.age();
        const double latitude = gps.location.lat();
        const double longitude = gps.location.lng();
        Serial.printf(
            "{\"type\":\"fix\",\"uptime_ms\":%lu,\"latitude\":%.6f,"
            "\"longitude\":%.6f,\"age_ms\":%lu}\n",
            static_cast<unsigned long>(millis()), latitude, longitude,
            static_cast<unsigned long>(age));
      }
    }
  }
  reportStatus(millis());
  yield();
}
