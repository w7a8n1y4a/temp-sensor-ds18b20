// SPDX-License-Identifier: AGPL-3.0-only
#include "ds18b20.h"

#include <stdio.h>

#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"

#ifdef DS18B20_ESP8266
#include "esp8266/gpio_register.h"
#include "rom/ets_sys.h"
#define bus_lock() portENTER_CRITICAL()
#define bus_unlock() portEXIT_CRITICAL()
#define delay_us ets_delay_us
#else
#include "esp_rom_sys.h"
static portMUX_TYPE slot_lock = portMUX_INITIALIZER_UNLOCKED;
#define bus_lock() portENTER_CRITICAL(&slot_lock)
#define bus_unlock() portEXIT_CRITICAL(&slot_lock)
#define delay_us esp_rom_delay_us
#endif

enum {
    DS18B20_FAMILY = 0x28,
    SEARCH_ROM = 0xf0,
    MATCH_ROM = 0x55,
    CONVERT_T = 0x44,
    READ_POWER_SUPPLY = 0xb4,
    READ_SCRATCHPAD = 0xbe,
};

bool ds18b20_gpio_valid(int gpio)
{
#ifdef DS18B20_ESP8266
    /* GPIO6–11 are used for flash. GPIO16 belongs to the RTC GPIO block. */
    return (gpio >= 0 && gpio <= 5) || (gpio >= 12 && gpio <= 15);
#else
    return gpio >= 0 && gpio < GPIO_NUM_MAX && GPIO_IS_VALID_OUTPUT_GPIO(gpio);
#endif
}

static inline void bus_write(int gpio, bool release)
{
#ifdef DS18B20_ESP8266
    const uint32_t mask = UINT32_C(1) << gpio;
    if (release) {
        GPIO_REG_WRITE(GPIO_OUT_W1TS_ADDRESS, mask);
    } else {
        GPIO_REG_WRITE(GPIO_OUT_W1TC_ADDRESS, mask);
    }
#else
    gpio_set_level(gpio, release);
#endif
}

static inline bool bus_read(int gpio)
{
#ifdef DS18B20_ESP8266
    return (GPIO_REG_READ(GPIO_IN_ADDRESS) & (UINT32_C(1) << gpio)) != 0;
#else
    return gpio_get_level(gpio) != 0;
#endif
}

static bool reset_bus(int gpio)
{
    if (!bus_read(gpio)) {
        return false;
    }

    bus_lock();
    bus_write(gpio, false);
    delay_us(500);
    bus_write(gpio, true);
    delay_us(70);
    const bool present = !bus_read(gpio);
    bus_unlock();

    /* Preserve the reset-to-command recovery time even on an idle CPU. */
    delay_us(410);
    return present && bus_read(gpio);
}

static void write_bit(int gpio, bool bit)
{
    bus_lock();
    bus_write(gpio, false);
    delay_us(bit ? 6 : 60);
    bus_write(gpio, true);
    bus_unlock();

    delay_us(bit ? 64 : 10);
}

static bool read_bit(int gpio)
{
    bus_lock();
    bus_write(gpio, false);
    delay_us(3);
    bus_write(gpio, true);
    delay_us(7);
    const bool bit = bus_read(gpio);
    bus_unlock();

    delay_us(60);
    return bit;
}

static void write_byte(int gpio, uint8_t byte)
{
    for (unsigned bit = 0; bit < 8; ++bit) {
        write_bit(gpio, (byte & (1u << bit)) != 0);
    }
}

static uint8_t read_byte(int gpio)
{
    uint8_t byte = 0;
    for (unsigned bit = 0; bit < 8; ++bit) {
        if (read_bit(gpio)) {
            byte |= (uint8_t)(1u << bit);
        }
    }
    return byte;
}

static uint8_t crc8(const uint8_t *data, size_t length)
{
    uint8_t crc = 0;
    for (size_t i = 0; i < length; ++i) {
        crc ^= data[i];
        for (unsigned bit = 0; bit < 8; ++bit) {
            crc = (uint8_t)((crc >> 1) ^ ((crc & 1u) ? 0x8cu : 0u));
        }
    }
    return crc;
}

static bool address_sensor(const ds18b20_t *sensor)
{
    if (!reset_bus(sensor->gpio)) {
        return false;
    }
    write_byte(sensor->gpio, MATCH_ROM);
    for (size_t i = 0; i < sizeof(sensor->rom); ++i) {
        write_byte(sensor->gpio, sensor->rom[i]);
    }
    return true;
}

