#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "driver/gpio.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "app_config.h"
#include "camera_drv.h"
#include "comm_http.h"
#include "comm_uart.h"
#include "filter.h"
#include "fsm.h"
#include "motion.h"
#include "person_detect.h"
#include "photo_upload.h"
#include "sensor_drv.h"
#include "telemetry.h"

static const char *TAG = "main";
static QueueHandle_t xAlertQueue = NULL;
static QueueHandle_t xTelemetryBox = NULL;
static QueueHandle_t xAiResult = NULL;
static QueueHandle_t xAiRequest = NULL;

/* Kết quả AI gửi về task đo */
typedef struct {
    uint32_t photo_ms;
    int16_t  score_pct;
} ai_result_t;

static portMUX_TYPE s_peak_mux = portMUX_INITIALIZER_UNLOCKED;
static bool s_peak_spd_set = false;
static int16_t s_peak_spd = 0;
static uint16_t s_peak_ttc = (uint16_t)TTC_NONE;
static int16_t s_peak_ttc_spd = 0;

#define BUZZER_OFF_LEVEL    ((BUZZER_ACTIVE_LEVEL == 1U) ? 0U : 1U)

#define TLM_CFG    ((((FILTER_ENABLED == 1) ? 1U : 0U) | ((BG_ENABLED == 1) ? 2U : 0U) | \
                     ((TTC_ENABLED == 1) ? 4U : 0U) | ((AI_ENABLED == 1) ? 8U : 0U)))

/* Lỗi khởi tạo nghiêm trọng: ghi log rồi khởi động lại */
static void fatal_init_error(const char *what, esp_err_t err)
{
    // cppcheck-suppress [misra-c2012-10.1, misra-c2012-10.4]
    ESP_LOGE(TAG, "%s failed: %s", what, esp_err_to_name(err));
    esp_restart();
}

