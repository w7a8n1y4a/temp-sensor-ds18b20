# temp-sensor-ds18b20

Measures temperature with a DS18B20 and publishes readings over Wi-Fi.

Parameter | Implementation
-- | --
Type | sensor
Platforms | esp8266, esp32, esp32s2, esp32s3, esp32s31, esp32c2, esp32c3, esp32c5, esp32c6, esp32c61
Contract version | v1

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

```json
{
  "PIN_DS18B20": {
    "type": "int",
    "min": -1,
    "max": 63,
    "default": -1,
    "description": "Output-capable GPIO connected to DQ. Use -1 for the platform default.",
    "optional": false,
    "nullable": false
  },
  "PUBLISH_SEND_INTERVAL": {
    "type": "int",
    "min": 1000,
    "max": 86400000,
    "unit": "ms",
    "default": 10000,
    "description": "Interval between temperature conversions.",
    "optional": false,
    "nullable": false
  },
  "PUC_WIFI_SSID": {
    "type": "string",
    "max_length": 32,
    "example": "<SSID>",
    "description": "Wi-Fi network name.",
    "optional": false,
    "nullable": false
  },
  "PUC_WIFI_PASS": {
    "type": "string",
    "max_length": 64,
    "optional": true,
    "secret": true,
    "example": "<PASSWORD>",
    "description": "Wi-Fi password. Leave empty for an open network.",
    "nullable": false
  }
}
```

## Input

```json
{
  "update": {
    "type": "object",
    "qos": 1,
    "description": "Update the Unit program to the specified version.",
    "fields": {
      "command": {
        "type": "string",
        "max_bytes": 16,
        "enum": [
          "Update"
        ],
        "optional": false,
        "nullable": false
      },
      "pu_tag_version": {
        "type": "string",
        "max_bytes": 4096,
        "optional": false,
        "nullable": false
      },
      "asset_url": {
        "type": "string",
        "max_bytes": 2048,
        "optional": false,
        "nullable": false
      },
      "asset_name": {
        "type": "string",
        "max_bytes": 4096,
        "optional": false,
        "nullable": false
      }
    },
    "optional": false,
    "nullable": false,
    "extra": false,
    "codec": "json"
  },
  "env_update": {
    "type": "object",
    "qos": 1,
    "description": "Download and apply the current .env.",
    "fields": {
      "command": {
        "type": "string",
        "max_bytes": 16,
        "enum": [
          "EnvUpdate"
        ],
        "optional": false,
        "nullable": false
      }
    },
    "optional": false,
    "nullable": false,
    "extra": false,
    "codec": "json"
  },
  "io_topics_update": {
    "type": "object",
    "qos": 1,
    "description": "Download the current io_topics.yml and update subscriptions.",
    "fields": {
      "command": {
        "type": "string",
        "max_bytes": 16,
        "enum": [
          "IOTopicsUpdate"
        ],
        "optional": false,
        "nullable": false
      }
    },
    "optional": false,
    "nullable": false,
    "extra": false,
    "codec": "json"
  },
  "log_sync": {
    "type": "object",
    "qos": 1,
    "description": "Send stored logs through the log Output.",
    "fields": {
      "command": {
        "type": "string",
        "max_bytes": 16,
        "enum": [
          "LogSync"
        ],
        "optional": false,
        "nullable": false
      }
    },
    "optional": false,
    "nullable": false,
    "extra": false,
    "codec": "json"
  },
  "reset": {
    "type": "object",
    "qos": 1,
    "description": "Restart the device or program.",
    "fields": {
      "command": {
        "type": "string",
        "max_bytes": 16,
        "enum": [
          "Reset"
        ],
        "optional": false,
        "nullable": false
      }
    },
    "optional": false,
    "nullable": false,
    "extra": false,
    "codec": "json"
  }
}
```

## Output

