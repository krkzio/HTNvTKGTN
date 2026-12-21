#include "photo_upload.h"
#include <inttypes.h>
#include <stddef.h>
// cppcheck-suppress misra-c2012-21.6
#include <stdio.h>
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "app_config.h"
#include "comm_http.h"
#include "comm_uart.h"

static const char *TAG = "photo_upload";
static char s_hdr_dist[HTTP_NUM_BUF_LEN];
static char s_hdr_level[HTTP_NUM_BUF_LEN];
static char s_hdr_up[HTTP_NUM_BUF_LEN];
static char s_hdr_person[HTTP_NUM_BUF_LEN];
static char s_hdr_ai_ms[HTTP_NUM_BUF_LEN];
static bool s_has_ai;

/* Đổi số ra chuỗi cho header HTTP */
static bool fmt_u32(char *buf, uint32_t value)
{
    const int n = snprintf(buf, HTTP_NUM_BUF_LEN, "%" PRIu32, value);
    return (n > 0) && ((size_t)n < HTTP_NUM_BUF_LEN);
}

/* Báo watchdog */
static void wdt_feed(void)
{
    const esp_err_t err = esp_task_wdt_reset();
    if (err != ESP_OK) {
        // cppcheck-suppress [misra-c2012-10.1, misra-c2012-10.4]
        ESP_LOGW(TAG, "esp_task_wdt_reset: %s", esp_err_to_name(err));
    }
}

/* Gửi thân ảnh theo từng khúc 4 KB, đọc mã trạng thái HTTP */
static esp_err_t send_request(esp_http_client_handle_t client, const camera_fb_t *fb, int32_t *status)
{
    esp_err_t err = esp_http_client_open(client, (int)fb->len);
    if (err == ESP_OK) {
        size_t off = 0U;
        while ((err == ESP_OK) && (off < fb->len)) {
            wdt_feed();
            const size_t left = fb->len - off;
            const size_t chunk = (left < HTTP_WRITE_CHUNK_BYTES) ? left : HTTP_WRITE_CHUNK_BYTES;
            const int n = esp_http_client_write(client, (const char *)&fb->buf[off], (int)chunk);
            if (n <= 0) {
                err = ESP_ERR_TIMEOUT;
            } else {
                off += (size_t)n;
            }
        }
        wdt_feed();
        if (err == ESP_OK) {
            const int64_t hdr = esp_http_client_fetch_headers(client);
            if (hdr < 0) {
                err = ESP_FAIL;
            } else {
                *status = (int32_t)esp_http_client_get_status_code(client);
            }
        }
        const esp_err_t cerr = esp_http_client_close(client);
        if (cerr != ESP_OK) {
            // cppcheck-suppress [misra-c2012-10.1, misra-c2012-10.4]
            ESP_LOGW(TAG, "esp_http_client_close: %s", esp_err_to_name(cerr));
        }
    }
    return err;
}

/* Đặt header Content-Type, X-Dist-Cm, X-Level, X-Up-Ms, X-Manual, X-Person, X-Ai-Ms */
static esp_err_t set_headers(esp_http_client_handle_t client, bool manual)
{
    esp_err_t err = esp_http_client_set_header(client, "Content-Type", "image/jpeg");
    if (err == ESP_OK) {
        err = esp_http_client_set_header(client, "X-Dist-Cm", s_hdr_dist);
    }
    if (err == ESP_OK) {
        err = esp_http_client_set_header(client, "X-Level", s_hdr_level);
    }
    if (err == ESP_OK) {
        err = esp_http_client_set_header(client, "X-Up-Ms", s_hdr_up);
    }
    if (err == ESP_OK) {
        err = esp_http_client_set_header(client, "X-Manual", manual ? "1" : "0");
    }
    if ((err == ESP_OK) && s_has_ai) {
        err = esp_http_client_set_header(client, "X-Person", s_hdr_person);
    }
    if ((err == ESP_OK) && s_has_ai) {
        err = esp_http_client_set_header(client, "X-Ai-Ms", s_hdr_ai_ms);
    }
    return err;
}

/* POST ảnh tới http://SERVER_IP:SERVER_PORT/upload trên một kết nối riêng.
   Thành công khi mã trả về 2xx. */
esp_err_t photo_upload(const camera_fb_t *fb, uint32_t up_ms, uint16_t dist_cm, uint8_t level, bool manual,
                       int8_t person_pct, uint32_t ai_ms)
{
    static char s_url[HTTP_URL_BUF_LEN];
    esp_err_t err = ESP_OK;
    if ((fb == NULL) || (fb->buf == NULL)) {
        err = ESP_ERR_INVALID_ARG;
    } else if (!comm_http_is_connected()) {
        err = ESP_ERR_INVALID_STATE;
    } else if (!comm_http_make_url(s_url, sizeof(s_url), "/upload") ||
               !fmt_u32(s_hdr_dist, (uint32_t)dist_cm) ||
               !fmt_u32(s_hdr_level, (uint32_t)level) ||
               !fmt_u32(s_hdr_up, up_ms) ||
               !fmt_u32(s_hdr_person, (person_pct >= 0) ? (uint32_t)person_pct : 0U) ||
               !fmt_u32(s_hdr_ai_ms, ai_ms)) {
        err = ESP_ERR_INVALID_SIZE;
    } else {
    }
    s_has_ai = (person_pct >= 0);
    esp_http_client_handle_t client = NULL;
    if (err == ESP_OK) {
        const esp_http_client_config_t cfg = {
            .url = s_url,
            .method = HTTP_METHOD_POST,
            .timeout_ms = (int)HTTP_TIMEOUT_MS,
        };
        client = esp_http_client_init(&cfg);
        if (client == NULL) {
            err = ESP_ERR_NO_MEM;
        }
    }
    if (client != NULL) {
        int32_t status = HTTP_STATUS_NET_ERROR;
        err = set_headers(client, manual);
        if (err == ESP_OK) {
            const int64_t t0_us = esp_timer_get_time();
            err = send_request(client, fb, &status);
            const int64_t elapsed_ms = (esp_timer_get_time() - t0_us) / (int64_t)US_PER_MS;
            const uint32_t http_ms = (uint32_t)elapsed_ms;
            comm_uart_send_http_stat(up_ms, http_ms, (uint32_t)fb->len, status);
        } else {
            // cppcheck-suppress [misra-c2012-10.1, misra-c2012-10.4]
            ESP_LOGW(TAG, "http request setup: %s", esp_err_to_name(err));
        }
        const esp_err_t err_cleanup = esp_http_client_cleanup(client);
        if (err_cleanup != ESP_OK) {
            // cppcheck-suppress [misra-c2012-10.1, misra-c2012-10.4]
            ESP_LOGW(TAG, "esp_http_client_cleanup: %s", esp_err_to_name(err_cleanup));
        }
        if ((err == ESP_OK) && ((status < HTTP_STATUS_OK_MIN) || (status > HTTP_STATUS_OK_MAX))) {
            err = ESP_FAIL;
        }
    }
    return err;
}
