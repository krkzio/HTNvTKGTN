#include "sensor_drv.h"
#include <stdbool.h>
#include <stddef.h>
#include "driver/gpio.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "app_config.h"

static sensor_echo_t s_echo;
static int64_t s_high_since_us;

/* Chờ chân Echo rời mức level, ghi thời điểm đổi mức; false nếu quá hạn */
static bool wait_echo_leave(int32_t level, int64_t start_us, int64_t *edge_us)
{
    bool seen = false;
    bool timed_out = false;
    while (!seen && !timed_out) {
        if ((int32_t)gpio_get_level((gpio_num_t)PIN_HC_ECHO) != level) {
            *edge_us = esp_timer_get_time();
            seen = true;
        } else if ((esp_timer_get_time() - start_us) > (int64_t)ECHO_TIMEOUT_US) {
            timed_out = true;
        } else {
        }
    }
    return seen;
}

/* Cấu hình Trig là ngõ ra (mức 0), Echo là ngõ vào */
esp_err_t sensor_init(void)
{
    const gpio_config_t trig = {
        .pin_bit_mask = ((uint64_t)1U << PIN_HC_TRIG),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    const gpio_config_t echo = {
        .pin_bit_mask = ((uint64_t)1U << PIN_HC_ECHO),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_ENABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    esp_err_t err = gpio_config(&trig);
    if (err == ESP_OK) {
        err = gpio_set_level((gpio_num_t)PIN_HC_TRIG, 0U);
    }
    if (err == ESP_OK) {
        err = gpio_config(&echo);
    }
    return err;
}

/* Phát xung Trig 10 us, đo độ rộng xung Echo rồi đổi ra cm. */
/* Lỗi nếu quá hạn hoặc ngoài khoảng 2..400 cm. */
esp_err_t sensor_read_cm(uint16_t *out_cm)
{
    esp_err_t err = ESP_OK;
    s_echo = (sensor_echo_t){0};
    if (out_cm == NULL) {
        err = ESP_ERR_INVALID_ARG;
    } else if ((int32_t)gpio_get_level((gpio_num_t)PIN_HC_ECHO) != 0) {
        err = ESP_ERR_TIMEOUT;
        const int64_t now_us = esp_timer_get_time();
        if (s_high_since_us == 0) {
            s_high_since_us = now_us;
        }
        s_echo.busy_ms = (uint32_t)((now_us - s_high_since_us) / (int64_t)US_PER_MS) + 1U;
    } else {
        s_high_since_us = 0;
        err = gpio_set_level((gpio_num_t)PIN_HC_TRIG, 1U);
    }
    if (err == ESP_OK) {
        esp_rom_delay_us(TRIG_PULSE_US);
        err = gpio_set_level((gpio_num_t)PIN_HC_TRIG, 0U);
    }
    int64_t t_rise = 0;
    int64_t t_fall = 0;
    const int64_t t_trig = esp_timer_get_time();
    if ((err == ESP_OK) && !wait_echo_leave(0, t_trig, &t_rise)) {
        err = ESP_ERR_TIMEOUT;
    }
    if (err == ESP_OK) {
        s_echo.rose = true;
        s_echo.rise_us = (uint32_t)(t_rise - t_trig);
        s_high_since_us = t_rise;
    }
    if ((err == ESP_OK) && !wait_echo_leave(1, t_rise, &t_fall)) {
        err = ESP_ERR_TIMEOUT;
    }
    if (err == ESP_OK) {
        const int64_t width_us = t_fall - t_rise;
        s_echo.fell = true;
        s_echo.width_us = (uint32_t)width_us;
        s_high_since_us = 0;
        const uint32_t t_us = (uint32_t)width_us;
        const uint32_t cm = ((t_us * ECHO_SOUND_SPEED_M_S) + (ECHO_CM_DIVISOR / 2U)) / ECHO_CM_DIVISOR;
        if ((cm < DIST_MIN_CM) || (cm > DIST_MAX_CM)) {
            err = ESP_ERR_INVALID_RESPONSE;
        } else {
            *out_cm = (uint16_t)cm;
        }
    }
    return err;
}

/* Chi tiết xung Echo của lần đo gần nhất */
void sensor_last_echo(sensor_echo_t *out)
{
    if (out != NULL) {
        *out = s_echo;
    }
}