/* Cấu hình chân ra, đặt mức ban đầu trước và sau khi cấu hình */
static esp_err_t config_output(uint32_t pin, uint32_t level)
{
    const gpio_config_t cfg = {
        .pin_bit_mask = ((uint64_t)1U << pin),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    esp_err_t err = gpio_set_level((gpio_num_t)pin, level);
    if (err == ESP_OK) {
        err = gpio_config(&cfg);
    }
    if (err == ESP_OK) {
        err = gpio_set_level((gpio_num_t)pin, level);
    }
    return err;
}

/* Bật/tắt còi */
static void buzzer_write(bool on)
{
    const esp_err_t err = gpio_set_level((gpio_num_t)PIN_ALERT_BUZZER,
                                         on ? BUZZER_ACTIVE_LEVEL : BUZZER_OFF_LEVEL);
    if (err != ESP_OK) {
        // cppcheck-suppress [misra-c2012-10.1, misra-c2012-10.4]
        ESP_LOGW(TAG, "buzzer gpio: %s", esp_err_to_name(err));
    }
}

/* Bật/tắt LED */
static void led_write(bool on)
{
    const esp_err_t err = gpio_set_level((gpio_num_t)PIN_ALERT_LED, on ? 1U : 0U);
    if (err != ESP_OK) {
        // cppcheck-suppress [misra-c2012-10.1, misra-c2012-10.4]
        ESP_LOGW(TAG, "led gpio: %s", esp_err_to_name(err));
    }
}

/* Thời gian từ lúc khởi động (ms) */
static uint32_t now_ms(void)
{
    const int64_t ms = esp_timer_get_time() / (int64_t)US_PER_MS;
    return (uint32_t)ms;
}

/* Đăng ký task hiện tại với watchdog */
static bool wdt_subscribe(const char *name)
{
    const esp_err_t err = esp_task_wdt_add(NULL);
    if (err != ESP_OK) {
        // cppcheck-suppress [misra-c2012-10.1, misra-c2012-10.4]
        ESP_LOGE(TAG, "esp_task_wdt_add(%s): %s", name, esp_err_to_name(err));
    }
    return (err == ESP_OK);
}

/* Báo watchdog nếu đã đăng ký */
static void wdt_feed(bool subscribed)
{
    if (subscribed) {
        const esp_err_t err = esp_task_wdt_reset();
        if (err != ESP_OK) {
            // cppcheck-suppress [misra-c2012-10.1, misra-c2012-10.4]
            ESP_LOGW(TAG, "esp_task_wdt_reset: %s", esp_err_to_name(err));
        }
    }
}

/* Tên nguyên nhân khởi động lại */
static const char *reset_reason_name(esp_reset_reason_t reason)
{
    const char *name = "other";
    switch (reason) {
    case ESP_RST_POWERON:
        name = "power-on";
        break;
    case ESP_RST_EXT:
        name = "external pin";
        break;
    case ESP_RST_SW:
        name = "software (esp_restart)";
        break;
    case ESP_RST_PANIC:
        name = "panic";
        break;
    case ESP_RST_INT_WDT:
        name = "interrupt watchdog";
        break;
    case ESP_RST_TASK_WDT:
        name = "task watchdog";
        break;
    case ESP_RST_WDT:
        name = "other watchdog";
        break;
    case ESP_RST_BROWNOUT:
        name = "brownout";
        break;
    case ESP_RST_DEEPSLEEP:
        name = "deep sleep";
        break;
    default:
        name = "other";
        break;
    }
    return name;
}

/* Đưa sự kiện vào hàng đợi; đầy thì bỏ và ghi log tối đa 1 lần/giây */
static void enqueue_event(const event_t *ev, uint32_t *last_log_ms, bool *logged_once)
{
    if (xQueueSend(xAlertQueue, ev, 0) != pdTRUE) {
        static uint32_t s_queue_drop = 0U;
        s_queue_drop++;
        const uint32_t now = now_ms();
        if (!*logged_once || ((uint32_t)(now - *last_log_ms) >= QUEUE_DROP_LOG_PERIOD_MS)) {
            // cppcheck-suppress [misra-c2012-10.1, misra-c2012-10.4]
            ESP_LOGW(TAG, "alert queue full, dropped %" PRIu32, s_queue_drop);
            *last_log_ms = now;
            *logged_once = true;
        }
    }
}

/* Ghi tốc độ lớn nhất và TTC nhỏ nhất kể từ lần lấy trước */
static void peak_record(const motion_t *m)
{
    const int32_t mag = (m->speed_cm_s < 0) ? -(int32_t)m->speed_cm_s : (int32_t)m->speed_cm_s;
    taskENTER_CRITICAL(&s_peak_mux);
    const int32_t peak_mag = (s_peak_spd < 0) ? -(int32_t)s_peak_spd : (int32_t)s_peak_spd;
    if (m->speed_valid && (!s_peak_spd_set || (mag > peak_mag))) {
        s_peak_spd = m->speed_cm_s;
        s_peak_spd_set = true;
    }
    if (m->ttc_ms < s_peak_ttc) {
        s_peak_ttc = m->ttc_ms;
        s_peak_ttc_spd = m->speed_cm_s;
    }
    taskEXIT_CRITICAL(&s_peak_mux);
}

/* Lấy giá trị đỉnh vào bản số liệu rồi xóa */
static void peak_take(telemetry_t *t)
{
    taskENTER_CRITICAL(&s_peak_mux);
    const bool spd_set = s_peak_spd_set;
    const int16_t spd = s_peak_spd;
    const uint16_t ttc = s_peak_ttc;
    const int16_t ttc_spd = s_peak_ttc_spd;
    s_peak_spd_set = false;
    s_peak_spd = 0;
    s_peak_ttc = (uint16_t)TTC_NONE;
    s_peak_ttc_spd = 0;
    taskEXIT_CRITICAL(&s_peak_mux);
    if (!t->fault) {
        if (ttc != (uint16_t)TTC_NONE) {
            t->ttc = ttc;
            t->spd = ttc_spd;
        } else if (spd_set) {
            t->spd = spd;
        } else {
        }
    }
}

/* Ghi số liệu mới nhất vào hộp thư telemetry (ghi đè, không chờ) */
static void publish_telemetry(const fsm_input_t *in, const fsm_output_t *out)
{
    const telemetry_t t = {
        .up_ms = in->now_ms,
        .raw_cm = in->raw_cm,
        .dist_cm = out->sensor_fault ? (uint16_t)DIST_FAULT_CM : in->dist_cm,
        .level = out->level,
        .state = (uint8_t)out->state,
        .fault = out->sensor_fault,
        .rssi = 0,
        .heap = 0U,
        .spd = (in->motion.speed_valid && !out->sensor_fault) ? in->motion.speed_cm_s : (int16_t)0,
        .ttc = out->sensor_fault ? (uint16_t)TTC_NONE : in->motion.ttc_ms,
        .bg = (in->motion.bg_valid && !out->sensor_fault) ? in->motion.bg_cm : (uint16_t)0U,
        .why = out->why,
        .cfg = (uint8_t)TLM_CFG,
    };
    (void)xQueueOverwrite(xTelemetryBox, &t);
}

/* Task đo (50 ms): đo -> lọc -> FSM -> LED/còi -> đẩy sự kiện vào hàng đợi,
   mỗi TELEMETRY_PERIOD_MS ghi số liệu vào hộp thư telemetry */
static void task_sensor_fsm(void *arg)
{
    (void)arg;
    TickType_t last_wake = xTaskGetTickCount();
    uint16_t dist_cm = 0U;
    bool fault_prev = false;
    uint32_t drop_log_ms = 0U;
    bool drop_logged = false;
    uint32_t tlm_ms = 0U;
    uint16_t bg_prev_cm = 0U;
    uint8_t level_prev = 0U;
    const bool wdt_on = wdt_subscribe("sensor_fsm");
    for (;;) {
        fsm_input_t in;
        event_t ev;
        fsm_output_t out;
        uint16_t raw_cm = 0U;
        in.now_ms = now_ms();
        const bool valid = (sensor_read_cm(&raw_cm) == ESP_OK);
        const int64_t t0_us = esp_timer_get_time();
        bool ready = false;
        if (valid) {
            ready = filter_update(raw_cm, &dist_cm);
        }
        in.sample_valid = valid;
        in.filter_ready = ready;
        in.raw_cm = valid ? raw_cm : 0U;
        in.dist_cm = dist_cm;
        ai_result_t ai;
        while (xQueueReceive(xAiResult, &ai, 0) == pdTRUE) {
            motion_note_ai(ai.photo_ms, ai.score_pct);
        }
        motion_update(valid && ready, dist_cm, in.now_ms, &in.motion);
        if (in.motion.want_ai) {
            const uint8_t request = 1U;
            (void)xQueueOverwrite(xAiRequest, &request);
        }
        const bool has_ev = fsm_step(&in, &ev, &out);
        const int64_t exec_i64 = esp_timer_get_time() - t0_us;
        if (!out.sensor_fault) {
            peak_record(&in.motion);
        }
        const uint32_t exec_us = (uint32_t)exec_i64;
        if (out.reset_filter) {
            filter_reset();
            motion_reset();
        }
        led_write(out.led_on);
        buzzer_write(out.buzzer_on);
        if (out.sensor_fault && !fault_prev) {
            // cppcheck-suppress [misra-c2012-10.1, misra-c2012-10.4]
            ESP_LOGE(TAG, "sensor fault (> %" PRIu32 " bad samples)", (uint32_t)SENSOR_FAULT_LIMIT);
        } else if (!out.sensor_fault && fault_prev) {
            // cppcheck-suppress [misra-c2012-10.1, misra-c2012-10.4]
            ESP_LOGW(TAG, "sensor recovered");
        } else {
        }
        fault_prev = out.sensor_fault;
        const uint16_t bg_now = in.motion.bg_valid ? in.motion.bg_cm : 0U;
        if ((bg_now != 0U) && (bg_now != bg_prev_cm)) {
            // cppcheck-suppress [misra-c2012-10.1, misra-c2012-10.4]
            ESP_LOGI(TAG, "background learned: %" PRIu32 " cm", (uint32_t)bg_now);
        } else if ((bg_now == 0U) && (bg_prev_cm != 0U) && !out.sensor_fault) {
            // cppcheck-suppress [misra-c2012-10.1, misra-c2012-10.4]
            ESP_LOGI(TAG, "background cleared (was %" PRIu32 " cm, now %" PRIu32 " cm)",
                     (uint32_t)bg_prev_cm, (uint32_t)dist_cm);
        } else {
        }
        bg_prev_cm = bg_now;
        if ((out.level > level_prev) && ((out.why & FSM_WHY_TTC) != 0U)) {
            // cppcheck-suppress [misra-c2012-10.1, misra-c2012-10.4]
            ESP_LOGW(TAG, "TTC %" PRIu32 " ms (%" PRId32 " cm/s, %" PRIu32 " cm) -> level %" PRIu32,
                     (uint32_t)in.motion.ttc_ms, (int32_t)in.motion.speed_cm_s, (uint32_t)dist_cm,
                     (uint32_t)out.level);
        }
        level_prev = out.level;
        if (has_ev) {
            enqueue_event(&ev, &drop_log_ms, &drop_logged);
        }
        if ((uint32_t)(in.now_ms - tlm_ms) >= TELEMETRY_PERIOD_MS) {
            tlm_ms = in.now_ms;
            publish_telemetry(&in, &out);
        }
        comm_uart_send_measure(&in, &out, exec_us);
        sensor_echo_t echo;
        sensor_last_echo(&echo);
        comm_uart_send_echo(in.now_ms, &echo);
        wdt_feed(wdt_on);
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(SCAN_PERIOD_MS));
    }
}

