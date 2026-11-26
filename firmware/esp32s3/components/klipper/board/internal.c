// ESP32 internal commands (in-memory soft reset for single-chip Host+MCU mode)
#include "internal.h"
#include "autoconf.h"
#include "irq.h"
#include "command.h"

extern void klipper_request_soft_reset(void);

void command_reset(uint32_t *args)
{
    (void)args;
    klipper_request_soft_reset();
}
DECL_COMMAND_FLAGS(command_reset, HF_IN_SHUTDOWN, "reset");

void bootloader_request(void)
{
    klipper_request_soft_reset();
}
