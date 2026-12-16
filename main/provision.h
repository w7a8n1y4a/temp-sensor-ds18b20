#pragma once

#include <stdbool.h>

#include "esp_err.h"

#define SENSOR_NVS_PARTITION "pepe_cfg"
#define SENSOR_NVS_NAMESPACE "pepeunit"
#define SENSOR_ENV_KEY "dotenv"
#define SENSOR_ENV_MAX_BYTES 16384u

typedef struct {
    bool allow_http;
    bool mqtt_tls;
} sensor_boot_options_t;

esp_err_t sensor_provision(sensor_boot_options_t *options);
