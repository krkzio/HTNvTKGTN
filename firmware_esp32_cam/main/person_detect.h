#ifndef PERSON_DETECT_H
#define PERSON_DETECT_H

#include <stdbool.h>
#include <stdint.h>
#include "esp_camera.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Kết quả nhận diện người */
typedef struct {
    int8_t   score_pct;
    uint32_t ms;
} person_result_t;

/* Khởi tạo mô hình */
esp_err_t person_init(void);

/* AI có dùng được không */
bool person_is_available(void);

/* Nhận diện người trên một ảnh JPEG */
esp_err_t person_detect_jpeg(const camera_fb_t *fb, person_result_t *out);

/* Tự kiểm tra bằng hai ảnh mẫu */
void person_selftest(void);

#ifdef __cplusplus
}
#endif

#endif
