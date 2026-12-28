#ifndef APP_CONFIG_H
#define APP_CONFIG_H

/* Chân GPIO: cảm biến, còi, LED */
#define PIN_HC_TRIG             (14U)
#define PIN_HC_ECHO             (13U)
#define PIN_ALERT_BUZZER        (15U)
#define PIN_ALERT_LED           (2U)

/* Mức logic bật còi (1: kích mức cao, 0: kích mức thấp) */
#ifndef BUZZER_ACTIVE_LEVEL
#define BUZZER_ACTIVE_LEVEL     (1U)
#endif

/* Chân camera OV3660 trên board AI-Thinker */
#define CAM_PIN_PWDN            (32)
#define CAM_PIN_RESET           (-1)
#define CAM_PIN_XCLK            (0)
#define CAM_PIN_SIOD            (26)
#define CAM_PIN_SIOC            (27)
#define CAM_PIN_D7              (35)
#define CAM_PIN_D6              (34)
#define CAM_PIN_D5              (39)
#define CAM_PIN_D4              (36)
#define CAM_PIN_D3              (21)
#define CAM_PIN_D2              (19)
#define CAM_PIN_D1              (18)
#define CAM_PIN_D0              (5)
#define CAM_PIN_VSYNC           (25)
#define CAM_PIN_HREF            (23)
#define CAM_PIN_PCLK            (22)
#define CAM_XCLK_FREQ_HZ        (20000000)
#define CAM_SENSOR_ENABLE       (1)

/* Đo khoảng cách HC-SR04P */
#ifndef SCAN_PERIOD_MS
#define SCAN_PERIOD_MS          (50U)
#endif
#define TRIG_PULSE_US           (10U)
#define ECHO_TIMEOUT_US         (25000U)
#define ECHO_SOUND_SPEED_M_S    (343U)
#define ECHO_CM_DIVISOR         (20000U)
#define US_PER_MS               (1000U)
#define DIST_MIN_CM             (2U)
#define DIST_MAX_CM             (400U)
#define DIST_FAULT_CM           (0U)

/* Bộ lọc: 1 = bản B4 (lọc + trễ ngưỡng), 0 = bản B3 */
#ifndef FILTER_ENABLED
#define FILTER_ENABLED          (1)
#endif
#define FILTER_WIN_SIZE         (5U)
#ifndef MEDIAN_ENABLED
#define MEDIAN_ENABLED          (1)
#endif
#if (FILTER_ENABLED == 1)
#define CONFIRM_CYCLES          (3U)
#define HYST_CM                 (10U)
#else
#define CONFIRM_CYCLES          (1U)
#define HYST_CM                 (0U)
#endif

/* Ngưỡng mức, lỗi cảm biến và thời gian của FSM */
#define DIST_DANGER_CM          (80U)
#define DIST_WARN_CM            (150U)
#define SENSOR_FAULT_LIMIT      (10U)
#define SENSOR_RECOVER_CYCLES   (5U)
#define COOLDOWN_MS             (2000U)
#define REPEAT_MS               (1000U)

/* Học nền và TTC */
#ifndef BG_ENABLED
#define BG_ENABLED              (1)
#endif
#ifndef TTC_ENABLED
#define TTC_ENABLED             (1)
#endif
#define SPEED_WIN_SAMPLES       (10U)
#define SPEED_MIN_APPROACH_CM_S (25)
#define SPEED_FIT_MAX_CM        (12)
#define TTC_WARN_MS             (3000U)
#define TTC_DANGER_MS           (1500U)
#define TTC_MAX_DIST_CM         (300U)
#define TTC_NONE                (65535U)
#define DIST_CRITICAL_CM        (30U)
#define BG_TOL_CM               (8U)
#define BG_LEARN_MS             (10000U)
#ifndef AI_ENABLED
#define AI_ENABLED              (1)
#endif
#ifndef BG_AI_GATE
#define BG_AI_GATE              (((AI_ENABLED == 1) && (BG_ENABLED == 1)) ? 1 : 0)
#endif
#ifndef BG_AI_PERSON_PCT
#define BG_AI_PERSON_PCT        (20)
#endif
#define BG_AI_CLEAR_MIN         (3U)
#define BG_AI_CHECK_MS          (3000U)
#define BG_AI_MAX_CM            (DIST_WARN_CM + HYST_CM + BG_TOL_CM)

