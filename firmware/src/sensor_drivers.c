#include "sensor_drivers.h"
#include "sensor_decode.h"

#include "driver/gpio.h"
#include "driver/rmt_rx.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "soc/soc_caps.h"

#define I2C_TIMEOUT_MS 30

typedef struct {
    uint8_t type, pin, scl, invert;
    i2c_master_dev_handle_t device;
    adc_channel_t channel;
    int64_t ready_us;
} driver_t;

static driver_t drivers[SENSOR_SLOTS];
static i2c_master_bus_handle_t bus;
static adc_oneshot_unit_handle_t adc;
static unsigned bus_users, adc_users;

static esp_err_t set_mode(unsigned pin, gpio_mode_t mode)
{
    const gpio_config_t config = {.pin_bit_mask = UINT64_C(1) << pin, .mode = mode};
    return gpio_config(&config);
}

void sensor_driver_release(unsigned slot)
{
    driver_t *d = &drivers[slot];
    if (!d->type) return;
    if (d->type == SENSOR_OUTPUT) gpio_set_level(d->pin, d->invert);
    if (d->device) {
        i2c_master_bus_rm_device(d->device);
        if (--bus_users == 0) {
            i2c_del_master_bus(bus);
            bus = NULL;
            set_mode(d->pin, GPIO_MODE_INPUT);
            set_mode(d->scl, GPIO_MODE_INPUT);
        }
    } else {
        if ((d->type == SENSOR_ANALOG || d->type == SENSOR_SOIL) && --adc_users == 0) {
            adc_oneshot_del_unit(adc);
            adc = NULL;
        }
        set_mode(d->pin, GPIO_MODE_INPUT);
    }
    *d = (driver_t){0};
}

esp_err_t sensor_i2c_attach(const sensor_config_t *cfg, i2c_master_dev_handle_t *device,
                            bool onboard)
{
    if (!bus) {
        const i2c_master_bus_config_t config = {
            .i2c_port = -1, .clk_source = I2C_CLK_SRC_DEFAULT, .glitch_ignore_cnt = 7,
            .sda_io_num = cfg->pin, .scl_io_num = cfg->scl, .flags.enable_internal_pullup = true
        };
        esp_err_t err = i2c_new_master_bus(&config, &bus);
        if (err != ESP_OK) return err;
    }
    const i2c_device_config_t config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = cfg->address,
        .scl_speed_hz = onboard ? 400000 : 100000
    };
    esp_err_t err = onboard ? i2c_master_probe(bus, cfg->address, I2C_TIMEOUT_MS) : ESP_OK;
    if (err == ESP_OK) err = i2c_master_bus_add_device(bus, &config, device);
    if (err == ESP_OK) ++bus_users;
    else if (!bus_users) {
        i2c_del_master_bus(bus);
        bus = NULL;
        set_mode(cfg->pin, GPIO_MODE_INPUT);
        set_mode(cfg->scl, GPIO_MODE_INPUT);
    }
    return err;
}

static esp_err_t open_adc(driver_t *d, unsigned pin)
{
    adc_unit_t unit;
    if (adc_oneshot_io_to_channel(pin, &unit, &d->channel) != ESP_OK || unit != ADC_UNIT_1)
        return ESP_ERR_INVALID_ARG;
    if (!adc) {
        const adc_oneshot_unit_init_cfg_t config = {.unit_id = ADC_UNIT_1};
        esp_err_t err = adc_oneshot_new_unit(&config, &adc);
        if (err != ESP_OK) return err;
    }
    const adc_oneshot_chan_cfg_t channel = {.atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT};
    esp_err_t err = adc_oneshot_config_channel(adc, d->channel, &channel);
    if (err == ESP_OK) ++adc_users;
    else if (!adc_users) {
        adc_oneshot_del_unit(adc);
        adc = NULL;
    }
    return err;
}

static esp_err_t open_driver(driver_t *d, const sensor_config_t *cfg)
{
    if (d->type) return ESP_OK;
    esp_err_t err;
    if (cfg->scl) {
        err = sensor_i2c_attach(cfg, &d->device, false);
    } else if (cfg->type == SENSOR_ANALOG || cfg->type == SENSOR_SOIL) {
        err = open_adc(d, cfg->pin);
    } else if (cfg->type == SENSOR_PIR || cfg->type == SENSOR_DIGITAL) {
        err = set_mode(cfg->pin, GPIO_MODE_INPUT);
    } else {
        // Preload the output latch before enabling the pad, including active-low outputs.
        bool output = cfg->type == SENSOR_OUTPUT;
        err = gpio_set_level(cfg->pin, output ? cfg->invert : 1);
        if (err == ESP_OK) err = set_mode(cfg->pin, output ? GPIO_MODE_OUTPUT : GPIO_MODE_INPUT_OUTPUT_OD);
    }
    if (err == ESP_OK) {
        d->type = cfg->type;
        d->pin = cfg->pin;
        d->scl = cfg->scl;
        d->invert = cfg->invert;
    }
    return err;
}

