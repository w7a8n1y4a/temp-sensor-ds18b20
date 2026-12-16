// SPDX-License-Identifier: AGPL-3.0-only
#ifndef DS18B20_H
#define DS18B20_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    DS18B20_CONVERSION_MS = 750,
    DS18B20_PAYLOAD_SIZE = 11,
};

typedef struct {
    int gpio;
    uint8_t rom[8];
    bool configured;
    bool found;
    bool conversion_pending;
} ds18b20_t;

/* Use the same task for initialization and all bus operations. */
bool ds18b20_gpio_valid(int gpio);
/* A configured bus is usable for subsequent retries even if discovery fails. */
bool ds18b20_init(ds18b20_t *sensor, int gpio);
/* Let the scheduler run for the conversion interval before reading. */
bool ds18b20_start_conversion(ds18b20_t *sensor);
bool ds18b20_read_temperature(ds18b20_t *sensor, int16_t *sixteenths_celsius);
/* Returns the required length excluding the terminator, like snprintf. */
int ds18b20_format_temperature(int16_t sixteenths_celsius, char *payload, size_t capacity);

#endif
