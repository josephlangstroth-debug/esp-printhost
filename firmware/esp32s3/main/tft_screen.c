// Native 320x240 IPS Color Klipper Dashboard + FT6336G Capacitive Touch UI
// Target hardware: Freenove FNK0104B / LCDWIKI ES3C28P (ESP32-S3 2.8" Display)
//   ILI9341V SPI2: MOSI=11, SCLK=12, MISO=13, CS=10, DC=46, BL=45 (Active HIGH)
//   FT6336G  I2C1: SDA=16, SCL=15, INT=17, RST=18 (Addr 0x38)

#include "tft_screen.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/spi_master.h"
#include "driver/temperature_sensor.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "sf.h"

static const char *TAG = "tft_ui";

#define TFT_W 320
#define TFT_H 240
#define STRIP_ROWS 20

#define PIN_TFT_MOSI 11
#define PIN_TFT_SCLK 12
#define PIN_TFT_MISO 13
#define PIN_TFT_CS   10
#define PIN_TFT_DC   46
#define PIN_TFT_BL   45

#define PIN_TP_SDA   16
#define PIN_TP_SCL   15
#define PIN_TP_INT   17
#define PIN_TP_RST   18
#define FT6336_ADDR  0x38

// RGB565 helper (byte-swapped for big-endian SPI transmission to ILI9341)
static inline uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b)
{
    uint16_t v = ((uint16_t)(r & 0xF8) << 8) | ((uint16_t)(g & 0xFC) << 3) | (b >> 3);
    return __builtin_bswap16(v);
}

#define COL_BG        rgb565(16, 20, 28)
#define COL_HEADER    rgb565(28, 35, 49)
#define COL_CARD      rgb565(24, 31, 44)
#define COL_BORDER    rgb565(58, 72, 98)
#define COL_WHITE     rgb565(242, 245, 250)
#define COL_MUTED     rgb565(145, 160, 185)
#define COL_GREEN     rgb565(34, 197, 94)
#define COL_RED       rgb565(225, 45, 57)
#define COL_AMBER     rgb565(245, 158, 11)
#define COL_CYAN      rgb565(34, 211, 238)
#define COL_BLUE      rgb565(59, 130, 246)
#define COL_BTN       rgb565(38, 49, 68)
#define COL_BTN_ACT   rgb565(80, 130, 220)
#define COL_ESTOP     rgb565(190, 28, 38)

