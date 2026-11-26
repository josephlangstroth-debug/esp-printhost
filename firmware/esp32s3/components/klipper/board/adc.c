// ESP32-S3 ADC1 support (GPIO1..GPIO10; ADC2 is avoided because Wi-Fi uses it)
#include "gpio.h"
#include "klipper_mcu.h"
#include "misc.h"
#include "command.h"
#include "sched.h"
#include "internal.h"

DECL_CONSTANT("ADC_MAX", 4095);

typedef struct {
    adc_unit_t unit;
    adc_channel_t channel;
    gpio_num_t pin;
} adc_mapping_t;

static const adc_mapping_t adc_lookup[] = {
    {ADC_UNIT_1, ADC_CHANNEL_0, GPIO_NUM_1},
    {ADC_UNIT_1, ADC_CHANNEL_1, GPIO_NUM_2},
    {ADC_UNIT_1, ADC_CHANNEL_2, GPIO_NUM_3},
    {ADC_UNIT_1, ADC_CHANNEL_3, GPIO_NUM_4},
    {ADC_UNIT_1, ADC_CHANNEL_4, GPIO_NUM_5},
    {ADC_UNIT_1, ADC_CHANNEL_5, GPIO_NUM_6},
    {ADC_UNIT_1, ADC_CHANNEL_6, GPIO_NUM_7},
    {ADC_UNIT_1, ADC_CHANNEL_7, GPIO_NUM_8},
    {ADC_UNIT_1, ADC_CHANNEL_8, GPIO_NUM_9},
    {ADC_UNIT_1, ADC_CHANNEL_9, GPIO_NUM_10},
};

static adc_oneshot_unit_handle_t s_adc1_handle = NULL;

void *klipper_shared_adc1_handle(void)
{
    if (!s_adc1_handle) {
        adc_oneshot_unit_init_cfg_t init_cfg = {.unit_id = ADC_UNIT_1};
        if (adc_oneshot_new_unit(&init_cfg, &s_adc1_handle) != ESP_OK)
            s_adc1_handle = NULL;
    }
    return s_adc1_handle;
}

static const adc_mapping_t *adc_search(uint32_t pin)
{
    for (size_t i = 0; i < (sizeof(adc_lookup) / sizeof(adc_lookup[0])); i++) {
        if ((uint32_t)adc_lookup[i].pin == pin)
            return &adc_lookup[i];
    }
    return NULL;
}

struct gpio_adc gpio_adc_setup(uint32_t pin)
{
    const adc_mapping_t *adc = adc_search(pin);
    if (!adc)
        shutdown("Not a valid ESP32-S3 ADC1 pin (use gpio1..gpio10)");

    adc_oneshot_unit_handle_t h = (adc_oneshot_unit_handle_t)klipper_shared_adc1_handle();
    if (!h)
        shutdown("Failed to initialize ADC1 unit");

    adc_oneshot_chan_cfg_t config = {
        .bitwidth = ADC_BITWIDTH_DEFAULT,
        .atten = ADC_ATTEN_DB_12,
    };
    if (adc_oneshot_config_channel(h, adc->channel, &config) != ESP_OK)
        shutdown("Failed to configure ADC1 channel");

    return (struct gpio_adc){.handle = h, .chan = adc->channel};
}

uint32_t gpio_adc_sample(struct gpio_adc g)
{
    (void)g;
    return 0;
}

uint16_t gpio_adc_read(struct gpio_adc g)
{
    int adc_raw = 0;
    if (adc_oneshot_read(g.handle, g.chan, &adc_raw) != ESP_OK) {
        try_shutdown("Error on analog read");
        return 0;
    }
    return (uint16_t)adc_raw;
}

void gpio_adc_cancel_sample(struct gpio_adc g)
{
    (void)g;
}
