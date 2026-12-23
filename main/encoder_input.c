/****************************************************************************
 * External quadrature encoder input (PCNT), see encoder_input.h.
 ****************************************************************************/
#include "encoder_input.h"
#include "driver/gpio.h"
#include "driver/pulse_cnt.h"
#include "esp_log.h"

#define TAG "encoder_input"

#define ENCODER_COUNT_LIMIT 32767
#define ENCODER_GLITCH_NS 1000

static pcnt_unit_handle_t s_unit;
static bool s_ready;

esp_err_t encoder_input_init(void)
{
    if (s_ready) {
        return ESP_OK;
    }

    // Input-only pins, no internal pull (the board has external 2K2 pull-ups).
    gpio_config_t io = {
        .pin_bit_mask = (1ULL << ENCODER_INPUT_PIN_A) | (1ULL << ENCODER_INPUT_PIN_B),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    esp_err_t err = gpio_config(&io);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "gpio_config failed: %s", esp_err_to_name(err));
        return err;
    }

    pcnt_unit_config_t ucfg = {
        .high_limit = ENCODER_COUNT_LIMIT,
        .low_limit = -ENCODER_COUNT_LIMIT - 1,
    };
    pcnt_unit_handle_t unit = NULL;
    err = pcnt_new_unit(&ucfg, &unit);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "pcnt_new_unit failed: %s", esp_err_to_name(err));
        return err;
    }

    pcnt_glitch_filter_config_t filter = {.max_glitch_ns = ENCODER_GLITCH_NS};
    err = pcnt_unit_set_glitch_filter(unit, &filter);

    // X4 decoding: each channel uses one signal as the edge and the other as the level.
    pcnt_chan_config_t cfg_a = {.edge_gpio_num = ENCODER_INPUT_PIN_A, .level_gpio_num = ENCODER_INPUT_PIN_B};
    pcnt_chan_config_t cfg_b = {.edge_gpio_num = ENCODER_INPUT_PIN_B, .level_gpio_num = ENCODER_INPUT_PIN_A};
    pcnt_channel_handle_t chan_a = NULL;
    pcnt_channel_handle_t chan_b = NULL;
    if (err == ESP_OK) {
        err = pcnt_new_channel(unit, &cfg_a, &chan_a);
    }
    if (err == ESP_OK) {
        err = pcnt_new_channel(unit, &cfg_b, &chan_b);
    }
    if (err == ESP_OK) {
        err = pcnt_channel_set_edge_action(chan_a, PCNT_CHANNEL_EDGE_ACTION_DECREASE, PCNT_CHANNEL_EDGE_ACTION_INCREASE);
    }
    if (err == ESP_OK) {
        err = pcnt_channel_set_level_action(chan_a, PCNT_CHANNEL_LEVEL_ACTION_KEEP, PCNT_CHANNEL_LEVEL_ACTION_INVERSE);
    }
    if (err == ESP_OK) {
        err = pcnt_channel_set_edge_action(chan_b, PCNT_CHANNEL_EDGE_ACTION_INCREASE, PCNT_CHANNEL_EDGE_ACTION_DECREASE);
    }
    if (err == ESP_OK) {
        err = pcnt_channel_set_level_action(chan_b, PCNT_CHANNEL_LEVEL_ACTION_KEEP, PCNT_CHANNEL_LEVEL_ACTION_INVERSE);
    }
    if (err == ESP_OK) {
        err = pcnt_unit_enable(unit);
    }
    if (err == ESP_OK) {
        err = pcnt_unit_clear_count(unit);
    }
    if (err == ESP_OK) {
        err = pcnt_unit_start(unit);
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "PCNT setup failed: %s", esp_err_to_name(err));
        // Leave the unit allocated but unused; this is a boot-time one-shot.
        return err;
    }

    s_unit = unit;
    s_ready = true;
    ESP_LOGI(TAG, "encoder input ready (A=GPIO%d, B=GPIO%d, X4)", ENCODER_INPUT_PIN_A, ENCODER_INPUT_PIN_B);
    return ESP_OK;
}

bool encoder_input_ready(void)
{
    return s_ready;
}

esp_err_t encoder_input_get_count(int *count)
{
    if (count == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_ready) {
        return ESP_ERR_INVALID_STATE;
    }
    return pcnt_unit_get_count(s_unit, count);
}

esp_err_t encoder_input_clear_count(void)
{
    if (!s_ready) {
        return ESP_ERR_INVALID_STATE;
    }
    return pcnt_unit_clear_count(s_unit);
}