static bool find_sensor(ds18b20_t *sensor)
{
    const int gpio = sensor->gpio;
    if (!reset_bus(gpio)) {
        return false;
    }

    uint8_t rom[sizeof(sensor->rom)] = {0};
    write_byte(gpio, SEARCH_ROM);
    for (unsigned i = 0; i < sizeof(rom) * 8; ++i) {
        const bool bit = read_bit(gpio);
        const bool complement = read_bit(gpio);
        if (bit && complement) {
            return false;
        }

        /* Follow family 0x28, then pick the first branch at each collision. */
        const bool direction = i < 8 ? (DS18B20_FAMILY & (1u << i)) != 0 : bit;
        if (bit != complement && direction != bit) {
            return false;
        }
        write_bit(gpio, direction);
        if (direction) {
            rom[i / 8] |= (uint8_t)(1u << (i % 8));
        }
    }
    if (crc8(rom, sizeof(rom)) != 0) {
        return false;
    }

    for (size_t i = 0; i < sizeof(rom); ++i) {
        sensor->rom[i] = rom[i];
    }
    if (!address_sensor(sensor)) {
        return false;
    }
    write_byte(gpio, READ_POWER_SUPPLY);
    return read_bit(gpio);
}

bool ds18b20_init(ds18b20_t *sensor, int gpio)
{
    *sensor = (ds18b20_t){.gpio = gpio};
    if (!ds18b20_gpio_valid(gpio)) {
        return false;
    }

    bus_write(gpio, true);
    const gpio_config_t pins = {
        .pin_bit_mask = UINT64_C(1) << gpio,
#ifdef DS18B20_ESP8266
        .mode = (gpio_mode_t)(GPIO_MODE_DEF_INPUT | GPIO_MODE_OUTPUT_OD),
#else
        .mode = GPIO_MODE_INPUT_OUTPUT_OD,
#endif
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    sensor->configured = gpio_config(&pins) == ESP_OK;
    sensor->found = sensor->configured && find_sensor(sensor);
    return sensor->found;
}

bool ds18b20_start_conversion(ds18b20_t *sensor)
{
    sensor->conversion_pending = false;
    if (!sensor->configured) {
        return false;
    }
    if (!sensor->found) {
        sensor->found = find_sensor(sensor);
    }
    if (!sensor->found || !address_sensor(sensor)) {
        sensor->found = false;
        return false;
    }

    write_byte(sensor->gpio, CONVERT_T);
    sensor->conversion_pending = true;
    return true;
}

bool ds18b20_read_temperature(ds18b20_t *sensor, int16_t *sixteenths_celsius)
{
    if (!sensor->conversion_pending || !read_bit(sensor->gpio)) {
        return false;
    }
    sensor->conversion_pending = false;
    if (!address_sensor(sensor)) {
        sensor->found = false;
        return false;
    }

    write_byte(sensor->gpio, READ_SCRATCHPAD);
    uint8_t scratchpad[9];
    for (size_t i = 0; i < sizeof(scratchpad); ++i) {
        scratchpad[i] = read_byte(sensor->gpio);
    }
    if (crc8(scratchpad, sizeof(scratchpad)) != 0 || (scratchpad[4] & 0x9fu) != 0x1fu) {
        sensor->found = false;
        return false;
    }

    const unsigned resolution = (scratchpad[4] >> 5) & 3u;
    const uint16_t undefined_bits = (uint16_t)((1u << (3u - resolution)) - 1u);
    const uint16_t raw = (uint16_t)((scratchpad[1] << 8) | scratchpad[0]);
    const int16_t temperature = (int16_t)(raw & ~undefined_bits);
    if (temperature < -55 * 16 || temperature > 125 * 16) {
        sensor->found = false;
        return false;
    }

    *sixteenths_celsius = temperature;
    return true;
}

int ds18b20_format_temperature(int16_t sixteenths_celsius, char *payload, size_t capacity)
{
    const int32_t temperature = sixteenths_celsius;
    const unsigned magnitude = (unsigned)(temperature < 0 ? -temperature : temperature);
    return snprintf(payload, capacity, "%s%u.%04u", temperature < 0 ? "-" : "",
                    magnitude / 16u, (magnitude % 16u) * 625u);
}