// Standard 5x7 ASCII font (0x20 .. 0x7E)
static const uint8_t FONT5X7[95][5] = {
    {0x00,0x00,0x00,0x00,0x00},{0x00,0x00,0x5F,0x00,0x00},{0x00,0x07,0x00,0x07,0x00},{0x14,0x7F,0x14,0x7F,0x14},
    {0x24,0x2A,0x7F,0x2A,0x12},{0x23,0x13,0x08,0x64,0x62},{0x36,0x49,0x55,0x22,0x50},{0x00,0x05,0x03,0x00,0x00},
    {0x00,0x1C,0x22,0x41,0x00},{0x00,0x41,0x22,0x1C,0x00},{0x14,0x08,0x3E,0x08,0x14},{0x08,0x08,0x3E,0x08,0x08},
    {0x00,0x50,0x30,0x00,0x00},{0x08,0x08,0x08,0x08,0x08},{0x00,0x60,0x60,0x00,0x00},{0x20,0x10,0x08,0x04,0x02},
    {0x3E,0x51,0x49,0x45,0x3E},{0x00,0x42,0x7F,0x40,0x00},{0x42,0x61,0x51,0x49,0x46},{0x21,0x41,0x45,0x4B,0x31},
    {0x18,0x14,0x12,0x7F,0x10},{0x27,0x45,0x45,0x45,0x39},{0x3C,0x4A,0x49,0x49,0x30},{0x01,0x71,0x09,0x05,0x03},
    {0x36,0x49,0x49,0x49,0x36},{0x06,0x49,0x49,0x29,0x1E},{0x00,0x36,0x36,0x00,0x00},{0x00,0x56,0x36,0x00,0x00},
    {0x08,0x14,0x22,0x41,0x00},{0x14,0x14,0x14,0x14,0x14},{0x00,0x41,0x22,0x14,0x08},{0x02,0x01,0x51,0x09,0x06},
    {0x32,0x49,0x79,0x41,0x3E},{0x7E,0x11,0x11,0x11,0x7E},{0x7F,0x49,0x49,0x49,0x36},{0x3E,0x41,0x41,0x41,0x22},
    {0x7F,0x41,0x41,0x22,0x1C},{0x7F,0x49,0x49,0x49,0x41},{0x7F,0x09,0x09,0x09,0x01},{0x3E,0x41,0x49,0x49,0x7A},
    {0x7F,0x08,0x08,0x08,0x7F},{0x00,0x41,0x7F,0x41,0x00},{0x20,0x40,0x41,0x3F,0x01},{0x7F,0x08,0x14,0x22,0x41},
    {0x7F,0x40,0x40,0x40,0x40},{0x7F,0x02,0x0C,0x02,0x7F},{0x7F,0x04,0x08,0x10,0x7F},{0x3E,0x41,0x41,0x41,0x3E},
    {0x7F,0x09,0x09,0x09,0x06},{0x3E,0x41,0x51,0x21,0x5E},{0x7F,0x09,0x19,0x29,0x46},{0x46,0x49,0x49,0x49,0x31},
    {0x01,0x01,0x7F,0x01,0x01},{0x3F,0x40,0x40,0x40,0x3F},{0x1F,0x20,0x40,0x20,0x1F},{0x3F,0x40,0x38,0x40,0x3F},
    {0x63,0x14,0x08,0x14,0x63},{0x07,0x08,0x70,0x08,0x07},{0x61,0x51,0x49,0x45,0x43},{0x00,0x7F,0x41,0x41,0x00},
    {0x02,0x04,0x08,0x10,0x20},{0x00,0x41,0x41,0x7F,0x00},{0x04,0x02,0x01,0x02,0x04},{0x40,0x40,0x40,0x40,0x40},
    {0x00,0x01,0x02,0x04,0x00},{0x20,0x54,0x54,0x54,0x78},{0x7F,0x48,0x44,0x44,0x38},{0x38,0x44,0x44,0x44,0x20},
    {0x38,0x44,0x44,0x48,0x7F},{0x38,0x54,0x54,0x54,0x18},{0x08,0x7E,0x09,0x01,0x02},{0x0C,0x52,0x52,0x52,0x3E},
    {0x7F,0x08,0x04,0x04,0x78},{0x00,0x44,0x7D,0x40,0x00},{0x20,0x40,0x44,0x3D,0x00},{0x7F,0x10,0x28,0x44,0x00},
    {0x00,0x41,0x7F,0x40,0x00},{0x7C,0x04,0x18,0x04,0x78},{0x7C,0x08,0x04,0x04,0x78},{0x38,0x44,0x44,0x44,0x38},
    {0x7C,0x14,0x14,0x14,0x08},{0x08,0x14,0x14,0x18,0x7C},{0x7C,0x08,0x04,0x04,0x08},{0x48,0x54,0x54,0x54,0x20},
    {0x04,0x3F,0x44,0x40,0x20},{0x3C,0x40,0x40,0x20,0x7C},{0x1C,0x20,0x40,0x20,0x1C},{0x3C,0x40,0x30,0x40,0x3C},
    {0x44,0x28,0x10,0x28,0x44},{0x0C,0x50,0x50,0x50,0x3C},{0x44,0x64,0x54,0x4C,0x44},{0x00,0x08,0x36,0x41,0x00},
    {0x00,0x00,0x7F,0x00,0x00},{0x00,0x41,0x36,0x08,0x00},{0x10,0x08,0x08,0x10,0x08}
};

static spi_device_handle_t s_tft_spi = NULL;
static i2c_master_dev_handle_t s_tp_dev = NULL;
static temperature_sensor_handle_t s_tsens = NULL;
static uint16_t *s_fb = NULL;
static uint16_t *s_dma_buf = NULL;
static sf_settings_t s_tft_cfg;
static volatile float s_esp_temp_c = 0.0f;
static volatile float s_esp_peak_c = 0.0f;
static volatile bool s_have_esp_temp = false;

static void esp_temp_init(void)
{
    temperature_sensor_config_t tcfg = TEMPERATURE_SENSOR_CONFIG_DEFAULT(10, 80);
    if (temperature_sensor_install(&tcfg, &s_tsens) == ESP_OK &&
        temperature_sensor_enable(s_tsens) == ESP_OK) {
        float t = 0.0f;
        if (temperature_sensor_get_celsius(s_tsens, &t) == ESP_OK) {
            s_esp_temp_c = t;
            s_esp_peak_c = t;
            s_have_esp_temp = true;
            ESP_LOGW(TAG, "ESP32-S3 internal temperature sensor initialized: %.1f C", t);
        }
    } else {
        ESP_LOGW(TAG, "ESP32-S3 internal temperature sensor init failed");
    }
}