/* Chụp một ảnh mới; true nếu *fb có ảnh */
static bool take_photo(camera_fb_t **fb, uint32_t *photo_ms, bool wdt_on)
{
    *photo_ms = now_ms();
    const bool ok = camera_is_available() && (camera_capture(fb) == ESP_OK);
    wdt_feed(wdt_on);
    return ok;
}

/* Nhận diện người trên một ảnh và báo điểm cho task đo */
static person_result_t run_ai(const camera_fb_t *fb, uint32_t photo_ms, bool wdt_on)
{
    person_result_t ai = { .score_pct = -1, .ms = 0U };
#if (AI_ENABLED == 1)
    if (person_is_available()) {
        (void)person_detect_jpeg(fb, &ai);
        wdt_feed(wdt_on);
        // cppcheck-suppress [misra-c2012-10.1, misra-c2012-10.4]
        ESP_LOGI(TAG, "person %d%% (%" PRIu32 " ms)", (int)ai.score_pct, ai.ms);
        comm_uart_send_ai_stat(photo_ms, ai.ms, (int32_t)ai.score_pct);
        if (ai.score_pct >= 0) {
            const ai_result_t result = { .photo_ms = photo_ms, .score_pct = (int16_t)ai.score_pct };
            (void)xQueueSend(xAiResult, &result, 0);
        }
    }
#else
    (void)fb;
    (void)photo_ms;
    (void)wdt_on;
#endif
    return ai;
}

