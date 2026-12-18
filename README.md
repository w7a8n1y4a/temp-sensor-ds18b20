# temp-sensor-ds18b20

Measures temperature with a DS18B20 and publishes readings over Wi-Fi.

Parameter | Implementation
-- | --
Type | sensor
Platforms | esp8266, esp32, esp32s2, esp32s3, esp32s31, esp32c2, esp32c3, esp32c5, esp32c6, esp32c61
Contract version | v1

## Schema

<div align="center"><img align="center" src="https://minio.pepemoss.com/public-data/schema/wifi_temp_sensor.png"></div>

## Work algorithm

The Unit selects a DS18B20 on the 1-Wire bus, starts a conversion every `PUBLISH_SEND_INTERVAL` milliseconds and allows up to 750 ms for it to finish. It checks the sensor's CRC before publishing the reading in degrees Celsius as a JSON number, for example `27.5`, on `current_temp`.

The Unit retries after a sensor or bus error and keeps the Pepeunit connection available. `EnvUpdate` applies changes to the GPIO and measurement interval while running. Pepeunit also provides the standard V1 topic map update, state, logs, reset and OTA commands.

## Installation

1. Create a Unit in Pepeunit. Under **Version**, select a tag. Under **Release asset**, select `temp-sensor-ds18b20-CHIP.bin` for your controller. The same file supports USB installation and OTA updates. Use a board with at least 2 MB of flash for ESP8266 or 4 MB for ESP32.
2. In **Environment variables**, set `PUC_WIFI_SSID` and `PUC_WIFI_PASS`. Leave the password empty for an open network. Set `PIN_DS18B20` to the GPIO wired to DQ, or leave `-1` to use the GPIO listed below. Check the pinout of your board before wiring. Set `PUBLISH_SEND_INTERVAL` if you need an interval other than 10 seconds.
3. In **Unit files**, download the selected firmware and `.env`. Connect the board over USB. Erase its flash, then write both files using [esptool](https://docs.espressif.com/projects/esptool/en/latest/esp32/installation.html).

   The erase step deletes all existing data on the board's flash. For ESP32-S31, use esptool 5.3.0 or later. [esptool 5.3.0 release notes](https://github.com/espressif/esptool/releases/tag/v5.3.0).

   ```sh
   esptool --port PORT --after no-reset erase-flash &&
   esptool --port PORT --after no-reset write-flash 0x0 temp-sensor-ds18b20-CHIP.bin &&
   esptool --port PORT write-flash 0x1C000 .env
   ```

   Replace `PORT` with the serial port and `CHIP` with the chip in the filename. For ESP8266, write `.env` at `0x11000`.
4. Verify that the Unit appears online and publishes readings on `current_temp`.

Connect DS18B20 VDD to 3.3 V, GND to ground and DQ to the selected GPIO. Place a 4.7 kΩ pull-up resistor between DQ and 3.3 V. See the [DS18B20 datasheet](https://www.analog.com/media/en/technical-documentation/data-sheets/ds18b20.pdf) for the pinout.

| Platform | Default GPIO |
| --- | ---: |
| `esp8266` | 12 |
| `esp32` | 23 |
| `esp32s2`, `esp32s3` | 16 |
| `esp32s31` | 3 |
| `esp32c2`, `esp32c3`, `esp32c5`, `esp32c61` | 4 |
| `esp32c6` | 18 |

## Environment

| Name | Type | Default | Description |
| --- | --- | --- | --- |
| `PIN_DS18B20` | `int` | `-1` | Output-capable GPIO connected to DQ. Use -1 for the platform default. |
| `PUBLISH_SEND_INTERVAL` | `int` | `10000` | Interval between temperature conversions. |
| `PUC_WIFI_SSID` | `string` | — | Wi-Fi network name. |
| `PUC_WIFI_PASS` | `string` | — | Wi-Fi password. Leave empty for an open network. |

## Input

| Topic | Type | QoS | Description |
| --- | --- | --- | --- |
| `update` | `object` | `1` | Update the Unit program to the specified version. |
| `env_update` | `object` | `1` | Download and apply the current .env. |
| `io_topics_update` | `object` | `1` | Download the current io_topics.yml and update subscriptions. |
| `log_sync` | `object` | `1` | Send stored logs through the log Output. |
| `reset` | `object` | `1` | Restart the device or program. |

## Output

| Topic | Type | QoS | Description |
| --- | --- | --- | --- |
| `current_temp` | `float` | `0` | Most recent valid DS18B20 temperature in degrees Celsius. |
| `state` | `object` | `0` | Report the program version and system state. |
| `log` | `array` | `0` | Send a batch of log entries. |