esp_err_t sensor_driver_write(unsigned slot, const sensor_config_t *cfg, bool on)
{
    if (cfg->type != SENSOR_OUTPUT || !cfg->enabled) return ESP_ERR_INVALID_ARG;
    esp_err_t err = open_driver(&drivers[slot], cfg);
    return err == ESP_OK ? gpio_set_level(cfg->pin, on ^ cfg->invert) : err;
}

static esp_err_t converting(driver_t *d, unsigned delay_ms)
{
    d->ready_us = esp_timer_get_time() + delay_ms * 1000;
    return ESP_ERR_NOT_FINISHED;
}

static esp_err_t read_reg(driver_t *d, uint8_t reg, uint8_t *bytes, size_t count)
{
    return i2c_master_transmit_receive(d->device, &reg, 1, bytes, count, I2C_TIMEOUT_MS);
}

static esp_err_t start_i2c(driver_t *d, unsigned address)
{
    esp_err_t err = i2c_master_probe(bus, address, I2C_TIMEOUT_MS);
    if (err != ESP_OK) return err;
    uint8_t command[2];
    if (d->type == SENSOR_BH1750) {
        command[0] = 0x20; // One high-resolution light measurement, up to 180 ms.
        err = i2c_master_transmit(d->device, command, 1, I2C_TIMEOUT_MS);
        return err == ESP_OK ? converting(d, 185) : err;
    }
    if (d->type == SENSOR_SHT31) {
        command[0] = 0x24; // High repeatability without clock stretching.
        command[1] = 0;
    } else {
        uint8_t id;
        err = read_reg(d, 0xd0, &id, 1);
        if (err != ESP_OK) return err;
        if (id != (d->type == SENSOR_BME280 ? 0x60 : 0x58)) return ESP_ERR_INVALID_RESPONSE;
        if (d->type == SENSOR_BME280) {
            command[0] = 0xf2;
            command[1] = 1;
            err = i2c_master_transmit(d->device, command, 2, I2C_TIMEOUT_MS);
            if (err != ESP_OK) return err;
        }
        command[0] = 0xf4;
        command[1] = 0x25; // Forced mode, temperature and pressure oversampling x1.
    }
    err = i2c_master_transmit(d->device, command, 2, I2C_TIMEOUT_MS);
    return err == ESP_OK ? converting(d, 20) : err;
}

static esp_err_t finish_i2c(driver_t *d, float values[3])
{
    uint8_t data[8], trim[26], humid[7];
    if (d->type == SENSOR_BH1750 || d->type == SENSOR_SHT31) {
        bool light = d->type == SENSOR_BH1750;
        esp_err_t err = i2c_master_receive(d->device, data, light ? 2 : 6, I2C_TIMEOUT_MS);
        if (err != ESP_OK) return err;
        if (light) values[0] = (256 * data[0] + data[1]) / 1.2f;
        else if (!sensor_decode_sht31(data, values)) return ESP_ERR_INVALID_CRC;
        return ESP_OK;
    }
    // Read factory coefficients with the sample so a replaced device never
    // inherits stale calibration from the previous one.
    bool bme = d->type == SENSOR_BME280;
    esp_err_t err = read_reg(d, 0x88, trim, bme ? 26 : 24);
    if (err == ESP_OK && bme) err = read_reg(d, 0xe1, humid, 7);
    if (err == ESP_OK) err = read_reg(d, 0xf7, data, bme ? 8 : 6);
    if (err != ESP_OK) return err;
    return sensor_decode_bosch(bme, trim, humid, data, values) ? ESP_OK : ESP_ERR_INVALID_RESPONSE;
}

// Use a single transient RMT receiver even if several DHTs are configured.
// The peripheral timestamps the entire reply while Wi-Fi interrupts run.
static bool dht_done(rmt_channel_handle_t chan, const rmt_rx_done_event_data_t *event, void *ctx)
{
    BaseType_t wake = pdFALSE;
    xQueueSendFromISR(ctx, &event->num_symbols, &wake);
    return wake == pdTRUE;
}