/* Chụp và chạy AI để quyết định việc học nền, không gửi ảnh */
static void check_photo(bool wdt_on)
{
    camera_fb_t *fb = NULL;
    uint32_t photo_ms = 0U;
    if (person_is_available() && take_photo(&fb, &photo_ms, wdt_on)) {
        (void)run_ai(fb, photo_ms, wdt_on);
        camera_release(fb);
    }
}

/* Nhận diện người, gửi ảnh qua Wi-Fi rồi trả bộ đệm cho camera */
static void upload_photo(camera_fb_t *fb, uint32_t photo_ms, const telemetry_t *t, bool manual, bool wdt_on)
{
    static uint32_t s_fail = 0U;
    const person_result_t ai = run_ai(fb, photo_ms, wdt_on);
    const esp_err_t err = photo_upload(fb, t->up_ms, t->dist_cm, t->level, manual, ai.score_pct, ai.ms);
    wdt_feed(wdt_on);
    if (err != ESP_OK) {
        s_fail++;
        // cppcheck-suppress [misra-c2012-10.1, misra-c2012-10.4]
        ESP_LOGW(TAG, "photo_upload: %s (fail #%" PRIu32 ")", esp_err_to_name(err), s_fail);
    }
    camera_release(fb);
    comm_uart_send_mem_stat(t->up_ms);
}

