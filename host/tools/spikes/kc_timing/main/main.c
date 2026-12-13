/* SPDX-License-Identifier: GPL-3.0-only
 * ESP32-S3 image of the P10 chip check: replays the one KCP1 pack embedded as scenario.kcp1 (contract 4.9) through driver_core.c with the
 * soft-double counters of wrap_counters.c, and reports on the console (UART, captured by run_qemu.sh):
 *   KC_P10_START scenario=<id> pack_bytes=<n>
 *   (the digest, rets, errorf lines of kcp_run)
 *   KC_P10_RESULTS rc=<n>            run_qemu.sh's done pattern
 *   KC_P10_STACK hwm_bytes=<n>       uxTaskGetStackHighWaterMark(NULL): the minimum FREE stack of app_main in bytes (xtensa
 *                                    portSTACK_TYPE is uint8_t in ESP-IDF 5.4.1, so the value is already bytes), used = 8192 - n
 *   KC_P10_PROBE start / trdispatch probe ok   (Q14, after the results so that a crash of the probe cannot hide them)
 *   KC_P10_HEAP internal_min_free=<n> spiram_min_free=<n> spiram_total=<n>   the lowest free heap bytes of the run (internal RAM, PSRAM), before the
 *                                    probe, and the PSRAM heap size (0 = no PSRAM: kc_p10_cluster.sh run fails the image; CONFIG_SPIRAM_USE_MALLOC puts malloc above
 *                                    16384 bytes there, QEMU 9.2.2 with -m 8M and an octal ssi_psram)
 *   KC_P10_DONE rc=<n>               the replay's rc, or the probe's when the replay returned 0 */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "driver_core.h"
#include "esp_heap_caps.h"

extern const uint8_t scenario_start[] asm("_binary_scenario_kcp1_start");
extern const uint8_t scenario_end[] asm("_binary_scenario_kcp1_end");

void app_main(void) {
    const size_t n = (size_t)(scenario_end - scenario_start);
    const kcp_hooks_t hooks = {kcp_ops_read};

    printf("KC_P10_START scenario=%s pack_bytes=%lu\n", KC_P10_SCENARIO, (unsigned long)n);
    fflush(stdout);
    int rc = kcp_run(scenario_start, n, KC_P10_SCENARIO, &hooks);
    printf("KC_P10_RESULTS rc=%d\n", rc);
    printf("KC_P10_STACK hwm_bytes=%lu\n", (unsigned long)uxTaskGetStackHighWaterMark(NULL));
    printf("KC_P10_HEAP internal_min_free=%lu spiram_min_free=%lu spiram_total=%lu\n", (unsigned long)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
           (unsigned long)heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM), (unsigned long)heap_caps_get_total_size(MALLOC_CAP_SPIRAM));
    printf("KC_P10_PROBE start\n");
    fflush(stdout);
    int prc = kcp_trdispatch_probe();
    printf("KC_P10_DONE rc=%d\n", rc ? rc : prc);
    fflush(stdout);
    for (;;) vTaskDelay(pdMS_TO_TICKS(1000));
}
