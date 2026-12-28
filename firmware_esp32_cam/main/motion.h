#ifndef MOTION_H
#define MOTION_H

#include <stdbool.h>
#include <stdint.h>

/* Kết quả ước lượng chuyển động */
typedef struct {
    int16_t  speed_cm_s;
    bool     speed_valid;
    uint16_t ttc_ms;
    uint16_t bg_cm;
    bool     bg_valid;
    bool     is_bg;
    bool     want_ai;
} motion_t;

/* Xóa bộ đệm tốc độ và nền */
void motion_reset(void);

/* Thêm một mẫu và tính tốc độ, TTC, nền */
void motion_update(bool valid, uint16_t dist_cm, uint32_t now_ms, motion_t *out);

/* Báo kết quả AI của một ảnh cho phần học nền */
void motion_note_ai(uint32_t photo_ms, int16_t score_pct);

#endif
