#include <stdio.h>
#include <stdbool.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_log.h"

#define PIR_PIN GPIO_NUM_27
#define RELAY_PIN GPIO_NUM_25
#define FAN_PIN GPIO_NUM_26
#define LDR_AO_CHANNEL ADC_CHANNEL_6  // GPIO34
#define LDR_DO_PIN GPIO_NUM_35
#define DAYLIGHT_THRESHOLD 2200
#define VACANCY_DELAY_MS 8000

static const char *TAG = "CampusWatt";

void app_main(void)
{
    gpio_config_t inputs = {
        .pin_bit_mask = (1ULL << PIR_PIN) | (1ULL << LDR_DO_PIN),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&inputs));

    gpio_config_t outputs = {
        .pin_bit_mask = (1ULL << RELAY_PIN) | (1ULL << FAN_PIN),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&outputs));

    adc_oneshot_unit_handle_t adc;
    adc_oneshot_unit_init_cfg_t adc_config = {
        .unit_id = ADC_UNIT_1,
        .ulp_mode = ADC_ULP_MODE_DISABLE,
    };
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&adc_config, &adc));
    adc_oneshot_chan_cfg_t channel_config = {
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    ESP_ERROR_CHECK(adc_oneshot_config_channel(adc, LDR_AO_CHANNEL, &channel_config));

    TickType_t last_motion = 0;
    bool has_seen_motion = false;
    bool relay_on = false;
    bool fan_on = false;
    ESP_LOGI(TAG, "Simulation ready. PIR=GPIO27, LDR AO=GPIO34, D0=GPIO35");

    while (true) {
        int light_raw = 0;
        ESP_ERROR_CHECK(adc_oneshot_read(adc, LDR_AO_CHANNEL, &light_raw));
        const bool motion = gpio_get_level(PIR_PIN);
        const bool daylight = light_raw >= DAYLIGHT_THRESHOLD;
        if (motion) {
            last_motion = xTaskGetTickCount();
            has_seen_motion = true;
        }

        const bool occupied = motion ||
            (has_seen_motion &&
             (xTaskGetTickCount() - last_motion) < pdMS_TO_TICKS(VACANCY_DELAY_MS));
        relay_on = occupied && !daylight;
        fan_on = occupied;

        // Wokwi relay is configured active-high (transistor="pnp").
        gpio_set_level(RELAY_PIN, relay_on);
        gpio_set_level(FAN_PIN, fan_on);

        ESP_LOGI(TAG, "PIR=%d LDR_AO=%d LDR_DO=%d occupied=%d daylight=%d lights=%d fan=%d",
                 motion, light_raw, gpio_get_level(LDR_DO_PIN),
                 occupied, daylight, relay_on, fan_on);
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}
