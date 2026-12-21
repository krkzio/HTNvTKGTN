#ifndef FILTER_H
#define FILTER_H

#include <stdbool.h>
#include <stdint.h>

/* Xóa cửa sổ lọc */
void filter_reset(void);

/* Thêm một mẫu; true khi đã có giá trị lọc */
bool filter_update(uint16_t raw_cm, uint16_t *out_cm);

#endif
