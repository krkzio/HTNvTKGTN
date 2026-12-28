#ifndef SENSOR_DRV_H
#define SENSOR_DRV_H

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

/* Cấu hình chân Trig/Echo */
esp_err_t sensor_init(void);

/* Đo một lần, trả khoảng cách (cm) qua out_cm */
esp_err_t sensor_read_cm(uint16_t *out_cm);

/* Chi tiết xung Echo của lần đo gần nhất */
typedef struct {
    uint32_t busy_ms;
    bool     rose;
    uint32_t rise_us;
    bool     fell;
    uint32_t width_us;
} sensor_echo_t;

/* Chi tiết xung Echo của lần đo gần nhất */
void sensor_last_echo(sensor_echo_t *out);

#endif