/* Một sự kiện: chụp nếu FSM yêu cầu, POST /api/event, rồi gửi ảnh */
static void handle_event(const event_t *ev, bool wdt_on)
{
    static char s_json[JSON_BUF_LEN];
    camera_fb_t *fb = NULL;
    uint32_t photo_ms = 0U;
    const bool cam_ok = ev->capture && take_photo(&fb, &photo_ms, wdt_on);
    const size_t len = tlm_format_event(ev, cam_ok, s_json, sizeof(s_json));
    if (len > 0U) {
        const esp_err_t err = comm_http_post_json("/api/event", s_json, len, NULL, 0U);
        wdt_feed(wdt_on);
        if ((err != ESP_OK) && (err != ESP_ERR_INVALID_STATE)) {
            // cppcheck-suppress [misra-c2012-10.1, misra-c2012-10.4]
            ESP_LOGW(TAG, "post event: %s", esp_err_to_name(err));
        }
    }
    if (cam_ok) {
        const telemetry_t t = {
            .up_ms = ev->ts_ms, .raw_cm = ev->dist_cm, .dist_cm = ev->dist_cm, .level = ev->level,
            .state = 0U, .fault = false, .rssi = 0, .heap = 0U,
        };
        upload_photo(fb, photo_ms, &t, false, wdt_on);
    }
}

/* Lấy số liệu mới nhất, thêm RSSI và heap, POST /api/telemetry.
   Trả true nếu server trả lệnh "snap" (chụp ngay). */
static bool send_telemetry(telemetry_t *t, bool wdt_on)
{
    static char s_json[JSON_BUF_LEN];
    static char s_reply[JSON_REPLY_LEN];
    static esp_err_t s_prev_err = ESP_OK;
    bool snap = false;
    if (xQueuePeek(xTelemetryBox, t, 0) == pdTRUE) {
        peak_take(t);
        t->rssi = comm_wifi_rssi();
        t->heap = (uint32_t)heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
        const size_t len = tlm_format_telemetry(t, s_json, sizeof(s_json));
        esp_err_t err = ESP_ERR_INVALID_SIZE;
        if (len > 0U) {
            err = comm_http_post_json("/api/telemetry", s_json, len, s_reply, sizeof(s_reply));
        }
        wdt_feed(wdt_on);
        if ((err != s_prev_err) && (err != ESP_ERR_INVALID_STATE)) {
            // cppcheck-suppress [misra-c2012-10.1, misra-c2012-10.4]
            ESP_LOGW(TAG, "post telemetry: %s", esp_err_to_name(err));
        }
        s_prev_err = err;
        snap = (err == ESP_OK) && (strncmp(s_reply, "snap", 4U) == 0);
    }
    return snap;
}

/* Task mạng: gửi sự kiện (kèm ảnh ở mức 2) ngay khi có, gửi telemetry mỗi TELEMETRY_PERIOD_MS,
   chụp ngay khi server yêu cầu */
static void task_comm_network(void *arg)
{
    (void)arg;
    const bool wdt_on = wdt_subscribe("comm_network");
    uint32_t tlm_ms = 0U;
    telemetry_t tlm;
    (void)memset(&tlm, 0, sizeof(tlm));
#if (TEST_HOOK_HANG_COMM == 1)
    const uint32_t hook_start_ms = now_ms();
#endif
    for (;;) {
        wdt_feed(wdt_on);
#if (TEST_HOOK_HANG_COMM == 1)
        if ((uint32_t)(now_ms() - hook_start_ms) >= TEST_HOOK_HANG_AFTER_MS) {
            ESP_LOGW(TAG, "TEST_HOOK_HANG_COMM: comm_network hangs now");
            for (;;) {
            }
        }
#endif
        event_t ev;
        if (xQueueReceive(xAlertQueue, &ev, pdMS_TO_TICKS(COMM_POLL_MS)) == pdTRUE) {
            handle_event(&ev, wdt_on);
        }
        uint8_t request;
        if (xQueueReceive(xAiRequest, &request, 0) == pdTRUE) {
            check_photo(wdt_on);
        }
        const uint32_t now = now_ms();
        if ((uint32_t)(now - tlm_ms) >= TELEMETRY_PERIOD_MS) {
            tlm_ms = now;
            camera_fb_t *fb = NULL;
            uint32_t photo_ms = 0U;
            if (send_telemetry(&tlm, wdt_on) && take_photo(&fb, &photo_ms, wdt_on)) {
                upload_photo(fb, photo_ms, &tlm, true, wdt_on);
            }
        }
    }
}

