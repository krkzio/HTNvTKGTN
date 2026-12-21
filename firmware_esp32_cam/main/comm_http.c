#include "comm_http.h"
#include <inttypes.h>
#include <stddef.h>

// cppcheck-suppress misra-c2012-21.6
#include <stdio.h>
#include <string.h>
#include "esp_event.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "nvs_flash.h"
#include "app_config.h"
#include "secrets.h"

static const char *TAG = "comm_http";
static volatile bool s_connected = false;
static uint32_t s_retry_ms = WIFI_RETRY_MIN_MS;
static esp_timer_handle_t s_retry_timer = NULL;
static esp_http_client_handle_t s_json_client = NULL;

/* Hết giờ chờ: thử kết nối lại Wi-Fi */
static void on_retry_timer(void *arg)
{
    (void)arg;
    const esp_err_t err = esp_wifi_connect();
    if (err != ESP_OK) {
        // cppcheck-suppress [misra-c2012-10.1, misra-c2012-10.4]
        ESP_LOGW(TAG, "esp_wifi_connect: %s, retry in %" PRIu32 " ms", esp_err_to_name(err),
                 (uint32_t)WIFI_RETRY_MAX_MS);
        if (s_retry_timer != NULL) {
            const esp_err_t terr = esp_timer_start_once(s_retry_timer,
                                                        (uint64_t)WIFI_RETRY_MAX_MS * (uint64_t)US_PER_MS);
            if (terr != ESP_OK) {
                // cppcheck-suppress [misra-c2012-10.1, misra-c2012-10.4]
                ESP_LOGE(TAG, "retry timer: %s", esp_err_to_name(terr));
            }
        }
    }
}

/* Hẹn giờ kết nối lại, thời gian chờ tăng gấp đôi tới WIFI_RETRY_MAX_MS */
static void schedule_reconnect(void)
{
    const uint32_t delay_ms = s_retry_ms;
    s_retry_ms = (s_retry_ms >= (WIFI_RETRY_MAX_MS / 2U)) ? WIFI_RETRY_MAX_MS : (s_retry_ms * 2U);
    esp_err_t err = ESP_ERR_INVALID_STATE;
    if (s_retry_timer != NULL) {
        const esp_err_t serr = esp_timer_stop(s_retry_timer);
        if ((serr != ESP_OK) && (serr != ESP_ERR_INVALID_STATE)) {
            // cppcheck-suppress [misra-c2012-10.1, misra-c2012-10.4]
            ESP_LOGW(TAG, "esp_timer_stop: %s", esp_err_to_name(serr));
        }
        err = esp_timer_start_once(s_retry_timer, (uint64_t)delay_ms * (uint64_t)US_PER_MS);
    }
    if (err != ESP_OK) {
        // cppcheck-suppress [misra-c2012-10.1, misra-c2012-10.4]
        ESP_LOGW(TAG, "retry timer: %s, reconnecting now", esp_err_to_name(err));
        on_retry_timer(NULL);
    }
}

/* Xử lý sự kiện Wi-Fi/IP: kết nối, mất kết nối, nhận IP */
static void on_net_event(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data)
{
    (void)arg;
    if (event_base == WIFI_EVENT) {
        switch (event_id) {
        case WIFI_EVENT_STA_START: {
            const esp_err_t err = esp_wifi_connect();
            if (err != ESP_OK) {
                // cppcheck-suppress [misra-c2012-10.1, misra-c2012-10.4]
                ESP_LOGW(TAG, "esp_wifi_connect: %s", esp_err_to_name(err));
            }
            break;
        }
        case WIFI_EVENT_STA_DISCONNECTED: {
            s_connected = false;
            uint32_t why = 0U;
            if (event_data != NULL) {
                // cppcheck-suppress misra-c2012-11.5
                why = (uint32_t)((const wifi_event_sta_disconnected_t *)event_data)->reason;
            }
            // cppcheck-suppress [misra-c2012-10.1, misra-c2012-10.4]
            ESP_LOGW(TAG, "wifi down (reason %" PRIu32 "), retry in %" PRIu32 " ms", why, s_retry_ms);
            schedule_reconnect();
            break;
        }
        default:
            break;
        }
    } else if ((event_base == IP_EVENT) && (event_id == (int32_t)IP_EVENT_STA_GOT_IP)) {
        if (event_data != NULL) {
            // cppcheck-suppress misra-c2012-11.5
            const ip_event_got_ip_t *ip = (const ip_event_got_ip_t *)event_data;
            // cppcheck-suppress [misra-c2012-10.1, misra-c2012-10.4]
            ESP_LOGI(TAG, "got ip: " IPSTR, IP2STR(&ip->ip_info.ip));
        }
        s_retry_ms = WIFI_RETRY_MIN_MS;
        s_connected = true;
        // cppcheck-suppress [misra-c2012-10.1, misra-c2012-10.4]
        ESP_LOGW(TAG, "wifi up");
    } else {
    }
}

