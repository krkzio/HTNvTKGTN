#ifndef CAMERA_DRV_H
#define CAMERA_DRV_H

#include <stdbool.h>
#include "esp_camera.h"
#include "esp_err.h"

/* Khởi tạo camera */
esp_err_t camera_init(void);

/* Camera đã khởi tạo được chưa */
bool camera_is_available(void);

/* Chụp một ảnh JPEG */
esp_err_t camera_capture(camera_fb_t **fb);

/* Trả bộ đệm ảnh */
void camera_release(camera_fb_t *fb);

#endif
