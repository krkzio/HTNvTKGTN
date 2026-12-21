#include "camera_drv.h"
#include <stddef.h>
#include "esp_log.h"
#include "esp_task_wdt.h"
#include "app_config.h"

static const char *TAG = "camera_drv";
static bool s_available = false;

/* Bật cân bằng trắng, phơi sáng và độ lợi tự động */
static esp_err_t enable_auto_exposure(void)
{
    esp_err_t err = ESP_OK;
    sensor_t *s = esp_camera_sensor_get();
    if (s == NULL) {
        err = ESP_ERR_NOT_FOUND;
    } else {
        const int rc_awb = (s->set_whitebal != NULL) ? s->set_whitebal(s, CAM_SENSOR_ENABLE) : 0;
        const int rc_aec = (s->set_exposure_ctrl != NULL) ? s->set_exposure_ctrl(s, CAM_SENSOR_ENABLE) : 0;
        const int rc_agc = (s->set_gain_ctrl != NULL) ? s->set_gain_ctrl(s, CAM_SENSOR_ENABLE) : 0;
        if ((rc_awb != 0) || (rc_aec != 0) || (rc_agc != 0)) {
            err = ESP_FAIL;
        }
    }
    return err;
}

/* Khởi tạo OV3660: JPEG VGA, bộ đệm trong PSRAM */
esp_err_t camera_init(void)
{
    const camera_config_t cfg = {
        .pin_pwdn = CAM_PIN_PWDN,
        .pin_reset = CAM_PIN_RESET,
        .pin_xclk = CAM_PIN_XCLK,
        .pin_sccb_sda = CAM_PIN_SIOD,
        .pin_sccb_scl = CAM_PIN_SIOC,
        .pin_d7 = CAM_PIN_D7,
        .pin_d6 = CAM_PIN_D6,
        .pin_d5 = CAM_PIN_D5,
        .pin_d4 = CAM_PIN_D4,
        .pin_d3 = CAM_PIN_D3,
        .pin_d2 = CAM_PIN_D2,
        .pin_d1 = CAM_PIN_D1,
        .pin_d0 = CAM_PIN_D0,
        .pin_vsync = CAM_PIN_VSYNC,
        .pin_href = CAM_PIN_HREF,
        .pin_pclk = CAM_PIN_PCLK,
        .xclk_freq_hz = CAM_XCLK_FREQ_HZ,
        .ledc_timer = LEDC_TIMER_0,
        .ledc_channel = LEDC_CHANNEL_0,
        .pixel_format = PIXFORMAT_JPEG,
        .frame_size = CAM_FRAME_SIZE,
        .jpeg_quality = CAM_JPEG_QUALITY,
        .fb_count = CAM_FB_COUNT,
        .fb_location = CAMERA_FB_IN_PSRAM,
        .grab_mode = CAMERA_GRAB_WHEN_EMPTY,
    };
    s_available = false;
    const esp_err_t err = esp_camera_init(&cfg);
    if (err == ESP_OK) {
        const esp_err_t err_ae = enable_auto_exposure();
        if (err_ae != ESP_OK) {
            // cppcheck-suppress [misra-c2012-10.1, misra-c2012-10.4]
            ESP_LOGW(TAG, "AWB/AEC: %s", esp_err_to_name(err_ae));
        }
        s_available = true;
    }
    return err;
}

/* Trả trạng thái camera */
bool camera_is_available(void)
{
    return s_available;
}

/* Bỏ khung cũ trong bộ đệm rồi chụp khung mới */
esp_err_t camera_capture(camera_fb_t **fb)
{
    esp_err_t err = ESP_OK;
    camera_fb_t *stale = NULL;
    if (fb == NULL) {
        err = ESP_ERR_INVALID_ARG;
    } else if (!s_available) {
        err = ESP_ERR_INVALID_STATE;
    } else {
        stale = esp_camera_fb_get();
        if (stale == NULL) {
            err = ESP_FAIL;
        }
    }
    if (err == ESP_OK) {
        esp_camera_fb_return(stale);
        const esp_err_t wdt_err = esp_task_wdt_reset();
        if ((wdt_err != ESP_OK) && (wdt_err != ESP_ERR_NOT_FOUND)) {
            // cppcheck-suppress [misra-c2012-10.1, misra-c2012-10.4]
            ESP_LOGW(TAG, "esp_task_wdt_reset: %s", esp_err_to_name(wdt_err));
        }
        camera_fb_t *fresh = esp_camera_fb_get();
        if (fresh == NULL) {
            err = ESP_FAIL;
        } else {
            *fb = fresh;
        }
    }
    return err;
}

/* Trả bộ đệm ảnh cho driver */
void camera_release(camera_fb_t *fb)
{
    if (fb != NULL) {
        esp_camera_fb_return(fb);
    }
}
