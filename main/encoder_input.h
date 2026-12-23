/****************************************************************************
 * External quadrature encoder input (PCNT)
 *
 * ENCA on GPIO36 (SENSOR_VP), ENCB on GPIO39 (SENSOR_VN), both input-only with
 * external 2K2 pull-ups and a 1K + 100 nF filter on the board (CN9).
 * One PCNT unit decodes the pair in X4 mode (count up / down with direction).
 *
 * STUB: only the raw signed 16-bit hardware count is exposed. Overflow
 * accumulation, speed, scaling and the comparison with the central's readings
 * are not implemented yet. Not bench-validated; the count direction may need a
 * pin swap.
 ****************************************************************************/
#ifndef ENCODER_INPUT_H
#define ENCODER_INPUT_H
#include <stdbool.h>
#include "esp_err.h"

#define ENCODER_INPUT_PIN_A 36
#define ENCODER_INPUT_PIN_B 39

/**
 * @brief Configure the pins and the PCNT unit and start counting.
 *
 * Safe to call once at boot. A failure only logs; the rest of the firmware keeps running.
 */
esp_err_t encoder_input_init(void);

/** @brief True after a successful encoder_input_init(). */
bool encoder_input_ready(void);

/**
 * @brief Read the raw X4 count (stub).
 *
 * The hardware counter is 16-bit and wraps at +/-32767, with no accumulation yet.
 *
 * @param count  Receives the signed count since init or the last clear.
 * @return ESP_OK, ESP_ERR_INVALID_STATE when not initialized, ESP_ERR_INVALID_ARG on NULL.
 */
esp_err_t encoder_input_get_count(int *count);

/** @brief Reset the count to zero (for example at a home position). */
esp_err_t encoder_input_clear_count(void);

#endif // ENCODER_INPUT_H