/* Khởi tạo NVS (Wi-Fi cần), xóa và làm lại nếu hỏng */
static esp_err_t init_nvs(void)
{
    esp_err_t err = nvs_flash_init();
    if ((err == ESP_ERR_NVS_NO_FREE_PAGES) || (err == ESP_ERR_NVS_NEW_VERSION_FOUND)) {
        err = nvs_flash_erase();
        if (err == ESP_OK) {
            err = nvs_flash_init();
        }
    }
    return err;
}

/* Khởi tạo NVS, netif, event loop, timer kết nối lại và Wi-Fi STA */
esp_err_t comm_wifi_init(void)
{
    esp_err_t err = init_nvs();
    if (err == ESP_OK) {
        err = esp_netif_init();
    }
    if (err == ESP_OK) {
        err = esp_event_loop_create_default();
    }
    if ((err == ESP_OK) && (esp_netif_create_default_wifi_sta() == NULL)) {
        err = ESP_FAIL;
    }
    if (err == ESP_OK) {
        const esp_timer_create_args_t retry_args = {
            .callback = on_retry_timer,
            .arg = NULL,
            .dispatch_method = ESP_TIMER_TASK,
            .name = "wifi_retry",
            .skip_unhandled_events = true,
        };
        err = esp_timer_create(&retry_args, &s_retry_timer);
    }
    if (err == ESP_OK) {
        // cppcheck-suppress [misra-c2012-10.1, misra-c2012-10.4]
        const wifi_init_config_t init_cfg = WIFI_INIT_CONFIG_DEFAULT();
        err = esp_wifi_init(&init_cfg);
    }
    if (err == ESP_OK) {
        err = esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_net_event, NULL, NULL);
    }
    if (err == ESP_OK) {
        err = esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_net_event, NULL, NULL);
    }
    if (err == ESP_OK) {
        // cppcheck-suppress misra-c2012-19.2
        wifi_config_t wcfg;
        (void)memset(&wcfg, 0, sizeof(wcfg));
        const int n_ssid = snprintf((char *)wcfg.sta.ssid, sizeof(wcfg.sta.ssid), "%s", WIFI_SSID);
        const int n_pass = snprintf((char *)wcfg.sta.password, sizeof(wcfg.sta.password), "%s",
                                    WIFI_PASSWORD);
        if ((n_ssid < 0) || ((size_t)n_ssid >= sizeof(wcfg.sta.ssid)) ||
            (n_pass < 0) || ((size_t)n_pass >= sizeof(wcfg.sta.password))) {
            err = ESP_ERR_INVALID_SIZE;
        }
        if (err == ESP_OK) {
            err = esp_wifi_set_mode(WIFI_MODE_STA);
        }
        if (err == ESP_OK) {
            err = esp_wifi_set_config(WIFI_IF_STA, &wcfg);
        }
    }
    if (err == ESP_OK) {
        err = esp_wifi_start();
    }
    return err;
}

/* Cho biết Wi-Fi đã có IP chưa */
bool comm_http_is_connected(void)
{
    return s_connected;
}

/* Độ mạnh Wi-Fi (dBm), 0 nếu chưa kết nối */
int8_t comm_wifi_rssi(void)
{
    int8_t rssi = 0;
    wifi_ap_record_t ap;
    if (s_connected && (esp_wifi_sta_get_ap_info(&ap) == ESP_OK)) {
        rssi = ap.rssi;
    }
    return rssi;
}

/* Dựng "http://SERVER_IP:SERVER_PORT<path>" vào buf */
bool comm_http_make_url(char *buf, size_t buf_len, const char *path)
{
    const int n = snprintf(buf, buf_len, "http://%s:%" PRIu32 "%s", SERVER_IP, (uint32_t)SERVER_PORT, path);
    return (n > 0) && ((size_t)n < buf_len);
}

