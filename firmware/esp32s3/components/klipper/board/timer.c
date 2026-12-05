// ESP32 timer support - robust implementation based on Linux reference
//
// Copyright (C) 2017-2021  Kevin O'Connor <kevin@koconnor.net>
// Copyright (C) 2024  Nikhil Robinson <nikhil@techprogeny.com>
//
// This file may be distributed under the terms of the GNU GPLv3 license.

#include "autoconf.h"        // CONFIG_CLOCK_FREQ  
#include "board/irq.h"       // irq_disable
#include "board/misc.h"      // timer_read_time
#include "board/timer_irq.h" // timer_dispatch_many
#include "command.h"         // DECL_SHUTDOWN
#include "driver/gptimer.h"
#include "esp_log.h"
#include "esp_task_wdt.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "sched.h" // DECL_INIT
#include <stdio.h>

// Timer resolution: 1MHz = 1µs per tick
#define TIMER_FREQ 1000000

// Default clock frequency if not defined in config
#ifndef CONFIG_CLOCK_FREQ
#define CONFIG_CLOCK_FREQ TIMER_FREQ
#endif

static const char* TAG = "timer";

static gptimer_handle_t gptimer = NULL;
static portMUX_TYPE timer_spinlock = portMUX_INITIALIZER_UNLOCKED;
static TaskHandle_t klipper_task = NULL;
static volatile uint8_t s_irq_disabled = 0;

// Timer state tracking
static struct {
    volatile uint8_t must_dispatch;
    uint32_t next_wake_time;
} TimerInfo;

// Return the current time (in absolute clock ticks).
// The hardware counter is 64-bit; we return the lower 32 bits which
// wrap every ~71 minutes.  timer_is_before() handles the wrap correctly.
uint32_t timer_read_time(void) {
    uint64_t count = 0;
    gptimer_get_raw_count(gptimer, &count);
    return (uint32_t)count;
}

// Set timer for next interrupt using signed 32-bit modular delta from current hw count.
// Never wraps +2^32 ticks (+71 min) into the future if 'next' is already due.
void timer_set(uint32_t next) {
    bool immediate = false;
    portENTER_CRITICAL(&timer_spinlock);

    uint64_t hw = 0;
    gptimer_get_raw_count(gptimer, &hw);
    int32_t diff = (int32_t)(next - (uint32_t)hw);
    uint64_t target;
    if (diff <= 5) {
        target = hw + 5;
        TimerInfo.must_dispatch = 1;
        immediate = true;
    } else {
        target = hw + (uint64_t)(uint32_t)diff;
    }

    gptimer_alarm_config_t alarm_config = {
        .alarm_count = target,
        .reload_count = 0,
        .flags.auto_reload_on_alarm = false
    };

    gptimer_set_alarm_action(gptimer, &alarm_config);
    TimerInfo.next_wake_time = next;

    portEXIT_CRITICAL(&timer_spinlock);

    if (immediate && klipper_task)
        xTaskNotifyGive(klipper_task);
}

// Activate timer dispatch as soon as possible
void timer_kick(void) { 
    uint32_t now = timer_read_time();
    timer_set(now + timer_from_us(50)); // 50µs from now
}

/****************************************************************
 * Setup and irqs
 ****************************************************************/

static bool IRAM_ATTR timer_irq_handler(
    gptimer_handle_t timer, const gptimer_alarm_event_data_t *edata,
    void *user_data) {

    BaseType_t high_task_awoken = pdFALSE;

    // Signal that timer dispatch is needed.
    // Do NOT call gptimer_stop() here: stopping the timer freezes the hardware
    // counter, making timer_read_time() return stale values until the next
    // timer_set() call.  With auto_reload_on_alarm=false the alarm fires once
    // and will not re-trigger on its own.
    TimerInfo.must_dispatch = 1;

    // Wake the Klipper task so irq_wait() returns immediately instead of
    // waiting for the full sleep timeout.
    if (klipper_task)
        vTaskNotifyGiveFromISR(klipper_task, &high_task_awoken);

    return (high_task_awoken == pdTRUE);
}