bool sf_esp_temp_get(float *temp_c, float *peak_c)
{
    if (!s_have_esp_temp) return false;
    if (temp_c) *temp_c = s_esp_temp_c;
    if (peak_c) *peak_c = s_esp_peak_c;
    return true;
}

static void tft_cmd(uint8_t cmd)
{
    gpio_set_level(PIN_TFT_DC, 0);
    spi_transaction_t t = {
        .flags = SPI_TRANS_USE_TXDATA,
        .length = 8,
        .tx_data = {cmd, 0, 0, 0},
    };
    spi_device_polling_transmit(s_tft_spi, &t);
}

static void tft_data(const uint8_t *d, size_t len)
{
    if (!len) return;
    gpio_set_level(PIN_TFT_DC, 1);
    spi_transaction_t t = {
        .length = len * 8,
        .tx_buffer = d,
    };
    spi_device_polling_transmit(s_tft_spi, &t);
}

static void tft_cmd_data(uint8_t cmd, const uint8_t *d, size_t len)
{
    tft_cmd(cmd);
    if (len) tft_data(d, len);
}

static bool tft_hw_init(void)
{
    gpio_reset_pin(PIN_TFT_DC);
    gpio_set_direction(PIN_TFT_DC, GPIO_MODE_OUTPUT);
    gpio_set_level(PIN_TFT_DC, 1);

    gpio_reset_pin(PIN_TFT_BL);
    gpio_set_direction(PIN_TFT_BL, GPIO_MODE_OUTPUT);
    gpio_set_level(PIN_TFT_BL, 0);

    spi_bus_config_t buscfg = {
        .mosi_io_num = PIN_TFT_MOSI,
        .miso_io_num = PIN_TFT_MISO,
        .sclk_io_num = PIN_TFT_SCLK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = TFT_W * STRIP_ROWS * 2 + 8,
    };
    esp_err_t err = spi_bus_initialize(SPI2_HOST, &buscfg, SPI_DMA_CH_AUTO);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "SPI2 bus init failed: %s", esp_err_to_name(err));
        return false;
    }

    spi_device_interface_config_t devcfg = {
        .clock_speed_hz = 40 * 1000 * 1000,
        .mode = 0,
        .spics_io_num = PIN_TFT_CS,
        .queue_size = 2,
    };
    if (spi_bus_add_device(SPI2_HOST, &devcfg, &s_tft_spi) != ESP_OK) {
        ESP_LOGE(TAG, "Failed to add ILI9341 SPI device");
        return false;
    }

    // ILI9341V IPS initialization sequence (320x240 landscape)
    tft_cmd(0x01); // SWRESET
    vTaskDelay(pdMS_TO_TICKS(120));

    tft_cmd_data(0xCF, (const uint8_t[]){0x00, 0xC1, 0x30}, 3);
    tft_cmd_data(0xED, (const uint8_t[]){0x64, 0x03, 0x12, 0x81}, 4);
    tft_cmd_data(0xE8, (const uint8_t[]){0x85, 0x00, 0x78}, 3);
    tft_cmd_data(0xCB, (const uint8_t[]){0x39, 0x2C, 0x00, 0x34, 0x02}, 5);
    tft_cmd_data(0xF7, (const uint8_t[]){0x20}, 1);
    tft_cmd_data(0xEA, (const uint8_t[]){0x00, 0x00}, 2);
    tft_cmd_data(0xC0, (const uint8_t[]){0x23}, 1);
    tft_cmd_data(0xC1, (const uint8_t[]){0x10}, 1);
    tft_cmd_data(0xC5, (const uint8_t[]){0x3E, 0x28}, 2);
    tft_cmd_data(0xC7, (const uint8_t[]){0x86}, 1);
    tft_cmd_data(0x36, (const uint8_t[]){0x28}, 1); // MADCTL: MV | BGR (320x240 landscape)
    tft_cmd_data(0x3A, (const uint8_t[]){0x55}, 1); // 16-bit RGB565
    tft_cmd_data(0xB1, (const uint8_t[]){0x00, 0x18}, 2);
    tft_cmd_data(0xB6, (const uint8_t[]){0x08, 0x82, 0x27}, 3);
    tft_cmd(0x21); // INVON (IPS panel on ES3C28P / FNK0104B)
    tft_cmd(0x11); // SLPOUT
    vTaskDelay(pdMS_TO_TICKS(120));
    tft_cmd(0x29); // DISPON
    vTaskDelay(pdMS_TO_TICKS(20));

    gpio_set_level(PIN_TFT_BL, 1); // Backlight ON
    return true;
}

