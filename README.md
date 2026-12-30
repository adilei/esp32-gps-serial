# ESP32 GPS serial reader

Receive GPS coordinates from a **u-blox NEO-M8N-0-10** breakout on a
**NodeMCU-32S (classic ESP32)** and write newline-delimited JSON (NDJSON) to USB
serial. No Wi-Fi, Bluetooth, cloud connection, or GPS configuration commands.

## Required wiring

**Disconnect USB and all other power before changing wiring.** GPS connections
to ESP32 GPIO1/GPIO3 share the USB programming/monitor UART and can interfere
with uploading. Remove those GPS signal connections before use:

| GPS breakout | ESP32 |
| --- | --- |
| TX / TXD | GPIO16, often marked P16 (UART2 RX) |
| RX / RXD | Leave disconnected (receive-only) |
| GND | Keep the existing common ground |
| VCC | Preserve the existing verified power connection |

Check the breakout's supply requirements before powering it; ESP32 GPIOs accept
3.3 V logic, not 5 V. Do not infer the breakout's VCC rating from the GPS chip
alone. GPIO16 must be available (this target is a classic ESP32 without PSRAM
using that pin).

## Setup and compile

Requires [Arduino CLI](https://arduino.github.io/arduino-cli/). Tested with CLI
1.6.1, Espressif core 4.0.0, and TinyGPSPlus 1.0.3:

```sh
arduino-cli core update-index --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli core install esp32:esp32@4.0.0 --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli lib update-index
arduino-cli lib install "TinyGPSPlus@1.0.3"
arduino-cli compile --fqbn esp32:esp32:esp32 --warnings all --build-path "$PWD/build/gps_reader" gps_reader
```

The sketch is `gps_reader/gps_reader.ino`; compiled artifacts go to
`build/gps_reader/` (ignored by Git). `esp32:esp32:esp32` selects ESP32 Dev
Module, suitable for this NodeMCU-32S. GPS defaults are UART2 RX GPIO16,
9600 baud, 8N1; USB output is 115200 baud. Change the constants at the top of
the sketch if the receiver was previously configured differently.

## Upload and monitor

Compile, commit, and push the source **before uploading**. After powering off,
completing and confirming the wiring above, and reconnecting USB:

```sh
arduino-cli upload --fqbn esp32:esp32:esp32 --input-dir "$PWD/build/gps_reader" --port /dev/cu.usbserial-0001 gps_reader
arduino-cli monitor --port /dev/cu.usbserial-0001 --config baudrate=115200
```

The port can change after reconnecting; check `arduino-cli board list` if needed.
Close any monitor before uploading. If automatic bootloader entry fails, hold
BOOT while starting the upload, then release when connecting succeeds.

## Output and diagnostics

Every application output line is an independent JSON object. ESP32 boot-ROM
messages may precede the application stream; consumers should ignore non-JSON
lines. `type` distinguishes coordinate records from status records:

- `fix`: `uptime_ms`, numeric `latitude` and `longitude` (WGS84 decimal degrees,
  six decimals), and `age_ms` since the parser committed the location.
- `status`: `status`, `uptime_ms`, total `bytes` processed, `passed_checksums`,
  `failed_checksums`, `nav_sentences` (GP/GN RMC/GGA position sentences the
  parser uses), `unsupported_nav_sentences` (RMC/GGA with other talker IDs,
  which TinyGPSPlus 1.0.3 ignores), `satellites_used` (from GGA), and
  `satellites_in_view` (sum of GP/GL/GA/GB GSV). Satellite counts are `null`
  when no matching sentence arrived in the last five seconds.

Coordinates are emitted only for newly updated, checksum-valid GPS fixes,
never periodically repeated from a cached position. RMC and GGA can each
produce a record, so the same position can appear twice per navigation cycle.
Six decimals describe formatting precision, not receiver accuracy. Uptime is
ESP32 milliseconds, not UTC, and wraps after about 49.7 days.

Status is emitted at startup, on state changes, and every five seconds:

| Status | Meaning / next check |
| --- | --- |
| `waiting` | Startup grace period: waiting for parseable GPS data. |
| `no_data` | No UART bytes for five seconds: check power, ground, TX-to-GPIO16 wiring, and baud rate. |
| `invalid_data` | Bytes arrive, but no checksum-valid NMEA sentence for five seconds: check baud, signal integrity, or a receiver configured for binary-only output. |
| `no_fix` | Valid NMEA arrives but no position fix has ever been acquired; the serial connection is working. Use the satellite counts to judge reception; `nav_sentences` of 0 with `unsupported_nav_sentences` above 0 means the receiver's talker configuration is unsupported. |
| `fix` | A valid position was received within the last five seconds. |
| `stale` | Valid NMEA still arrives, but the last position is at least five seconds old; no cached coordinates are emitted. |
| `uart_error` | UART2 could not initialize; check board selection and serial configuration. |

After losing a fix, `fix` can remain the status until its five-second freshness
window expires; it does not cause old coordinates to be emitted. Missing bytes
or invalid NMEA take precedence over `stale`. The UART is drained continuously
without blocking delays or waiting for USB serial to connect.

For acquisition, place the GPS antenna outdoors with a clear sky view. A cold
start can take several minutes; indoor `no_fix` is not proof of a broken sensor.
Do not post serial captures, real coordinates, or hardware identifiers in this
public repository.

## Host regression checks

With a C++17 compiler and the library installed above, run from the repo root:

```sh
mkdir -p build
GPS_LIB="$HOME/Documents/Arduino/libraries/TinyGPSPlus/src"
c++ -std=c++17 -DARDUINO=100 -Itests -I"$GPS_LIB" tests/gps_reader_test.cpp "$GPS_LIB/TinyGPS++.cpp" -o build/gps_reader_test
./build/gps_reader_test
```

Adjust `GPS_LIB` if your Arduino sketchbook is elsewhere. These checks use the
real TinyGPSPlus parser with a fake clock/UART and generated NMEA, covering
checksum rejection, no-fix, satellite/sentence diagnostics, valid
zero/negative coordinates, no cached repeats,
staleness, recovery, timeout boundaries, and clock rollover. They do not open
hardware or contain captured location data.