/* Nhịp LED và còi */
#define LED_HEARTBEAT_ON_MS     (100U)
#define LED_HEARTBEAT_PERIOD_MS (1000U)
#define LED_FAULT_HALF_MS       (100U)
#define BUZZER_WARN_HALF_MS     (250U)
#define BUZZER_DANGER_HALF_MS   (100U)

/* UART (nạp code, log, dòng đo #M/#H/#P) */
#define UART_BAUD_RATE          (115200U)
#define UART_RX_BUF_LEN         (256U)
#define UART_TX_BUF_LEN         (1024U)

/* Bật dòng đo #M/#H/#P và mức log */
#ifndef MEASURE_LOG_ENABLED
#define MEASURE_LOG_ENABLED     (0)
#endif
#ifndef APP_LOG_LEVEL
#define APP_LOG_LEVEL           ESP_LOG_INFO
#endif

/* Wi-Fi kết nối lại (giãn dần từ MIN tới MAX) */
#define WIFI_RETRY_MIN_MS       (1000U)
#define WIFI_RETRY_MAX_MS       (30000U)

/* Móc thử watchdog: treo task mạng sau một khoảng thời gian */
#ifndef TEST_HOOK_HANG_COMM
#define TEST_HOOK_HANG_COMM     (0)
#endif
#define TEST_HOOK_HANG_AFTER_MS (10000U)

/* Gửi dữ liệu qua Wi-Fi: telemetry mỗi 500 ms, sự kiện, ảnh */
#define TELEMETRY_PERIOD_MS     (500U)
#define COMM_POLL_MS            (100U)
#define HTTP_JSON_TIMEOUT_MS    (500U)
#define JSON_BUF_LEN            (256U)
#define JSON_REPLY_LEN          (16U)

/* HTTP gửi ảnh */
#define HTTP_TIMEOUT_MS         (1000U)
#define HTTP_WRITE_CHUNK_BYTES  (4096U)
#define HTTP_URL_BUF_LEN        (48U)
#define HTTP_NUM_BUF_LEN        (12U)
#define HTTP_STATUS_OK_MIN      (200)
#define HTTP_STATUS_OK_MAX      (299)
#define HTTP_STATUS_NET_ERROR   (-1)

/* Ảnh camera */
#define CAM_FRAME_SIZE          FRAMESIZE_VGA
#define CAM_JPEG_QUALITY        (12U)
#define CAM_FB_COUNT            (1U)

/* AI nhận diện người */
#define AI_INPUT_SIZE           (96U)
#define AI_DECODE_W             (160U)
#define AI_DECODE_H             (120U)
#define AI_ARENA_BYTES          ((100U + 60U) * 1024U)

/* Task FreeRTOS và hàng đợi sự kiện */
#define TASK_SENSOR_STACK       (4096U)
#define TASK_COMM_STACK         (8192U)
#define TASK_SENSOR_PRIO        (10U)
#define TASK_COMM_PRIO          (5U)
#define TASK_SENSOR_CORE        (1)
#define TASK_COMM_CORE          (0)
#define AI_RESULT_QUEUE_LEN     (4U)
#define ALERT_QUEUE_LEN         (8U)
#define QUEUE_DROP_LOG_PERIOD_MS (1000U)

/* Trạng thái của FSM */
typedef enum {
    STATE_IDLE = 0,
    STATE_WARN = 1,
    STATE_ALERT = 2,
    STATE_COOLDOWN = 3
} fsm_state_t;

#endif
