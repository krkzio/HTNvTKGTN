#ifndef AI_PREP_H
#define AI_PREP_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Cắt giữa, thu nhỏ và đổi ảnh RGB565 sang ảnh xám vuông */
void ai_prep_rgb565_to_gray(const uint8_t *src, uint16_t w, uint16_t h, uint8_t *out, uint16_t out_size);

/* Đổi ảnh xám uint8 sang int8 cho mô hình */
void ai_prep_quantize(const uint8_t *gray, int8_t *out, uint32_t n);

#ifdef __cplusplus
}
#endif

#endif
