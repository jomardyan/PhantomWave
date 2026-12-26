#include "ttgo_panel.h"

#include <string.h>

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_attr.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_st7789.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

enum { WIDTH = 240, HEIGHT = 135, DMA_ROWS = 5, BACKLIGHT = 4 };

static esp_lcd_panel_handle_t panel;
static SemaphoreHandle_t done;
static bool pending, lit;
// Keep the only in-flight payload alive even if the worker times out.
static DMA_ATTR uint16_t strip[WIDTH * DMA_ROWS];

static bool IRAM_ATTR transfer_done(esp_lcd_panel_io_handle_t io,
                                    esp_lcd_panel_io_event_data_t *event, void *ctx)
{
    BaseType_t wake = pdFALSE;
    xSemaphoreGiveFromISR((SemaphoreHandle_t)ctx, &wake);
    // IDF 5.5's SPI panel IO ignores the callback's return value.
    if (wake) portYIELD_FROM_ISR();
    return false;
}

esp_err_t ttgo_panel_init(void)
{
    if (panel) return ESP_OK;
    const gpio_config_t light = {
        .pin_bit_mask = 1ULL << BACKLIGHT, .mode = GPIO_MODE_OUTPUT
    };
    esp_err_t err = gpio_config(&light);
    if (err == ESP_OK) err = gpio_set_level(BACKLIGHT, 0);
    if (err != ESP_OK) return err;

    const spi_bus_config_t bus = {
        .mosi_io_num = 19, .sclk_io_num = 18, .miso_io_num = -1,
        .quadwp_io_num = -1, .quadhd_io_num = -1, .max_transfer_sz = sizeof(strip)
    };
    err = spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO);
    if (err != ESP_OK) return err;

    done = xSemaphoreCreateBinary();
    esp_lcd_panel_io_handle_t io = NULL;
    const esp_lcd_panel_io_spi_config_t spi = {
        .cs_gpio_num = 5, .dc_gpio_num = 16, .spi_mode = 0, .pclk_hz = 40000000,
        .lcd_cmd_bits = 8, .lcd_param_bits = 8, .trans_queue_depth = 1,
        .on_color_trans_done = transfer_done, .user_ctx = done
    };
    const esp_lcd_panel_dev_config_t lcd = {
        .reset_gpio_num = 23, .bits_per_pixel = 16,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_BGR, .data_endian = LCD_RGB_DATA_ENDIAN_LITTLE
    };
    err = done ? esp_lcd_new_panel_io_spi(SPI2_HOST, &spi, &io) : ESP_ERR_NO_MEM;
    if (err == ESP_OK) err = esp_lcd_new_panel_st7789(io, &lcd, &panel);
    if (err == ESP_OK) err = esp_lcd_panel_reset(panel);
    if (err == ESP_OK) err = esp_lcd_panel_init(panel);
    // Match LilyGO's LCMCTRL setting, which pairs with the BGR bit in MADCTL.
    const uint8_t lcmctrl = 0x0c;
    if (err == ESP_OK) err = esp_lcd_panel_io_tx_param(io, 0xc0, &lcmctrl, 1);
    if (err == ESP_OK) err = esp_lcd_panel_invert_color(panel, true);
    // USB on the left. The glass occupies only part of the controller RAM.
    if (err == ESP_OK) err = esp_lcd_panel_swap_xy(panel, true);
    if (err == ESP_OK) err = esp_lcd_panel_mirror(panel, false, true);
    if (err == ESP_OK) err = esp_lcd_panel_set_gap(panel, 40, 52);
    if (err == ESP_OK) err = esp_lcd_panel_disp_on_off(panel, true);
    if (err != ESP_OK) {
        // No asynchronous transfers are started during initialization.
        if (panel) esp_lcd_panel_del(panel);
        panel = NULL;
        if (io) esp_lcd_panel_io_del(io);
        if (done) vSemaphoreDelete(done);
        done = NULL;
        spi_bus_free(SPI2_HOST);
    }
    return err;
}

esp_err_t ttgo_panel_blank(void)
{
    if (!panel) return ESP_ERR_INVALID_STATE;
    if (!lit) return ESP_OK;
    esp_err_t err = gpio_set_level(BACKLIGHT, 0);
    // The last strip of a fresh frame turns it back on. Never light an old PIN.
    if (err == ESP_OK) lit = false;
    return err;
}

esp_err_t ttgo_panel_draw(int y, int rows, const uint16_t *pixels)
{
    if (!pixels || rows < 1 || rows > 15 || y < 0 || y > HEIGHT - rows)
        return ESP_ERR_INVALID_ARG;
    if (!panel) return ESP_ERR_INVALID_STATE;
    // After a timeout, wait for the late completion before reusing strip.
    if (pending && xSemaphoreTake(done, 0) != pdTRUE) return ESP_ERR_TIMEOUT;
    pending = false;
    while (rows > 0) {
        int n = rows < DMA_ROWS ? rows : DMA_ROWS;
        memcpy(strip, pixels, n * WIDTH * sizeof(*pixels));
        esp_err_t err = esp_lcd_panel_draw_bitmap(panel, 0, y, WIDTH, y + n, strip);
        if (err != ESP_OK) return err;
        if (xSemaphoreTake(done, pdMS_TO_TICKS(100)) != pdTRUE) {
            pending = true;
            return ESP_ERR_TIMEOUT;
        }
        pixels += n * WIDTH;
        y += n;
        rows -= n;
    }
    if (!lit && y == HEIGHT) {
        esp_err_t err = gpio_set_level(BACKLIGHT, 1);
        if (err != ESP_OK) return err;
        lit = true;
    }
    return ESP_OK;
}