void timer_init(void) {
    ESP_LOGI(TAG, "Initializing timer with frequency %d Hz", CONFIG_CLOCK_FREQ);

    // Capture the handle of the task that calls timer_init() (the Klipper main
    // task) so the ISR can send it a direct-to-task notification.
    klipper_task = xTaskGetCurrentTaskHandle();

    portENTER_CRITICAL(&timer_spinlock);
    
    gptimer_config_t timer_config = {
        .clk_src = GPTIMER_CLK_SRC_DEFAULT,
        .direction = GPTIMER_COUNT_UP,
        .resolution_hz = TIMER_FREQ, // 1MHz, 1 tick=1µs
    };
    ESP_ERROR_CHECK(gptimer_new_timer(&timer_config, &gptimer));

    gptimer_event_callbacks_t cbs = {
        .on_alarm = timer_irq_handler,
    };
    ESP_ERROR_CHECK(gptimer_register_event_callbacks(gptimer, &cbs, NULL));

    ESP_ERROR_CHECK(gptimer_enable(gptimer));

    // Initialize timer state
    TimerInfo.must_dispatch = 0;
    TimerInfo.next_wake_time = 0;

    portEXIT_CRITICAL(&timer_spinlock);

    // Start the counter running once; alarm target is updated via timer_set()
    // without ever stopping/starting the timer again.
    timer_kick();
    ESP_ERROR_CHECK(gptimer_start(gptimer));
    
    ESP_LOGI(TAG, "Timer initialized successfully");
}
DECL_INIT(timer_init);

// Robust timer dispatch function based on Linux implementation
void timer_dispatch() {
    portENTER_CRITICAL(&timer_spinlock);
    
    if (!TimerInfo.must_dispatch) {
        portEXIT_CRITICAL(&timer_spinlock);
        return;
    }
        
    TimerInfo.must_dispatch = 0;
    
    portEXIT_CRITICAL(&timer_spinlock);
    
    // Use the generic timer dispatch function
    uint32_t next = timer_dispatch_many();
    
    // Schedule next timer
    timer_set(next);
}

/****************************************************************
 * Interrupt wrappers - ESP32 specific implementations
 ****************************************************************/

// Task-level timer-dispatch gating (matching Klipper's src/linux/timer.c model:
// timer_irq_handler only sets must_dispatch + notifies klipper_task, while all
// Klipper timer callbacks execute synchronously on klipper_task).
void irq_disable(void) {
    s_irq_disabled = 1;
}

void irq_enable(void) {
    s_irq_disabled = 0;
}

irqstatus_t irq_save(void) {
    irqstatus_t prev = !s_irq_disabled;
    s_irq_disabled = 1;
    return prev;
}

void irq_restore(irqstatus_t flag) {
    if (flag)
        s_irq_disabled = 0;
}

void klipper_mcu_wake(void) {
    if (klipper_task)
        xTaskNotifyGive(klipper_task);
}

void irq_wait(void) {
    s_irq_disabled = 0;
    if (!TimerInfo.must_dispatch && !sched_tasks_busy()) {
        TickType_t wait_ticks = pdMS_TO_TICKS(10);
        if (wait_ticks == 0)
            wait_ticks = 1;
        ulTaskNotifyTake(pdTRUE, wait_ticks);
    }
    timer_dispatch();
    s_irq_disabled = 1;
}

void irq_poll(void) {
    if (!s_irq_disabled && TimerInfo.must_dispatch)
        timer_dispatch();
}
DECL_TASK(irq_poll);

void clear_active_irq(void) {
    portENTER_CRITICAL(&timer_spinlock);
    TimerInfo.must_dispatch = 0;
    portEXIT_CRITICAL(&timer_spinlock);
}
DECL_SHUTDOWN(clear_active_irq);