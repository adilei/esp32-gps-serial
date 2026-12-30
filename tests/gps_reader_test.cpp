#include <cassert>
#include <iostream>

#include "../gps_reader/gps_reader.ino"

void expectStatus(const char *expected) {
  assert(std::string(currentStatus(testNow)) == expected);
}

void feed(const std::string &bytes) {
  gpsSerial.input.insert(gpsSerial.input.end(), bytes.begin(), bytes.end());
  loop();
}

std::string sentence(const std::string &body) {
  unsigned char checksum = 0;
  for (const char value : body) {
    checksum ^= value;
  }
  char suffix[8];
  snprintf(suffix, sizeof(suffix), "*%02X\r\n", checksum);
  return "$" + body + suffix;
}

size_t fixCount() {
  size_t count = 0;
  size_t position = 0;
  while ((position = Serial.output.find("\"type\":\"fix\"", position)) !=
         std::string::npos) {
    ++count;
    ++position;
  }
  return count;
}

int main() {
  // Generated test positions only; no receiver captures.
  const std::string noFix = sentence("GNRMC,120000.00,V,,,,,,,010100,,,N");
  const std::string zeroFix =
      sentence("GNRMC,120001.00,A,0000.0000,N,00000.0000,E,0,0,010100,,,A");
  const std::string ggaFix =
      sentence("GPGGA,120002.00,0100.0000,S,00200.0000,W,1,08,1.0,0,M,0,M,,");

  setup();
  expectStatus("waiting");
  assert(Serial.output.find("\"status\":\"waiting\"") != std::string::npos);
  testNow = TIMEOUT_MS;
  loop();
  expectStatus("no_data");
  feed("not NMEA\r\n");
  expectStatus("invalid_data");
  feed(noFix);
  expectStatus("no_fix");
  assert(fixCount() == 0);

  std::string corrupt = zeroFix;
  corrupt[corrupt.size() - 4] = corrupt[corrupt.size() - 4] == '0' ? '1' : '0';
  feed(corrupt);
  expectStatus("no_fix");
  assert(gps.failedChecksum() > 0);
  assert(fixCount() == 0);

  testNow += 100;
  feed(zeroFix);
  expectStatus("fix");
  assert(fixCount() == 1);
  assert(Serial.output.find("\"latitude\":0.000000,\"longitude\":0.000000,"
                            "\"age_ms\":0}") != std::string::npos);
  loop();
  feed(noFix);
  assert(fixCount() == 1);
  testNow += TIMEOUT_MS;
  feed(noFix);
  expectStatus("stale");
  assert(fixCount() == 1);
  testNow += TIMEOUT_MS;
  loop();
  expectStatus("no_data");
  feed("noise\r\n");
  expectStatus("invalid_data");
  feed(ggaFix);
  expectStatus("fix");
  assert(fixCount() == 2);
  assert(Serial.output.find("\"latitude\":-1.000000,\"longitude\":-2.000000") !=
         std::string::npos);

  testNow = UINT32_MAX - 100;
  feed(zeroFix);
  const size_t outputSize = Serial.output.size();
  testNow += 200;
  loop();
  expectStatus("fix");
  assert(Serial.output.size() == outputSize);
  testNow += TIMEOUT_MS - 200;
  feed(noFix);
  expectStatus("stale");
  assert(fixCount() == 3);

  gpsSerial.ready = false;
  loop();
  expectStatus("uart_error");
  std::cout << Serial.output;
}
