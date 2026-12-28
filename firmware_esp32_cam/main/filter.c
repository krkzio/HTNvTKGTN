#include "filter.h"
#include <stddef.h>
#include "app_config.h"

/* Cửa sổ trượt FILTER_WIN_SIZE mẫu */
#if (FILTER_ENABLED == 1)

static uint16_t s_ring_buf[FILTER_WIN_SIZE];
static uint8_t s_write_idx;
static uint8_t s_count;
static uint32_t s_sum;

#if (MEDIAN_ENABLED == 1)
/* Hai mẫu thô trước đó, dùng cho trung vị 3 mẫu */
static uint16_t s_med_prev1;
static uint16_t s_med_prev2;
static uint8_t s_med_count;

/* Trung vị của ba số */
static uint16_t median3(uint16_t a, uint16_t b, uint16_t c)
{
    const uint16_t lo = (a < b) ? a : b;
    const uint16_t hi = (a < b) ? b : a;
    uint16_t mid = c;
    if (c < lo) {
        mid = lo;
    } else if (c > hi) {
        mid = hi;
    } else {
    }
    return mid;
}

/* Thêm một mẫu vào bộ lọc trung vị; true khi đủ 3 mẫu */
static bool median_update(uint16_t raw_cm, uint16_t *out_cm)
{
    const bool ready = (s_med_count >= 2U);
    if (ready) {
        *out_cm = median3(s_med_prev2, s_med_prev1, raw_cm);
    } else {
        s_med_count++;
    }
    s_med_prev2 = s_med_prev1;
    s_med_prev1 = raw_cm;
    return ready;
}
#endif

/* Trung bình trượt FILTER_WIN_SIZE mẫu */
static bool average_update(uint16_t cm, uint16_t *out_cm)
{
    bool ready = false;
    s_sum -= (uint32_t)s_ring_buf[s_write_idx];
    s_ring_buf[s_write_idx] = cm;
    s_sum += (uint32_t)cm;
    s_write_idx++;
    if (s_write_idx >= FILTER_WIN_SIZE) {
        s_write_idx = 0U;
    }
    if (s_count < FILTER_WIN_SIZE) {
        s_count++;
    }
    if (s_count >= FILTER_WIN_SIZE) {
        *out_cm = (uint16_t)((s_sum + (FILTER_WIN_SIZE / 2U)) / FILTER_WIN_SIZE);
        ready = true;
    }
    return ready;
}

#endif

/* Xóa bộ đệm vòng, tổng và số mẫu */
void filter_reset(void)
{
#if (FILTER_ENABLED == 1)
    for (uint8_t i = 0U; i < FILTER_WIN_SIZE; i++) {
        s_ring_buf[i] = 0U;
    }
    s_write_idx = 0U;
    s_count = 0U;
    s_sum = 0U;
#if (MEDIAN_ENABLED == 1)
    s_med_prev1 = 0U;
    s_med_prev2 = 0U;
    s_med_count = 0U;
#endif
#endif
}

/* Trung vị 3 mẫu rồi trung bình trượt 5 mẫu (bản B4); bản B3 trả thẳng giá trị thô. */
/* Trả true khi đã đủ mẫu (7 mẫu khi có trung vị, 5 mẫu khi không). */
bool filter_update(uint16_t raw_cm, uint16_t *out_cm)
{
    bool ready = false;
    if (out_cm != NULL) {
#if (FILTER_ENABLED == 1)
        uint16_t cm = raw_cm;
#if (MEDIAN_ENABLED == 1)
        if (median_update(raw_cm, &cm)) {
            ready = average_update(cm, out_cm);
        }
#else
        ready = average_update(cm, out_cm);
#endif
#else
        *out_cm = raw_cm;
        ready = true;
#endif
    }
    return ready;
}
