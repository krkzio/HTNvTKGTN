#include "comm_uart.h"
#include <inttypes.h>

// cppcheck-suppress misra-c2012-21.6
#include <stdio.h>
#include "driver/uart.h"
#include "driver/uart_vfs.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "app_config.h"

static const char *TAG = "comm_uart";

/* Cài driver UART0 115200 8N1 và cho printf đi qua driver */
esp_err_t comm_uart_init(void)
{
    const uart_config_t cfg = {
        .baud_rate = (int)UART_BAUD_RATE,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    esp_err_t err = uart_param_config(UART_NUM_0, &cfg);
    if (err != ESP_OK) {
        // cppcheck-suppress [misra-c2012-10.1, misra-c2012-10.4]
        ESP_LOGE(TAG, "uart_param_config: %s", esp_err_to_name(err));
    } else {
        err = uart_driver_install(UART_NUM_0, (int)UART_RX_BUF_LEN, (int)UART_TX_BUF_LEN, 0, NULL, 0);
        if (err != ESP_OK) {
            // cppcheck-suppress [misra-c2012-10.1, misra-c2012-10.4]
            ESP_LOGE(TAG, "uart_driver_install: %s", esp_err_to_name(err));
        }
    }
    if (err == ESP_OK) {
        uart_vfs_dev_use_driver(UART_NUM_0);
        esp_log_level_set("*", APP_LOG_LEVEL);
    }
    return err;
}

/* In dòng #M: khoảng cách thô/lọc, mức, trạng thái, thời gian xử lý */
void comm_uart_send_measure(const fsm_input_t *in, const fsm_output_t *out, uint32_t exec_us)
{
#if (MEASURE_LOG_ENABLED == 1)
    if ((in != NULL) && (out != NULL)) {
        (void)printf("#M,TS=%" PRIu32 ",RAW=%" PRIu32 ",FILT=%" PRIu32 ",LVL=%" PRIu32
                     ",ST=%" PRIu32 ",F=%" PRIu32 ",US=%" PRIu32 ",SPD=%" PRId32
                     ",TTC=%" PRIu32 ",BG=%" PRIu32 ",WHY=%" PRIu32 "\n",
                     in->now_ms, (uint32_t)in->raw_cm, (uint32_t)in->dist_cm,
                     (uint32_t)out->level, (uint32_t)out->state,
                     out->sensor_fault ? (uint32_t)1U : (uint32_t)0U, exec_us,
                     in->motion.speed_valid ? (int32_t)in->motion.speed_cm_s : (int32_t)0,
                     (uint32_t)in->motion.ttc_ms,
                     in->motion.bg_valid ? (uint32_t)in->motion.bg_cm : (uint32_t)0U,
                     (uint32_t)out->why);
    }
#else
    (void)in;
    (void)out;
    (void)exec_us;
#endif
}

/* In dòng #E: chân Echo có lên, có xuống không, sau bao lâu */
void comm_uart_send_echo(uint32_t ts_ms, const sensor_echo_t *echo)
{
#if (MEASURE_LOG_ENABLED == 1)
    if (echo != NULL) {
        (void)printf("#E,TS=%" PRIu32 ",BUSY=%" PRIu32 ",UP=%d,RISE=%" PRIu32 ",DOWN=%d,W=%" PRIu32 "\n",
                     ts_ms, echo->busy_ms, echo->rose ? 1 : 0, echo->rise_us, echo->fell ? 1 : 0,
                     echo->width_us);
    }
#else
    (void)ts_ms;
    (void)echo;
#endif
}

/* In dòng #H: thời gian gửi HTTP, kích thước ảnh, mã trả về */
void comm_uart_send_http_stat(uint32_t ts_ms, uint32_t http_ms, uint32_t len, int32_t status)
{
#if (MEASURE_LOG_ENABLED == 1)
    (void)printf("#H,TS=%" PRIu32 ",MS=%" PRIu32 ",LEN=%" PRIu32 ",HTTP=%" PRId32 "\n",
                 ts_ms, http_ms, len, status);
#else
    (void)ts_ms;
    (void)http_ms;
    (void)len;
    (void)status;
#endif
}

/* In dòng #A: thời gian AI và điểm "có người" */
void comm_uart_send_ai_stat(uint32_t ts_ms, uint32_t ai_ms, int32_t score_pct)
{
#if (MEASURE_LOG_ENABLED == 1)
    (void)printf("#A,TS=%" PRIu32 ",MS=%" PRIu32 ",SCORE=%" PRId32 "\n", ts_ms, ai_ms, score_pct);
#else
    (void)ts_ms;
    (void)ai_ms;
    (void)score_pct;
#endif
}

/* In dòng #P: bộ nhớ PSRAM và heap còn trống */
void comm_uart_send_mem_stat(uint32_t ts_ms)
{
#if (MEASURE_LOG_ENABLED == 1)
    const uint32_t psram = (uint32_t)heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    const uint32_t heap = (uint32_t)heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    (void)printf("#P,TS=%" PRIu32 ",PSRAM=%" PRIu32 ",HEAP=%" PRIu32 "\n", ts_ms, psram, heap);
#else
    (void)ts_ms;
#endif
}