static esp_err_t read_dht(driver_t *d, float values[3])
{
    static rmt_symbol_word_t symbols[SOC_RMT_MEM_WORDS_PER_CHANNEL];
    static StaticQueue_t queue;
    static size_t storage;
    QueueHandle_t done = xQueueCreateStatic(1, sizeof(size_t), (uint8_t *)&storage, &queue);
    const rmt_rx_channel_config_t config = {
        .gpio_num = d->pin, .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = 1000000, .mem_block_symbols = SOC_RMT_MEM_WORDS_PER_CHANNEL
    };
    rmt_channel_handle_t rx = NULL;
    esp_err_t err = rmt_new_rx_channel(&config, &rx);
    const rmt_rx_event_callbacks_t callbacks = {.on_recv_done = dht_done};
    if (err == ESP_OK) err = rmt_rx_register_event_callbacks(rx, &callbacks, done);
    if (err == ESP_OK) err = rmt_enable(rx);
    size_t count = 0;
    bool dht22 = d->type == SENSOR_DHT22;
    if (err == ESP_OK) {
        const rmt_receive_config_t timing = {.signal_range_min_ns = 1000, .signal_range_max_ns = 300000};
        gpio_set_level(d->pin, 0);
        if (dht22) esp_rom_delay_us(1100);
        else vTaskDelay(pdMS_TO_TICKS(20) + 1);
        err = rmt_receive(rx, symbols, sizeof(symbols), &timing);
        gpio_set_level(d->pin, 1);
        if (err == ESP_OK && !xQueueReceive(done, &count, pdMS_TO_TICKS(20))) err = ESP_ERR_TIMEOUT;
        rmt_disable(rx);
    }
    if (rx) rmt_del_channel(rx);
    vQueueDelete(done);
    if (err != ESP_OK) return err;
    uint16_t highs[2 * SOC_RMT_MEM_WORDS_PER_CHANNEL];
    unsigned n = 0;
    for (size_t i = 0; i < count; ++i) {
        rmt_symbol_word_t s = symbols[i];
        if (s.level0 && s.duration0) highs[n++] = s.duration0;
        if (s.level1 && s.duration1) highs[n++] = s.duration1;
    }
    return sensor_decode_dht(dht22, highs, n, values) ? ESP_OK : ESP_ERR_INVALID_CRC;
}

// One externally powered DS18B20 per pin. Mask interrupts only during the
// timing-sensitive part of each slot, never for a whole frame or conversion.
static portMUX_TYPE wire_lock = portMUX_INITIALIZER_UNLOCKED;

static bool wire_reset(unsigned pin)
{
    gpio_set_level(pin, 0);
    esp_rom_delay_us(500);
    portENTER_CRITICAL(&wire_lock);
    gpio_set_level(pin, 1);
    esp_rom_delay_us(68);
    bool present = !gpio_get_level(pin);
    portEXIT_CRITICAL(&wire_lock);
    esp_rom_delay_us(420);
    return present && gpio_get_level(pin);
}

static void wire_write(unsigned pin, uint8_t byte)
{
    for (unsigned i = 0; i < 8; ++i, byte >>= 1) {
        unsigned low = byte & 1 ? 5 : 63;
        portENTER_CRITICAL(&wire_lock);
        gpio_set_level(pin, 0);
        esp_rom_delay_us(low);
        gpio_set_level(pin, 1);
        portEXIT_CRITICAL(&wire_lock);
        esp_rom_delay_us(72 - low);
    }
}

static uint8_t wire_read(unsigned pin)
{
    uint8_t byte = 0;
    for (unsigned i = 0; i < 8; ++i) {
        portENTER_CRITICAL(&wire_lock);
        gpio_set_level(pin, 0);
        esp_rom_delay_us(2);
        gpio_set_level(pin, 1);
        esp_rom_delay_us(9);
        byte |= gpio_get_level(pin) << i;
        portEXIT_CRITICAL(&wire_lock);
        esp_rom_delay_us(60);
    }
    return byte;
}

static esp_err_t read_ds18b20(driver_t *d, bool ready, float values[3])
{
    if (!wire_reset(d->pin)) return ESP_ERR_NOT_FOUND;
    wire_write(d->pin, 0xcc); // Skip ROM.
    if (!ready) {
        wire_write(d->pin, 0x44);
        return converting(d, 750);
    }
    wire_write(d->pin, 0xbe);
    uint8_t scratch[9];
    for (unsigned i = 0; i < sizeof(scratch); ++i) scratch[i] = wire_read(d->pin);
    return sensor_decode_ds18b20(scratch, values) ? ESP_OK : ESP_ERR_INVALID_CRC;
}

esp_err_t sensor_driver_read(unsigned slot, const sensor_config_t *cfg, float values[3])
{
    if (!cfg->enabled || cfg->type == SENSOR_OUTPUT) return ESP_ERR_INVALID_ARG;
    driver_t *d = &drivers[slot];
    esp_err_t err = open_driver(d, cfg);
    if (err != ESP_OK) return err;
    if (d->ready_us > esp_timer_get_time()) return ESP_ERR_NOT_FINISHED;
    bool ready = d->ready_us != 0;
    d->ready_us = 0;
    if (d->device) return ready ? finish_i2c(d, values) : start_i2c(d, cfg->address);
    switch (d->type) {
    case SENSOR_DIGITAL:
    case SENSOR_PIR:
        values[0] = gpio_get_level(d->pin) ^ d->invert;
        return ESP_OK;
    case SENSOR_ANALOG:
    case SENSOR_SOIL: {
        int raw;
        err = adc_oneshot_read(adc, d->channel, &raw);
        // The ESP32-S2 oneshot driver uses 13 bits. Keep a single 12-bit scale.
        if (err == ESP_OK) values[0] = raw >> (SOC_ADC_RTC_MAX_BITWIDTH - 12);
        return err;
    }
    case SENSOR_DHT11:
    case SENSOR_DHT22:
        return read_dht(d, values);
    case SENSOR_DS18B20:
        return read_ds18b20(d, ready, values);
    default:
        return ESP_ERR_INVALID_ARG;
    }
}