static void tp_hw_init(void)
{
    gpio_reset_pin(PIN_TP_RST);
    gpio_set_direction(PIN_TP_RST, GPIO_MODE_OUTPUT);
    gpio_set_level(PIN_TP_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(15));
    gpio_set_level(PIN_TP_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(50));

    gpio_reset_pin(PIN_TP_INT);
    gpio_set_direction(PIN_TP_INT, GPIO_MODE_INPUT);

    i2c_master_bus_config_t bcfg = {
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .i2c_port = I2C_NUM_1,
        .scl_io_num = PIN_TP_SCL,
        .sda_io_num = PIN_TP_SDA,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    i2c_master_bus_handle_t bus = NULL;
    if (i2c_new_master_bus(&bcfg, &bus) != ESP_OK) {
        ESP_LOGW(TAG, "FT6336 I2C bus init skipped");
        return;
    }
    i2c_device_config_t dcfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = FT6336_ADDR,
        .scl_speed_hz = 400000,
    };
    if (i2c_master_bus_add_device(bus, &dcfg, &s_tp_dev) == ESP_OK) {
        uint8_t reg = 0xA8, id = 0;
        if (i2c_master_transmit_receive(s_tp_dev, &reg, 1, &id, 1, 50) == ESP_OK) {
            ESP_LOGW(TAG, "FT6336G capacitive touch detected (vendor 0x%02X)", id);
        }
    }
}

static bool tp_read(int *lx, int *ly)
{
    if (!s_tp_dev) return false;
    uint8_t reg = 0x02, d[5] = {0};
    if (i2c_master_transmit_receive(s_tp_dev, &reg, 1, d, 5, 20) != ESP_OK)
        return false;
    uint8_t pts = d[0] & 0x0F;
    if (pts == 0 || pts > 2)
        return false;
    int rx = ((d[1] & 0x0F) << 8) | d[2]; // 0..239 portrait X
    int ry = ((d[3] & 0x0F) << 8) | d[4]; // 0..319 portrait Y
    // Map portrait (240x320) to MADCTL=0x28 landscape (320x240)
    int x = ry;
    int y = (TFT_H - 1) - rx;
    if (x < 0) x = 0;
    if (x >= TFT_W) x = TFT_W - 1;
    if (y < 0) y = 0;
    if (y >= TFT_H) y = TFT_H - 1;
    *lx = x;
    *ly = y;
    return true;
}

static void tft_flush(void)
{
    uint8_t caset[4] = {0, 0, (TFT_W - 1) >> 8, (TFT_W - 1) & 0xFF};
    uint8_t paset[4] = {0, 0, (TFT_H - 1) >> 8, (TFT_H - 1) & 0xFF};
    tft_cmd_data(0x2A, caset, 4);
    tft_cmd_data(0x2B, paset, 4);
    tft_cmd(0x2C);
    gpio_set_level(PIN_TFT_DC, 1);

    for (int y = 0; y < TFT_H; y += STRIP_ROWS) {
        int rows = (y + STRIP_ROWS <= TFT_H) ? STRIP_ROWS : (TFT_H - y);
        size_t bytes = (size_t)(TFT_W * rows * 2);
        memcpy(s_dma_buf, &s_fb[y * TFT_W], bytes);
        spi_transaction_t t = {
            .length = bytes * 8,
            .tx_buffer = s_dma_buf,
        };
        spi_device_polling_transmit(s_tft_spi, &t);
    }
}

static void fb_rect(int x, int y, int w, int h, uint16_t col)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > TFT_W) w = TFT_W - x;
    if (y + h > TFT_H) h = TFT_H - y;
    if (w <= 0 || h <= 0) return;
    for (int r = y; r < y + h; r++) {
        uint16_t *row = &s_fb[r * TFT_W + x];
        for (int c = 0; c < w; c++) row[c] = col;
    }
}

