// ESP32-S3 In-Memory StreamBuffer Console + On-Chip Klipper MCU Runner
// Bridges the on-chip Klipper Host (Core 0/1) directly to the Klipper C MCU (Core 1)
// with microsecond wakeup and non-rebooting soft reset support.
//
// Copyright (C) 2017-2021  Kevin O'Connor <kevin@koconnor.net>
// Copyright (C) 2024  Nikhil Robinson <nikhil@techprogeny.com>
// Derived from Klipper's src/linux/console.c (Kevin O'Connor) by way of the board/console.c of
// github.com/nikhil-robinson/klipper_esp32 (Nikhil Robinson), and rewritten here for the on-chip host.
//
// This file may be distributed under the terms of the GNU GPLv3 license.

#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/stream_buffer.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_timer.h"

#include "autoconf.h"
#include "klipper_mcu.h"
#include "board/irq.h"
#include "board/misc.h"
#include "command.h"
#include "board/internal.h"
#include "board/serial_irq.h"
#include "sched.h"

static const char *TAG = "klipper_mcu";

#define STREAM_CAP 4096

static StreamBufferHandle_t s_host_to_mcu = NULL;
static StreamBufferHandle_t s_mcu_to_host = NULL;
static volatile uint8_t s_started = 0;
static volatile uint8_t console_active = 0;
static volatile uint8_t tx_pending = 0;
static volatile int64_t s_reset_at_us = 0;

extern void klipper_mcu_wake(void);
extern void ctr_run_shutdownfuncs(void);
extern void klipper_basecmd_soft_reset(void);
extern void klipper_sched_soft_reset(void);
extern void klipper_command_reset_seq(void);
extern void klipper_serial_reset_buffers(void);
extern void klipper_pwm_reset(void);

DECL_CONSTANT_STR("MCU", "esp32s3");

void report_errno(char *where, int rc) { (void)where; (void)rc; }
int  set_non_blocking(int fd)          { (void)fd; return 0; }
int  set_close_on_exec(int fd)         { (void)fd; return 0; }

void klipper_request_soft_reset(void)
{
    // Wait 30 ms for any burst of blind_reset() frames from the host to finish arriving,
    // then reset MCU state cleanly in-memory without rebooting Wi-Fi or the host.
    s_reset_at_us = esp_timer_get_time() + 30000;
    sched_wake_tasks();
    klipper_mcu_wake();
}

void command_config_reset(uint32_t *args)
{
    (void)args;
    if (!sched_is_shutdown())
        shutdown("config_reset only available when shutdown");
    klipper_request_soft_reset();
}
DECL_COMMAND_FLAGS(command_config_reset, HF_IN_SHUTDOWN, "config_reset");

size_t klipper_mcu_host_write(const uint8_t *buf, size_t len)
{
    if (!s_host_to_mcu || !buf || !len)
        return 0;
    size_t sent = xStreamBufferSend(s_host_to_mcu, buf, len, pdMS_TO_TICKS(50));
    if (sent > 0) {
        sched_wake_tasks();
        klipper_mcu_wake();
    }
    return sent;
}

size_t klipper_mcu_host_read(uint8_t *buf, size_t maxlen, uint32_t timeout_ms)
{
    if (!s_mcu_to_host || !buf || !maxlen)
        return 0;
    TickType_t ticks = timeout_ms ? pdMS_TO_TICKS(timeout_ms) : 0;
    if (timeout_ms && ticks == 0)
        ticks = 1;
    return xStreamBufferReceive(s_mcu_to_host, buf, maxlen, ticks);
}

void klipper_mcu_host_flush(void)
{
    if (s_mcu_to_host)
        xStreamBufferReset(s_mcu_to_host);
}

static int console_read(uint8_t *buf, int maxlen)
{
    if (!s_host_to_mcu)
        return 0;
    return (int)xStreamBufferReceive(s_host_to_mcu, buf, (size_t)maxlen, 0);
}

static int console_write(const uint8_t *buf, int len)
{
    if (!s_mcu_to_host || len <= 0)
        return 0;
    return (int)xStreamBufferSend(s_mcu_to_host, buf, (size_t)len, pdMS_TO_TICKS(20));
}

int console_setup(char *name)
{
    (void)name;
    console_active = 1;
    tx_pending = 0;
    ESP_LOGI(TAG, "On-chip Klipper MCU stream console ready");
    return 0;
}

void console_init(void)
{
    console_setup("internal");
}
DECL_INIT(console_init);

void serial_enable_tx_irq(void)
{
    tx_pending = 1;
    sched_wake_tasks();
}

static void perform_soft_reset(void)
{
    s_reset_at_us = 0;
    if (s_host_to_mcu)
        xStreamBufferReset(s_host_to_mcu);
    if (s_mcu_to_host)
        xStreamBufferReset(s_mcu_to_host);

    irq_disable();
    ctr_run_shutdownfuncs();
    klipper_pwm_reset();
    klipper_basecmd_soft_reset();
    klipper_sched_soft_reset();
    klipper_command_reset_seq();
    klipper_serial_reset_buffers();
    tx_pending = 0;
    irq_enable();

    ESP_LOGI(TAG, "On-chip Klipper MCU soft-reset complete");
    sendf("starting");
}

void console_io_task(void)
{
    if (!console_active)
        return;

    if (s_reset_at_us) {
        if (esp_timer_get_time() >= s_reset_at_us) {
            perform_soft_reset();
            return;
        }
        // Keep waking until the 30 ms blind_reset drain window completes
        sched_wake_tasks();
    }

    uint8_t rxbuf[256];
    int n = console_read(rxbuf, sizeof(rxbuf));
    for (int i = 0; i < n; i++)
        serial_rx_byte(rxbuf[i]);
    if (s_host_to_mcu && !xStreamBufferIsEmpty(s_host_to_mcu))
        sched_wake_tasks();

    if (tx_pending) {
        tx_pending = 0;
        uint8_t txbuf[MESSAGE_MAX];
        int len = 0;
        uint8_t b;
        while (len < (int)sizeof(txbuf) && serial_get_tx_byte(&b) >= 0)
            txbuf[len++] = b;
        if (len > 0)
            console_write(txbuf, len);
        if (serial_get_tx_byte(&b) >= 0) {
            tx_pending = 1;
            sched_wake_tasks();
        }
    }
}
DECL_TASK(console_io_task);

void console_shutdown(void) {}
DECL_SHUTDOWN(console_shutdown);

void console_sleep(void)
{
    if (!console_active)
        vTaskDelay(pdMS_TO_TICKS(10));
}

static void klipper_mcu_task(void *arg)
{
    (void)arg;
    console_setup("internal");
    sched_main();
    vTaskDelete(NULL);
}

void klipper_mcu_start(void)
{
    if (s_started)
        return;
    s_host_to_mcu = xStreamBufferCreate(STREAM_CAP, 1);
    s_mcu_to_host = xStreamBufferCreate(STREAM_CAP, 1);
    s_started = 1;
#if CONFIG_FREERTOS_UNICORE
    xTaskCreate(klipper_mcu_task, "klipper_mcu", 16384, NULL, 22, NULL);
#else
    xTaskCreatePinnedToCore(klipper_mcu_task, "klipper_mcu", 16384, NULL, 22, NULL, 1);
#endif
    ESP_LOGW(TAG, "Started on-chip Klipper MCU task (Core 1, 1 MHz GPTimer)");
}
