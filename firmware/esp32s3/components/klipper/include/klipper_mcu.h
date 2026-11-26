#pragma once
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void klipper_mcu_start(void);
size_t klipper_mcu_host_write(const uint8_t *buf, size_t len);
size_t klipper_mcu_host_read(uint8_t *buf, size_t maxlen, uint32_t timeout_ms);
void klipper_mcu_host_flush(void);
void *klipper_shared_adc1_handle(void);

#ifdef __cplusplus
}
#endif