/* Bỏ client JSON (lỗi hoặc server đóng kết nối), lần sau tạo lại */
static void json_client_drop(void)
{
    if (s_json_client != NULL) {
        (void)esp_http_client_close(s_json_client);
        const esp_err_t err = esp_http_client_cleanup(s_json_client);
        if (err != ESP_OK) {
            // cppcheck-suppress [misra-c2012-10.1, misra-c2012-10.4]
            ESP_LOGW(TAG, "esp_http_client_cleanup: %s", esp_err_to_name(err));
        }
        s_json_client = NULL;
    }
}

/* Tạo client JSON giữ kết nối (keep-alive) nếu chưa có */
static esp_err_t json_client_get(const char *url)
{
    esp_err_t err = ESP_OK;
    if (s_json_client == NULL) {
        const esp_http_client_config_t cfg = {
            .url = url,
            .method = HTTP_METHOD_POST,
            .timeout_ms = (int)HTTP_JSON_TIMEOUT_MS,
            .keep_alive_enable = true,
        };
        s_json_client = esp_http_client_init(&cfg);
        if (s_json_client == NULL) {
            err = ESP_ERR_NO_MEM;
        } else {
            err = esp_http_client_set_header(s_json_client, "Content-Type", "application/json");
        }
    } else {
        err = esp_http_client_set_url(s_json_client, url);
    }
    return err;
}

/* Một lần gửi: mở (hoặc dùng lại) kết nối, ghi body, đọc mã trạng thái và phản hồi */
static esp_err_t json_exchange(const char *body, size_t len, char *reply, size_t reply_len, int32_t *status)
{
    esp_err_t err = esp_http_client_open(s_json_client, (int)len);
    if (err == ESP_OK) {
        const int n = esp_http_client_write(s_json_client, body, (int)len);
        if ((n < 0) || ((size_t)n != len)) {
            err = ESP_ERR_TIMEOUT;
        }
    }
    if ((err == ESP_OK) && (esp_http_client_fetch_headers(s_json_client) < 0)) {
        err = ESP_FAIL;
    }
    if (err == ESP_OK) {
        *status = (int32_t)esp_http_client_get_status_code(s_json_client);
        int got = 0;
        if ((reply != NULL) && (reply_len > 1U)) {
            got = esp_http_client_read(s_json_client, reply, (int)(reply_len - 1U));
            reply[(got > 0) ? (size_t)got : 0U] = '\0';
        }
        if (esp_http_client_flush_response(s_json_client, NULL) != ESP_OK) {
            err = ESP_FAIL;
        }
    }
    return err;
}

/* POST JSON tới path, giữ kết nối cho lần sau. reply nhận tối đa reply_len-1 byte phản hồi.
   Thành công khi mã 2xx. Lỗi trên kết nối cũ thì thử lại một lần với kết nối mới. */
esp_err_t comm_http_post_json(const char *path, const char *body, size_t len, char *reply, size_t reply_len)
{
    static char s_url[HTTP_URL_BUF_LEN];
    esp_err_t err = ESP_OK;
    int32_t status = HTTP_STATUS_NET_ERROR;
    if (reply != NULL) {
        reply[0] = '\0';
    }
    if ((path == NULL) || (body == NULL) || (len == 0U)) {
        err = ESP_ERR_INVALID_ARG;
    } else if (!s_connected) {
        err = ESP_ERR_INVALID_STATE;
    } else if (!comm_http_make_url(s_url, sizeof(s_url), path)) {
        err = ESP_ERR_INVALID_SIZE;
    } else {
        const bool reused = (s_json_client != NULL);
        err = json_client_get(s_url);
        if (err == ESP_OK) {
            err = json_exchange(body, len, reply, reply_len, &status);
        }
        if ((err != ESP_OK) && reused) {
            json_client_drop();
            err = json_client_get(s_url);
            if (err == ESP_OK) {
                err = json_exchange(body, len, reply, reply_len, &status);
            }
        }
        if (err != ESP_OK) {
            json_client_drop();
        }
    }
    if ((err == ESP_OK) && ((status < HTTP_STATUS_OK_MIN) || (status > HTTP_STATUS_OK_MAX))) {
        err = ESP_FAIL;
    }
    return err;
}
