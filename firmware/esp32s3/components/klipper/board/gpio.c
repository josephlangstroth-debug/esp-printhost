// GPIO functions on ESP32-S3 with IO_MUX pad selection and USB/Flash/PSRAM safety guards
#include "gpio.h"
#include "irq.h"
#include "command.h"
#include "esp_log.h"
#include "esp_rom_gpio.h"
#include "hal/gpio_ll.h"
#include "sched.h"
#include "soc/gpio_num.h"
#include "soc/gpio_struct.h"

// Standard Klipper lowercase pin names: gpio0 .. gpio48
DECL_ENUMERATION_RANGE("pin", "gpio0", 0, GPIO_NUM_MAX);

static gpio_dev_t *hw = &GPIO;
static struct gpio_line gpio_lines[GPIO_NUM_MAX];

static int esp32s3_pin_reserved(uint32_t pin)
{
    // GPIO19/20 = USB; GPIO26..37 = Flash/PSRAM; GPIO10..13,45,46 = 2.8" TFT; GPIO15..18 = Touch
    if (pin == 19 || pin == 20 || (pin >= 26 && pin <= 37))
        return 1;
    if (pin == 10 || pin == 11 || pin == 12 || pin == 13 || pin == 45 || pin == 46)
        return 1;
    if (pin >= 15 && pin <= 18)
        return 1;
    return 0;
}

struct gpio_out gpio_out_setup(uint32_t gpio_num, uint32_t val)
{
    if (gpio_num >= GPIO_NUM_MAX || esp32s3_pin_reserved(gpio_num))
        shutdown("GPIO invalid or reserved for USB/Flash/PSRAM");

    esp_rom_gpio_pad_select_gpio(gpio_num);
    struct gpio_line *line = &gpio_lines[gpio_num];
    line->pin = gpio_num;
    line->state = !!val;
    struct gpio_out g = {.line = line};
    gpio_ll_input_disable(hw, gpio_num);
    gpio_ll_output_enable(hw, gpio_num);
    gpio_out_write(g, val);
    return g;
}

void gpio_out_reset(struct gpio_out g, uint32_t val)
{
    gpio_out_setup(g.line->pin, val);
}

void gpio_out_toggle_noirq(struct gpio_out g)
{
    gpio_ll_set_level(hw, g.line->pin, !g.line->state);
    g.line->state ^= 1;
}

void gpio_out_toggle(struct gpio_out g)
{
    irqstatus_t flag = irq_save();
    gpio_out_toggle_noirq(g);
    irq_restore(flag);
}

void gpio_out_write(struct gpio_out g, uint32_t val)
{
    irqstatus_t flag = irq_save();
    gpio_ll_set_level(hw, g.line->pin, val);
    g.line->state = !!val;
    irq_restore(flag);
}

struct gpio_in gpio_in_setup(uint8_t pin, int8_t pull_up)
{
    if (pin >= GPIO_NUM_MAX || esp32s3_pin_reserved(pin))
        shutdown("GPIO invalid or reserved for USB/Flash/PSRAM");

    esp_rom_gpio_pad_select_gpio(pin);
    struct gpio_in g = {.pin = pin};
    gpio_ll_output_disable(hw, pin);
    gpio_ll_input_enable(hw, pin);
    if (pull_up > 0) {
        gpio_ll_pullup_en(hw, pin);
        gpio_ll_pulldown_dis(hw, pin);
    } else if (pull_up < 0) {
        gpio_ll_pullup_dis(hw, pin);
        gpio_ll_pulldown_en(hw, pin);
    } else {
        gpio_ll_pullup_dis(hw, pin);
        gpio_ll_pulldown_dis(hw, pin);
    }
    return g;
}

void gpio_in_reset(struct gpio_in g, int8_t pull_up)
{
    gpio_in_setup(g.pin, pull_up);
}

uint8_t gpio_in_read(struct gpio_in g)
{
    return gpio_ll_get_level(hw, g.pin);
}
