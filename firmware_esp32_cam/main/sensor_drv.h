#ifndef SENSOR_DRV_H
#define SENSOR_DRV_H

#include <stdint.h>
#include "esp_err.h"

/* Cấu hình chân Trig/Echo */
esp_err_t sensor_init(void);

/* Đo một lần, trả khoảng cách (cm) qua out_cm */
esp_err_t sensor_read_cm(uint16_t *out_cm);

#endif
