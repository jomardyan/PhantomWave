#include "radar_led.h"
#include "sdkconfig.h"

#if CONFIG_IDF_TARGET_ESP32S3
#include "driver/rmt_tx.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"

typedef struct { uint8_t r, g, b; } rgb_t;

typedef struct {
    detector_reading_t reading;
    uint64_t updated, test_until;
    unsigned feedback;
    uint32_t generation;
    uint8_t pin, brightness;
} led_input_t;

// No driver calls, delays, or NVS operations in the sensor's critical section.
static portMUX_TYPE guard = portMUX_INITIALIZER_UNLOCKED;
static led_input_t input = {.pin = 48, .brightness = 25};
static radar_led_status_t output = {.supported = true, .mode = "unavailable"};
static bool running;

static uint64_t now_ms(void)
{
    return esp_timer_get_time() / 1000;
}

static bool valid(int pin, int brightness)
{
    return (pin == 48 || pin == 38) && brightness >= 0 && brightness <= 100;
}

static rgb_t heat_color(unsigned heat)
{
    static const rgb_t stops[] = {
        {41,121,255}, {0,206,209}, {56,232,115}, {255,174,50}, {255,56,78}
    };
    if (heat >= 100) return stops[4];
    unsigned n = heat / 25, b = heat % 25, a = 25 - b;
    rgb_t lo = stops[n], hi = stops[n + 1];
    return (rgb_t){
        (a * lo.r + b * hi.r + 12) / 25,
        (a * lo.g + b * hi.g + 12) / 25,
        (a * lo.b + b * hi.b + 12) / 25
    };
}

// Average six strongest bands, so one bad carrier cannot saturate the LED.
static unsigned band_heat(const detector_reading_t *r)
{
    uint8_t top[6] = {0};
    for (unsigned i = 0; i < DETECTOR_BANDS; ++i) {
        uint8_t v = r->bands[i];
        for (unsigned j = 0; j < 6 && v; ++j) {
            if (v <= top[j]) continue;
            uint8_t swap = top[j];
            top[j] = v;
            v = swap;
        }
    }
    unsigned sum = 0;
    for (unsigned i = 0; i < 6; ++i) sum += top[i];
    return (sum + 3) / 6;
}

// The RMT driver uses the payload asynchronously. It stays allocated until
// the transfer has completed or the channel is stopped on error.
static rmt_channel_handle_t channel;
static rmt_encoder_handle_t encoder;
static uint8_t payload[3];

static void release_driver(void)
{
    if (channel) {
        rmt_disable(channel);
        rmt_del_channel(channel);
        channel = NULL;
    }
    if (encoder) {
        rmt_del_encoder(encoder);
        encoder = NULL;
    }
}

static bool open_driver(uint8_t pin)
{
    const rmt_tx_channel_config_t tx = {
        .gpio_num = pin, .clk_src = RMT_CLK_SRC_DEFAULT, .resolution_hz = 20000000,
        .mem_block_symbols = 48, .trans_queue_depth = 1
    };
    // At 50 ns per tick, WS2812 bits last 1.25 us with 350 / 700 ns high.
    const rmt_bytes_encoder_config_t bits = {
        .bit0 = {.level0 = 1, .duration0 = 7, .level1 = 0, .duration1 = 18},
        .bit1 = {.level0 = 1, .duration0 = 14, .level1 = 0, .duration1 = 11},
        .flags.msb_first = 1
    };
    if (rmt_new_tx_channel(&tx, &channel) != ESP_OK) return false;
    if (rmt_new_bytes_encoder(&bits, &encoder) != ESP_OK || rmt_enable(channel) != ESP_OK) {
        rmt_del_channel(channel);
        channel = NULL;
        release_driver();
        return false;
    }
    return true;
}

static bool transmit(rgb_t color, unsigned brightness)
{
    payload[0] = (color.g * brightness + 50) / 100;
    payload[1] = (color.r * brightness + 50) / 100;
    payload[2] = (color.b * brightness + 50) / 100;
    const rmt_transmit_config_t tx = {.flags.queue_nonblocking = 1};
    return rmt_transmit(channel, encoder, payload, sizeof(payload), &tx) == ESP_OK &&
           rmt_tx_wait_all_done(channel, 60) == ESP_OK;
}

