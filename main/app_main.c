#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "driver/gpio.h"
#include "ds18b20.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "provision.h"
#include "pu_client.h"

#define DEFAULT_INTERVAL_MS 10000
#define NETWORK_POLL_MS 250
#define OTA_CONFIRM_RETRY_MS 10000

typedef struct {
    int gpio;
    int64_t interval_ms;
} sensor_settings_t;

typedef struct {
    pu_client_t *client;
    TaskHandle_t measurement_task;
    sensor_boot_options_t boot;
} sensor_app_t;

static void sensor_log(pu_client_t *client, pu_log_level_t level, const char *format, ...)
    __attribute__((format(printf, 3, 4)));

static void sensor_log(pu_client_t *client, pu_log_level_t level, const char *format, ...)
{
    char message[160];
    va_list args;
    va_start(args, format);
    vsnprintf(message, sizeof(message), format, args);
    va_end(args);
    if (client) {
#ifdef PU_CLIENT_HAS_COMPONENT_LOGGING
        pu_client_log_component(client, level, "ds18b20", "%s", message);
#else
        pu_client_log(client, level, "ds18b20: %s", message);
#endif
        return;
    }
    static const char *const levels[] = {"DEBUG", "INFO", "WARNING", "ERROR", "CRITICAL"};
    printf("%lld ms %s ds18b20: %s\n", (long long)(esp_timer_get_time() / 1000),
           levels[level], message);
}

static int default_gpio(void)
{
    static const struct {
        const char *chip;
        int gpio;
    } pins[] = {
        {"esp32", 23}, {"esp32s2", 16}, {"esp32s3", 16}, {"esp32s31", 3},
        {"esp32c2", 4}, {"esp32c3", 4}, {"esp32c5", 4}, {"esp32c6", 18}, {"esp32c61", 4},
    };
    for (size_t i = 0; i < sizeof(pins) / sizeof(pins[0]); ++i) {
        if (strcmp(pins[i].chip, CONFIG_IDF_TARGET) == 0) {
            return pins[i].gpio;
        }
    }
    return -1;
}

static bool read_settings(pu_client_t *client, sensor_settings_t *settings)
{
    int64_t gpio = -1;
    esp_err_t err = pu_client_env_get_int64(client, "PIN_DS18B20", &gpio);
    if (err != ESP_OK && err != ESP_ERR_NOT_FOUND) {
        sensor_log(client, PU_LOG_ERROR, "PIN_DS18B20 must be an integer");
        return false;
    }
    if (gpio == -1) {
        gpio = default_gpio();
    }
    if (gpio < 0 || gpio > 63 || !ds18b20_gpio_valid((int)gpio)) {
        sensor_log(client, PU_LOG_ERROR, "PIN_DS18B20 must select an output-capable GPIO on %s",
                   CONFIG_IDF_TARGET);
        return false;
    }

    int64_t interval = DEFAULT_INTERVAL_MS;
    err = pu_client_env_get_int64(client, "PUBLISH_SEND_INTERVAL", &interval);
    if ((err != ESP_OK && err != ESP_ERR_NOT_FOUND) || interval < 1000 || interval > 86400000) {
        sensor_log(client, PU_LOG_ERROR, "PUBLISH_SEND_INTERVAL must be in 1000..86400000 ms");
        return false;
    }
    *settings = (sensor_settings_t){.gpio = (int)gpio, .interval_ms = interval};
    return true;
}

static void on_config_reloaded(pu_client_t *client, bool env, bool topics, void *context)
{
    (void)client;
    (void)topics;
    sensor_app_t *app = context;
    if (env) {
        xTaskNotifyGive(app->measurement_task);
    }
}

static bool transport_mode_changed(const sensor_app_t *app)
{
    char scheme[6] = "https";
    int64_t port = 1883;
    (void)pu_client_env_get_string(app->client, "PU_HTTP_TYPE", scheme, sizeof(scheme));
    (void)pu_client_env_get_int64(app->client, "PU_MQTT_PORT", &port);
    return (strcmp(scheme, "http") == 0) != app->boot.allow_http ||
           (port == 8883) != app->boot.mqtt_tls;
}

static esp_err_t add_flash_state(pu_client_t *client, cJSON *state, void *context)
{
    (void)client;
    (void)context;
    cJSON *memory = cJSON_GetObjectItemCaseSensitive(state, "memory");
    if (!cJSON_IsObject(memory) || cJSON_HasObjectItem(memory, "flash_free")) {
        return ESP_OK;
    }

    nvs_stats_t stats;
    if (nvs_get_stats(SENSOR_NVS_PARTITION, &stats) == ESP_OK && stats.total_entries > 0) {
        const size_t entry_bytes = 32;
        const double free_bytes = (double)stats.available_entries * entry_bytes;
        const double total_bytes = (double)stats.total_entries * entry_bytes;
        if (cJSON_AddNumberToObject(memory, "flash_free", free_bytes)) {
            cJSON *size = cJSON_GetObjectItemCaseSensitive(memory, "flash_size");
            if (cJSON_IsNumber(size)) {
                cJSON_SetNumberValue(size, total_bytes);
            } else {
                cJSON_AddNumberToObject(memory, "flash_size", total_bytes);
            }
        }
    }
    return ESP_OK;
}

static bool confirm_running_firmware(pu_client_t *client)
{
    esp_ota_img_states_t state;
    const esp_partition_t *running = esp_ota_get_running_partition();
    if (esp_ota_get_state_partition(running, &state) == ESP_OK &&
        state == ESP_OTA_IMG_PENDING_VERIFY) {
        const esp_err_t err = esp_ota_mark_app_valid_cancel_rollback();
        if (err != ESP_OK) {
            sensor_log(client, PU_LOG_ERROR, "OTA confirmation failed: %s", esp_err_to_name(err));
            return false;
        }
    }
    return true;
}

