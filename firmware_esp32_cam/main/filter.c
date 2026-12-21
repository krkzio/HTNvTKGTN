#include "filter.h"
#include <stddef.h>
#include "app_config.h"

/* Cửa sổ trượt FILTER_WIN_SIZE mẫu */
#if (FILTER_ENABLED == 1)

static uint16_t s_ring_buf[FILTER_WIN_SIZE];
static uint8_t s_write_idx;
static uint8_t s_count;
static uint32_t s_sum;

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
#endif
}

/* Trung bình trượt 5 mẫu (bản B4); bản B3 trả thẳng giá trị thô. */
/* Trả true khi cửa sổ đã đủ mẫu. */
bool filter_update(uint16_t raw_cm, uint16_t *out_cm)
{
    bool ready = false;
    if (out_cm != NULL) {
#if (FILTER_ENABLED == 1)
        s_sum -= (uint32_t)s_ring_buf[s_write_idx];
        s_ring_buf[s_write_idx] = raw_cm;
        s_sum += (uint32_t)raw_cm;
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
#else
        *out_cm = raw_cm;
        ready = true;
#endif
    }
    return ready;
}