static void led_worker(void *arg)
{
    uint8_t pin = 0;
    uint64_t retry_at = 0;
    float smoothed = 0;
    for (;;) {
        portENTER_CRITICAL(&guard);
        led_input_t in = input;
        portEXIT_CRITICAL(&guard);
        uint64_t now = now_ms();
        if (pin != in.pin) {
            if (channel) {
                transmit((rgb_t){0}, 0);  // Clear the addressable pixel before changing pins.
                vTaskDelay(pdMS_TO_TICKS(20));
                release_driver();
            }
            pin = in.pin;
            retry_at = 0;
        }
        const detector_reading_t *r = &in.reading;
        bool online = now - in.updated <= 1500 && r->online && !r->gap_reset;
        if (online && r->calibrated) {
            float target = band_heat(r);
            smoothed += (target - smoothed) * (target > smoothed ? 0.48f : 0.16f);
        } else smoothed = 0;
        radar_led_status_t s = {.supported = true, .pin = pin, .brightness = in.brightness,
                                .heat = (uint8_t)(smoothed + 0.5f)};
        rgb_t color = {0};
        unsigned level = in.brightness;
        if (in.test_until > now) {
            static const rgb_t test[] = {{255,0,0}, {0,255,0}, {0,0,255}};
            s.mode = "test";
            s.testing = true;
            color = test[(4500 - (in.test_until - now)) / 1500];
            level = !level ? 25 : level < 20 ? 20 : level;
        } else if (!level) {
            s.mode = "off";
        } else if (!online || !r->calibrated) {
            s.mode = online ? "calibration" : "no_signal";
            color = online ? (rgb_t){164,94,255} : (rgb_t){255,151,35};
            unsigned ramp = now % 2000;
            if (ramp > 1000) ramp = 2000 - ramp;
            unsigned pulse = online ? 24 + ramp * 76 / 1000 : 7 + ramp * 20 / 1000;
            level = (level * pulse + 99) / 100;
        } else if (in.feedback != LIGHT_NORMAL) {
            s.mode = in.feedback == LIGHT_GESTURE ? "gesture" : "stealth";
            switch (in.feedback) {
            case LIGHT_GESTURE: color = (rgb_t){140,255,255}; break;
            case LIGHT_GREEN: color = (rgb_t){0,255,54}; break;
            case LIGHT_YELLOW: color = (rgb_t){255,195,0}; break;
            case LIGHT_RED: color = (rgb_t){255,8,2}; break;
            default: color = (rgb_t){55,110,255}; break;
            }
        } else {
            s.mode = "heatmap";
            color = heat_color(s.heat);
        }
        if (!channel && now >= retry_at && !open_driver(pin)) retry_at = now + 3000;
        if (channel) {
            s.ok = transmit(color, level);
            if (!s.ok) {
                release_driver();
                retry_at = now + 3000;
            }
        }
        if (s.ok) {
            s.red = color.r;
            s.green = color.g;
            s.blue = color.b;
        } else {
            s.mode = "unavailable";
            s.testing = false;
        }
        portENTER_CRITICAL(&guard);
        if (in.generation == input.generation) output = s;
        portEXIT_CRITICAL(&guard);
        // RMT's idle level is low. The delay also provides the WS2812 latch interval.
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

void radar_led_init(void)
{
    nvs_handle_t config;
    if (nvs_open("radar", NVS_READONLY, &config) == ESP_OK) {
        uint16_t value;
        if (nvs_get_u16(config, "led", &value) == ESP_OK && valid(value >> 8, value & 255)) {
            input.pin = value >> 8;
            input.brightness = value & 255;
        }
        nvs_close(config);
    }
    output.pin = input.pin;
    output.brightness = input.brightness;
    running = xTaskCreate(led_worker, "radar_led", 3584, NULL, 2, NULL) == pdPASS;
}

void radar_led_update(const detector_reading_t *reading)
{
    uint64_t now = now_ms();
    portENTER_CRITICAL(&guard);
    input.reading = *reading;
    input.updated = now;
    portEXIT_CRITICAL(&guard);
}

void radar_led_feedback(unsigned mode)
{
    portENTER_CRITICAL(&guard);
    input.feedback = mode;
    portEXIT_CRITICAL(&guard);
}

esp_err_t radar_led_configure(int pin, int brightness)
{
    if (!valid(pin, brightness)) return ESP_ERR_INVALID_ARG;
    if (!running) return ESP_ERR_INVALID_STATE;
    nvs_handle_t config;
    esp_err_t err = nvs_open("radar", NVS_READWRITE, &config);
    if (err != ESP_OK) return err;
    err = nvs_set_u16(config, "led", (uint16_t)((pin << 8) | brightness));
    if (err == ESP_OK) err = nvs_commit(config);
    nvs_close(config);
    if (err == ESP_OK) {
        portENTER_CRITICAL(&guard);
        input.pin = pin;
        input.brightness = brightness;
        input.test_until = 0;
        ++input.generation;
        portEXIT_CRITICAL(&guard);
    }
    return err;
}

esp_err_t radar_led_test(void)
{
    if (!running) return ESP_ERR_INVALID_STATE;
    uint64_t now = now_ms();
    portENTER_CRITICAL(&guard);
    input.test_until = now + 4500;
    ++input.generation;
    portEXIT_CRITICAL(&guard);
    return ESP_OK;
}

radar_led_status_t radar_led_status(void)
{
    portENTER_CRITICAL(&guard);
    radar_led_status_t s = output;
    portEXIT_CRITICAL(&guard);
    return s;
}

#else
// Only the S3 build drives GPIO48 or GPIO38. Leave other board pins untouched.
void radar_led_init(void) {}
void radar_led_update(const detector_reading_t *reading) { (void)reading; }
void radar_led_feedback(unsigned mode) { (void)mode; }
esp_err_t radar_led_configure(int pin, int brightness)
{
    (void)pin;
    (void)brightness;
    return ESP_ERR_NOT_SUPPORTED;
}
esp_err_t radar_led_test(void) { return ESP_ERR_NOT_SUPPORTED; }
radar_led_status_t radar_led_status(void)
{
    return (radar_led_status_t){.mode = "unavailable"};
}
#endif
