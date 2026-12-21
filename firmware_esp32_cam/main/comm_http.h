#ifndef COMM_HTTP_H
#define COMM_HTTP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

/* Khởi tạo Wi-Fi STA và bắt đầu kết nối */
esp_err_t comm_wifi_init(void);

/* Wi-Fi đã có IP chưa */
bool comm_http_is_connected(void);

/* Độ mạnh Wi-Fi (dBm), 0 nếu chưa kết nối */
int8_t comm_wifi_rssi(void);

/* Dựng URL tới server PC cho path; false nếu tràn */
bool comm_http_make_url(char *buf, size_t buf_len, const char *path);

/* POST JSON tới server PC, đọc phản hồi ngắn vào reply */
esp_err_t comm_http_post_json(const char *path, const char *body, size_t len, char *reply, size_t reply_len);

#endif