static void fb_box(int x, int y, int w, int h, uint16_t fill, uint16_t border)
{
    fb_rect(x, y, w, h, fill);
    fb_rect(x, y, w, 1, border);
    fb_rect(x, y + h - 1, w, 1, border);
    fb_rect(x, y, 1, h, border);
    fb_rect(x + w - 1, y, 1, h, border);
}

static void fb_char(int x, int y, char ch, uint16_t col, int scale)
{
    if (ch < 0x20 || ch > 0x7E) ch = '?';
    const uint8_t *g = FONT5X7[(int)ch - 0x20];
    for (int cx = 0; cx < 5; cx++) {
        uint8_t bits = g[cx];
        for (int cy = 0; cy < 7; cy++) {
            if (bits & (1u << cy)) {
                fb_rect(x + cx * scale, y + cy * scale, scale, scale, col);
            }
        }
    }
}

static void fb_text(int x, int y, const char *s, uint16_t col, int scale)
{
    int step = 6 * scale;
    for (; *s; s++, x += step) {
        if (x + 5 * scale > TFT_W) break;
        fb_char(x, y, *s, col, scale);
    }
}

typedef struct {
    int x, y, w, h;
    const char *label;
    const char *gcode;
    bool danger;
} touch_btn_t;

static const touch_btn_t BUTTONS[6] = {
    {  6, 166, 100, 33, "HOME G28", "G28",                   false },
    {110, 166, 100, 33, "LOAD FIL", "LOAD_FILAMENT",         false },
    {214, 166, 100, 33, "UNLOAD",   "UNLOAD_FILAMENT",       false },
    {  6, 203, 100, 33, "BED MESH", "BED_MESH_CALIBRATE",    false },
    {110, 203, 100, 33, "RESTART",  "FIRMWARE_RESTART",      false },
    {214, 203, 100, 33, "E-STOP!",  "M112",                  true  },
};

static void extract_pos_homed(const char *mj, float pos[4], char *homed, size_t hn)
{
    pos[0] = pos[1] = pos[2] = pos[3] = 0.0f;
    strlcpy(homed, "none", hn);
    if (!mj) return;
    const char *p = strstr(mj, "\"pos\":[");
    if (p) {
        sscanf(p + 7, "%f,%f,%f,%f", &pos[0], &pos[1], &pos[2], &pos[3]);
    }
    const char *h = strstr(mj, "\"homed\":\"");
    if (h) {
        h += 9;
        size_t i = 0;
        while (h[i] && h[i] != '"' && i + 1 < hn) {
            homed[i] = h[i];
            i++;
        }
        homed[i] = 0;
        if (i == 0) strlcpy(homed, "none", hn);
    }
}

