/**
 * @file    main.c
 * @brief   Điểm vào firmware ESP32-CAM.
 * @details P0: firmware rỗng, chỉ in một dòng log rồi kết thúc app_main.
 *          Các bước khởi tạo đầy đủ (spec.md mục 5.4) được thêm từ P4.
 */
#include "esp_log.h"
#include "esp_system.h"
#include "esp_idf_version.h"

#include "secrets.h"

/** Thẻ log của module (chuỗi ký tự, ESP_LOGx yêu cầu kiểu const char *). */
static const char *TAG = "main";

/**
 * @brief   Hàm vào của ứng dụng, được ESP-IDF gọi sau khi khởi động.
 * @return  Không có.
 */
void app_main(void)
{
    ESP_LOGI(TAG, "P0 skeleton ready, IDF %s", esp_get_idf_version());
}