void app_main(void);

/* Khởi tạo GPIO, UART, cảm biến, lọc, FSM, camera, Wi-Fi rồi tạo hai task */
void app_main(void)
{
    esp_err_t err = config_output(PIN_ALERT_BUZZER, BUZZER_OFF_LEVEL);
    if (err != ESP_OK) {
        fatal_init_error("buzzer gpio", err);
    }
    err = comm_uart_init();
    if (err != ESP_OK) {
        fatal_init_error("comm_uart_init", err);
    }
    const esp_reset_reason_t reason = esp_reset_reason();
    if (reason != ESP_RST_POWERON) {
        // cppcheck-suppress [misra-c2012-10.1, misra-c2012-10.4]
        ESP_LOGW(TAG, "reset reason: %s (%" PRId32 ")", reset_reason_name(reason), (int32_t)reason);
    }
    err = config_output(PIN_ALERT_LED, 0U);
    if (err != ESP_OK) {
        fatal_init_error("led gpio", err);
    }
    err = sensor_init();
    if (err != ESP_OK) {
        fatal_init_error("sensor_init", err);
    }
    filter_reset();
    motion_reset();
    fsm_init();
    err = camera_init();
    if (err != ESP_OK) {
        // cppcheck-suppress [misra-c2012-10.1, misra-c2012-10.4]
        ESP_LOGE(TAG, "camera_init failed: %s (no images)", esp_err_to_name(err));
    }
#if (AI_ENABLED == 1)
    err = person_init();
    if (err == ESP_OK) {
        person_selftest();
    } else {
        // cppcheck-suppress [misra-c2012-10.1, misra-c2012-10.4]
        ESP_LOGE(TAG, "person_init failed: %s (no AI labels)", esp_err_to_name(err));
    }
    // cppcheck-suppress [misra-c2012-10.1, misra-c2012-10.4]
    ESP_LOGI(TAG, "free internal RAM after AI: %u bytes",
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
#endif
    err = comm_wifi_init();
    if (err != ESP_OK) {
        // cppcheck-suppress [misra-c2012-10.1, misra-c2012-10.4]
        ESP_LOGE(TAG, "comm_wifi_init failed: %s (no upload)", esp_err_to_name(err));
    }
    xAlertQueue = xQueueCreate(ALERT_QUEUE_LEN, sizeof(event_t));
    xTelemetryBox = xQueueCreate(1U, sizeof(telemetry_t));
    xAiResult = xQueueCreate(AI_RESULT_QUEUE_LEN, sizeof(ai_result_t));
    xAiRequest = xQueueCreate(1U, sizeof(uint8_t));
    if ((xAlertQueue == NULL) || (xTelemetryBox == NULL) || (xAiResult == NULL) || (xAiRequest == NULL)) {
        fatal_init_error("xQueueCreate", ESP_ERR_NO_MEM);
    }
    BaseType_t ok = xTaskCreatePinnedToCore(task_comm_network, "comm_network", TASK_COMM_STACK,
                                            NULL, TASK_COMM_PRIO, NULL, TASK_COMM_CORE);
    if (ok != pdPASS) {
        fatal_init_error("xTaskCreate comm_network", ESP_ERR_NO_MEM);
    }
    ok = xTaskCreatePinnedToCore(task_sensor_fsm, "sensor_fsm", TASK_SENSOR_STACK,
                                 NULL, TASK_SENSOR_PRIO, NULL, TASK_SENSOR_CORE);
    if (ok != pdPASS) {
        fatal_init_error("xTaskCreate sensor_fsm", ESP_ERR_NO_MEM);
    }
    // cppcheck-suppress [misra-c2012-10.1, misra-c2012-10.4]
    ESP_LOGI(TAG, "started, IDF %s, FILTER_ENABLED=%" PRId32, esp_get_idf_version(),
             (int32_t)FILTER_ENABLED);
}
