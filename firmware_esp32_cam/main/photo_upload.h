#ifndef PHOTO_UPLOAD_H
#define PHOTO_UPLOAD_H

#include <stdbool.h>
#include <stdint.h>
#include "esp_camera.h"
#include "esp_err.h"

/* Gửi ảnh JPEG tới server PC qua HTTP POST /upload */
esp_err_t photo_upload(const camera_fb_t *fb, uint32_t up_ms, uint16_t dist_cm, uint8_t level, bool manual,
                       int8_t person_pct, uint32_t ai_ms);

#endif