```json
{
  "current_temp": {
    "type": "float",
    "codec": "json",
    "qos": 0,
    "unit": "Cel",
    "min": -55,
    "max": 125,
    "examples": {
      "Temperature reading": 27.5
    },
    "description": "Most recent valid DS18B20 temperature in degrees Celsius.",
    "optional": false,
    "nullable": false,
    "routing": "broadcast"
  },
  "state": {
    "type": "object",
    "description": "Report the program version and system state.",
    "fields": {
      "pu_tag_version": {
        "type": "string",
        "max_bytes": 4096,
        "optional": false,
        "nullable": false
      },
      "time": {
        "type": "object",
        "optional": true,
        "fields": {
          "uptime": {
            "type": "int",
            "min": 0,
            "unit": "ms",
            "optional": true,
            "description": "Time elapsed since the Unit client initialized.",
            "nullable": false,
            "max": 9223372036854775807
          },
          "current_datetime": {
            "type": "int",
            "min": 0,
            "unit": "ms",
            "optional": true,
            "description": "Current device time in milliseconds since the Unix epoch.",
            "nullable": false,
            "max": 9223372036854775807
          }
        },
        "nullable": false,
        "extra": false
      },
      "memory": {
        "type": "object",
        "optional": true,
        "fields": {
          "ram_free": {
            "type": "int",
            "min": 0,
            "unit": "By",
            "optional": true,
            "nullable": false,
            "max": 9223372036854775807
          },
          "ram_size": {
            "type": "int",
            "min": 0,
            "unit": "By",
            "optional": true,
            "nullable": false,
            "max": 9223372036854775807
          },
          "flash_free": {
            "type": "int",
            "min": 0,
            "unit": "By",
            "optional": true,
            "nullable": false,
            "max": 9223372036854775807
          },
          "flash_size": {
            "type": "int",
            "min": 0,
            "unit": "By",
            "optional": true,
            "nullable": false,
            "max": 9223372036854775807
          }
        },
        "nullable": false,
        "extra": false
      },
      "network": {
        "type": "object",
        "optional": true,
        "fields": {
          "ip": {
            "type": "string",
            "max_bytes": 45,
            "optional": true,
            "nullable": false
          },
          "netmask": {
            "type": "string",
            "max_bytes": 45,
            "optional": true,
            "nullable": false
          },
          "gateway": {
            "type": "string",
            "max_bytes": 45,
            "optional": true,
            "nullable": false
          }
        },
        "nullable": false,
        "extra": false
      },
      "cpu": {
        "type": "object",
        "optional": true,
        "fields": {
          "frequency": {
            "type": "int",
            "min": 0,
            "unit": "Hz",
            "optional": true,
            "nullable": false,
            "max": 9223372036854775807
          },
          "cores": {
            "type": "int",
            "min": 1,
            "optional": true,
            "description": "Number of logical CPU cores.",
            "nullable": false,
            "max": 9223372036854775807
          }
        },
        "nullable": false,
        "extra": false
      }
    },
    "optional": false,
    "nullable": false,
    "extra": false,
    "codec": "json",
    "qos": 0,
    "routing": "broadcast"
  },
  "log": {
    "type": "array",
    "description": "Send a batch of log entries.",
    "min_items": 1,
    "items": {
      "type": "object",
      "fields": {
        "level": {
          "type": "string",
          "max_bytes": 16,
          "enum": [
            "Debug",
            "Info",
            "Warning",
            "Error",
            "Critical"
          ],
          "optional": false,
          "nullable": false
        },
        "text": {
          "type": "string",
          "max_bytes": 4096,
          "optional": false,
          "nullable": false
        },
        "create_datetime": {
          "type": "string",
          "max_bytes": 64,
          "optional": true,
          "nullable": false
        }
      },
      "optional": false,
      "nullable": false,
      "extra": false
    },
    "optional": false,
    "nullable": false,
    "codec": "json",
    "qos": 0,
    "routing": "broadcast"
  }
}
```
