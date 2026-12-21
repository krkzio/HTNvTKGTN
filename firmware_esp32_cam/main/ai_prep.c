#include "ai_prep.h"
#include <stddef.h>

/* Một điểm RGB565 ra độ sáng 0..255 */
static uint32_t rgb565_gray(uint16_t px)
{
    const uint32_t r = (((uint32_t)px >> 11) & 0x1FU) * 255U / 31U;
    const uint32_t g = (((uint32_t)px >> 5) & 0x3FU) * 255U / 63U;
    const uint32_t b = ((uint32_t)px & 0x1FU) * 255U / 31U;
    return ((77U * r) + (150U * g) + (29U * b)) >> 8;
}

/* Cắt giữa, thu nhỏ và đổi ảnh RGB565 sang ảnh xám vuông */
void ai_prep_rgb565_to_gray(const uint8_t *src, uint16_t w, uint16_t h, uint8_t *out, uint16_t out_size)
{
    if ((src != NULL) && (out != NULL) && (w != 0U) && (h != 0U) && (out_size != 0U)) {
        const uint32_t side = (w < h) ? (uint32_t)w : (uint32_t)h;
        const uint32_t x0 = ((uint32_t)w - side) / 2U;
        const uint32_t y0 = ((uint32_t)h - side) / 2U;
        for (uint32_t oy = 0U; oy < out_size; oy++) {
            const uint32_t sy0 = (oy * side) / out_size;
            uint32_t sy1 = (((oy + 1U) * side) + out_size - 1U) / out_size;
            if (sy1 <= sy0) {
                sy1 = sy0 + 1U;
            }
            for (uint32_t ox = 0U; ox < out_size; ox++) {
                const uint32_t sx0 = (ox * side) / out_size;
                uint32_t sx1 = (((ox + 1U) * side) + out_size - 1U) / out_size;
                if (sx1 <= sx0) {
                    sx1 = sx0 + 1U;
                }
                uint32_t sum = 0U;
                uint32_t cnt = 0U;
                for (uint32_t sy = sy0; sy < sy1; sy++) {
                    for (uint32_t sx = sx0; sx < sx1; sx++) {
                        const uint32_t i = (((y0 + sy) * (uint32_t)w) + (x0 + sx)) * 2U;
                        const uint16_t px = (uint16_t)((uint32_t)src[i] | ((uint32_t)src[i + 1U] << 8));
                        sum += rgb565_gray(px);
                        cnt++;
                    }
                }
                out[(oy * out_size) + ox] = (uint8_t)(sum / cnt);
            }
        }
    }
}

/* Đổi ảnh xám uint8 sang int8 cho mô hình */
void ai_prep_quantize(const uint8_t *gray, int8_t *out, uint32_t n)
{
    if ((gray != NULL) && (out != NULL)) {
        for (uint32_t i = 0U; i < n; i++) {
            out[i] = (int8_t)((int32_t)gray[i] - 128);
        }
    }
}