static void tft_task(void *arg)
{
    (void)arg;
    esp_temp_init();
    s_fb = (uint16_t *)heap_caps_malloc(TFT_W * TFT_H * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!s_fb) s_fb = (uint16_t *)malloc(TFT_W * TFT_H * sizeof(uint16_t));
    s_dma_buf = (uint16_t *)heap_caps_malloc(TFT_W * STRIP_ROWS * sizeof(uint16_t), MALLOC_CAP_DMA);
    if (!s_fb || !s_dma_buf || !tft_hw_init()) {
        ESP_LOGE(TAG, "2.8in TFT init failed (fb=%p dma=%p)", s_fb, s_dma_buf);
        vTaskDelete(NULL);
        return;
    }
    tp_hw_init();
    ESP_LOGW(TAG, "2.8in ILI9341V 320x240 Klipper Touchscreen Dashboard started");

    static sf_link_info_t li;
    static sf_display_t dp;
    static char last_cmd_status[80] = "Touch a button or open Web UI on LAN";
    static char line1[256], line2[256];
    int active_btn = -1;
    uint32_t last_touch_ms = 0;
    uint32_t last_tsens_ms = 0;
    int last_tx = -1, last_ty = -1;

    for (;;) {
        uint32_t now_ms = (uint32_t)(esp_timer_get_time() / 1000);
        if (s_tsens && (now_ms - last_tsens_ms >= 500 || !s_have_esp_temp)) {
            last_tsens_ms = now_ms;
            float t = 0.0f;
            if (temperature_sensor_get_celsius(s_tsens, &t) == ESP_OK) {
                s_esp_temp_c = t;
                if (!s_have_esp_temp || t > s_esp_peak_c) s_esp_peak_c = t;
                s_have_esp_temp = true;
            }
        }

        // Poll capacitive touch
        int tx = 0, ty = 0;
        if (tp_read(&tx, &ty)) {
            last_tx = tx;
            last_ty = ty;
            if (now_ms - last_touch_ms > 350) {
                for (int i = 0; i < 6; i++) {
                    if (tx >= BUTTONS[i].x && tx < BUTTONS[i].x + BUTTONS[i].w &&
                        ty >= BUTTONS[i].y && ty < BUTTONS[i].y + BUTTONS[i].h) {
                        active_btn = i;
                        last_touch_ms = now_ms;
                        char rep[128] = "";
                        sf_console(BUTTONS[i].gcode, rep, sizeof(rep), 4000);
                        for (char *c = rep; *c; c++) {
                            if (*c == '\n' || *c == '\r') { *c = ' '; }
                        }
                        snprintf(last_cmd_status, sizeof(last_cmd_status), "%.22s -> %.34s", BUTTONS[i].gcode, rep);
                        break;
                    }
                }
            }
        } else if (now_ms - last_touch_ms > 200) {
            active_btn = -1;
            last_tx = -1;
        }

        sf_link_get(&li);
        sf_display_get(&dp);
        char *mj = sf_machine_json_dup();
        float pos[4];
        char homed[16];
        extract_pos_homed(mj, pos, homed, sizeof(homed));
        free(mj);

        float esp_c = s_esp_temp_c;
        float esp_pk = s_esp_peak_c;
        uint16_t tcol = (esp_c >= 75.0f) ? COL_RED : (esp_c >= 60.0f) ? COL_AMBER : COL_GREEN;

        // Background + RatOS V-Minion Header with live ESP32-S3 Temperature
        fb_rect(0, 0, TFT_W, TFT_H, COL_BG);
        fb_rect(0, 0, TFT_W, 28, COL_HEADER);
        fb_rect(0, 28, TFT_W, 1, COL_GREEN);
        fb_text(8, 7, "RATOS", COL_GREEN, 2);
        fb_text(78, 10, "ESP", COL_MUTED, 1);
        if (s_have_esp_temp) {
            snprintf(line1, sizeof(line1), "%.1fC", (double)esp_c);
        } else {
            snprintf(line1, sizeof(line1), "--.-C");
        }
        fb_text(100, 7, line1, tcol, 2);

        // Status badge
        const char *badge = (s_tft_cfg.link_enabled == 0) ? "LINK OFF" : "WAIT SKR2";
        uint16_t bcol = COL_AMBER;
        if (li.state == SF_LINK_OK) {
            if (li.shutdown || strcmp(dp.state, "shutdown") == 0) {
                badge = "SHUTDOWN";
                bcol = COL_RED;
            } else if (!li.cfg_ok) {
                badge = "CFG ERR";
                bcol = COL_RED;
            } else if (dp.activity[0]) {
                badge = dp.activity;
                bcol = COL_AMBER;
            } else if (strcmp(dp.state, "printing") == 0) {
                badge = "PRINTING";
                bcol = COL_BLUE;
            } else {
                badge = "V-MINION";
                bcol = COL_GREEN;
            }
        }
        int bw = (int)strlen(badge) * 6 + 12;
        fb_rect(TFT_W - bw - 6, 5, bw, 18, bcol);
        fb_text(TFT_W - bw, 10, badge, COL_BG, 1);

        // Card 1: RatRig V-Minion (BTT SKR 2) & Motion / Heater Temps (y=32..92)
        fb_box(6, 32, 308, 60, COL_CARD, COL_BORDER);
        if (li.state == SF_LINK_OK) {
            snprintf(line1, sizeof(line1), "X:%6.1f  Y:%6.1f  Z:%6.2f  Hm:%-4.4s", pos[0], pos[1], pos[2], homed);
            fb_text(14, 39, line1, COL_WHITE, 1);
            if (dp.have_ext || dp.have_bed) {
                snprintf(line2, sizeof(line2), "Nozzle:%5.1f/%3.0fC  Bed:%5.1f/%3.0fC  %3d%%",
                         dp.ext_temp, dp.ext_target, dp.bed_temp, dp.bed_target, (int)(dp.progress * 100.0f));
                fb_text(14, 54, line2, COL_AMBER, 1);
            } else {
                snprintf(line2, sizeof(line2), "E:%6.1f  MCU: %.16s  Job:%3d%%",
                         pos[3], li.mcu[0] ? li.mcu : "skr2", (int)(dp.progress * 100.0f));
                fb_text(14, 54, line2, COL_CYAN, 1);
            }
            snprintf(line1, sizeof(line1), "Clk: %u Hz  RTT: %.2f ms  CRC err: %u",
                     (unsigned)li.clk_hz, (double)li.rtt_ms, (unsigned)li.crc_errors);
            fb_text(14, 69, line1, COL_MUTED, 1);
        } else {
            snprintf(line1, sizeof(line1), "V-Minion (BTT SKR 2): %.14s (#%u)",
                     sf_link_state_name(li.state), (unsigned)li.attempts);
            fb_text(14, 39, line1, COL_AMBER, 1);
            snprintf(line2, sizeof(line2), "SKR2 TFT: PA9->GPIO%d  PA10->GPIO%d",
                     s_tft_cfg.uart_rx, s_tft_cfg.uart_tx);
            fb_text(14, 54, line2, COL_CYAN, 1);
            snprintf(line1, sizeof(line1), "%.48s",
                     li.last_error[0] ? li.last_error : "250000 baud | LGX Lite + SuperPINDA (^PE4)");
            fb_text(14, 69, line1, COL_MUTED, 1);
        }

        // Card 2: Home Network Web UI + ESP32-S3 Die Temperature (y=96..161)
        fb_box(6, 96, 308, 65, COL_CARD, COL_BORDER);
        const char *ip = sf_sta_ip();
        if (ip[0]) {
            snprintf(line1, sizeof(line1), "Web UI: http://%.28s/", ip);
            fb_text(14, 103, line1, COL_GREEN, 1);
            snprintf(line2, sizeof(line2), "WiFi: %.18s (OK)  AP: 192.168.4.1", s_tft_cfg.sta_ssid);
            fb_text(14, 117, line2, COL_WHITE, 1);
        } else if (s_tft_cfg.sta_ssid[0]) {
            snprintf(line1, sizeof(line1), "Home WiFi \"%.16s\": %.22s", s_tft_cfg.sta_ssid, sf_sta_state());
            fb_text(14, 103, line1, COL_AMBER, 1);
            snprintf(line2, sizeof(line2), "Fallback AP: %.18s (192.168.4.1)", sf_ap_ssid());
            fb_text(14, 117, line2, COL_MUTED, 1);
        } else {
            snprintf(line1, sizeof(line1), "AP: %.20s (pw: %.16s)", sf_ap_ssid(), CONFIG_SKIPPER_AP_PASSWORD);
            fb_text(14, 103, line1, COL_GREEN, 1);
            fb_text(14, 117, "Web UI: http://192.168.4.1/", COL_WHITE, 1);
        }

        snprintf(line1, sizeof(line1), "ESP32 Temp: %.1f C (peak %.1f C)  RAM:%uMB",
                 (double)esp_c, (double)esp_pk, (unsigned)(sf_psram_bytes() >> 20));
        fb_text(14, 132, line1, tcol, 1);
        fb_text(14, 146, last_cmd_status, COL_MUTED, 1);

        // Touch Buttons (y=166..236)
        for (int i = 0; i < 6; i++) {
            uint16_t fill = (active_btn == i) ? COL_BTN_ACT : (BUTTONS[i].danger ? COL_ESTOP : COL_BTN);
            fb_box(BUTTONS[i].x, BUTTONS[i].y, BUTTONS[i].w, BUTTONS[i].h, fill, COL_BORDER);
            int tw = (int)strlen(BUTTONS[i].label) * 6;
            int tx0 = BUTTONS[i].x + (BUTTONS[i].w - tw) / 2;
            int ty0 = BUTTONS[i].y + (BUTTONS[i].h - 7) / 2;
            fb_text(tx0, ty0, BUTTONS[i].label, COL_WHITE, 1);
        }

        if (last_tx >= 0 && last_ty >= 0) {
            fb_rect(last_tx - 2, last_ty - 2, 5, 5, COL_CYAN);
        }

        tft_flush();
        vTaskDelay(pdMS_TO_TICKS(120));
    }
}

void sf_tft_start(const sf_settings_t *s)
{
    if (s) s_tft_cfg = *s;
    xTaskCreatePinnedToCore(tft_task, "tft_ui", 6144, NULL, 2, NULL, 0);
}