static void publish_temperature(pu_client_t *client, int16_t temperature)
{
    char payload[DS18B20_PAYLOAD_SIZE];
    int length = ds18b20_format_temperature(temperature, payload, sizeof(payload));
    if (length < 0 || (size_t)length >= sizeof(payload)) {
        sensor_log(client, PU_LOG_ERROR, "Temperature could not be formatted");
        return;
    }
    const esp_err_t err = pu_client_publish_to_topics(client, "current_temp", payload);
    if (err != ESP_OK) {
        sensor_log(client, PU_LOG_WARNING, "Could not publish current_temp: %s", esp_err_to_name(err));
    }
}

static void run_sensor(sensor_app_t *app)
{
    sensor_settings_t settings = {.gpio = -1};
    ds18b20_t bus = {0};
    bool reload_settings = true;
    bool read_failed = false;
    bool connected_before = false;
    bool boot_confirmed = false;
    int64_t ota_check_at = 0;
    int64_t next_conversion = 0;
    int64_t conversion_done = 0;

    for (;;) {
        if (reload_settings) {
            if (transport_mode_changed(app)) {
                sensor_log(app->client, PU_LOG_CRITICAL, "Transport settings changed; restarting device");
                esp_restart();
            }
            sensor_settings_t next;
            if (read_settings(app->client, &next)) {
                if (settings.gpio != next.gpio) {
                    if (settings.gpio >= 0) {
                        gpio_reset_pin((gpio_num_t)settings.gpio);
                    }
                    bus = (ds18b20_t){0};
                    read_failed = false;
                    conversion_done = 0;
                }
                if (settings.gpio != next.gpio || settings.interval_ms != next.interval_ms) {
                    next_conversion = 0;
                }
                settings = next;
            }
        }

        int64_t now = esp_timer_get_time() / 1000;
        bool connected = pu_client_is_connected(app->client);
        if (connected && !connected_before && conversion_done == 0) {
            next_conversion = now;
        }
        connected_before = connected;
        if (connected && settings.gpio >= 0 && !boot_confirmed && now >= ota_check_at) {
            boot_confirmed = confirm_running_firmware(app->client);
            ota_check_at = now + OTA_CONFIRM_RETRY_MS;
        }

        if (conversion_done && now >= conversion_done) {
            conversion_done = 0;
            int16_t temperature;
            if (ds18b20_read_temperature(&bus, &temperature)) {
                if (read_failed) {
                    sensor_log(app->client, PU_LOG_INFO, "Temperature readings recovered");
                    read_failed = false;
                }
                if (connected) {
                    publish_temperature(app->client, temperature);
                }
            } else if (!read_failed) {
                sensor_log(app->client, PU_LOG_ERROR, "Could not read DS18B20 temperature");
                read_failed = true;
            }
        }
        if (settings.gpio >= 0 && conversion_done == 0 && now >= next_conversion) {
            next_conversion = now + settings.interval_ms;
            const bool bus_ready = bus.configured || ds18b20_init(&bus, settings.gpio);
            if (bus_ready && ds18b20_start_conversion(&bus)) {
                // Round up to allow the full conversion time after the command.
                conversion_done = esp_timer_get_time() / 1000 + DS18B20_CONVERSION_MS + 1;
            } else if (!read_failed) {
                sensor_log(app->client, PU_LOG_ERROR, "Could not start DS18B20 conversion");
                read_failed = true;
            }
        }

        now = esp_timer_get_time() / 1000;
        int64_t wait = NETWORK_POLL_MS;
        if (settings.gpio >= 0) {
            const int64_t deadline = conversion_done ? conversion_done : next_conversion;
            const int64_t remaining = deadline > now ? deadline - now : 0;
            if (remaining < wait) {
                wait = remaining;
            }
        }
        TickType_t ticks = pdMS_TO_TICKS(wait);
        if (wait > 0 && ticks == 0) {
            ticks = 1;
        }
        reload_settings = ulTaskNotifyTake(pdTRUE, ticks) != 0;
    }
}

void app_main(void)
{
    static sensor_app_t app;
    esp_err_t err = nvs_flash_init();
    if (err == ESP_OK) {
        err = sensor_provision(&app.boot);
    }
    if (err != ESP_OK) {
        sensor_log(NULL, PU_LOG_CRITICAL, "Could not load Pepeunit .env: %s", esp_err_to_name(err));
        return;
    }

    app.measurement_task = xTaskGetCurrentTaskHandle();
    pu_client_config_t config = PU_CLIENT_CONFIG_DEFAULT();
    config.nvs_partition = SENSOR_NVS_PARTITION;
    config.nvs_namespace = SENSOR_NVS_NAMESPACE;
    config.env_key = SENSOR_ENV_KEY;
    config.env_max_bytes = SENSOR_ENV_MAX_BYTES;
    config.manage_wifi = true;
    config.allow_plain_http = app.boot.allow_http;
    config.mqtt_tls = app.boot.mqtt_tls;
    config.skip_same_version = false;
    config.minimum_log_level = PU_LOG_INFO;
    config.callbacks.on_config_reloaded = on_config_reloaded;
    config.callbacks.add_state = add_flash_state;
    config.callbacks.context = &app;
    err = pu_client_create(&config, &app.client);
    if (err == ESP_OK) {
        err = pu_client_start(app.client);
    }
    if (err == ESP_OK) {
        sensor_log(app.client, PU_LOG_INFO, "DS18B20 Unit started");
        run_sensor(&app);
    }
    sensor_log(app.client, PU_LOG_CRITICAL, "Sensor startup failed: %s", esp_err_to_name(err));
    if (app.client) {
        pu_client_destroy(app.client);
    }
}
