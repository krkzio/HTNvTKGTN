#ifndef COMM_UART_H
#define COMM_UART_H

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "fsm.h"
#include "sensor_drv.h"

/* Cài driver UART0 */
esp_err_t comm_uart_init(void);

/* Dòng đo #M, #H, #P (chỉ khi MEASURE_LOG_ENABLED=1) */
void comm_uart_send_measure(const fsm_input_t *in, const fsm_output_t *out, uint32_t exec_us);
void comm_uart_send_echo(uint32_t ts_ms, const sensor_echo_t *echo);
void comm_uart_send_http_stat(uint32_t ts_ms, uint32_t http_ms, uint32_t len, int32_t status);
void comm_uart_send_mem_stat(uint32_t ts_ms);

/* Dòng #A: điểm "có người" và thời gian AI (chỉ khi MEASURE_LOG_ENABLED=1) */
void comm_uart_send_ai_stat(uint32_t ts_ms, uint32_t ai_ms, int32_t score_pct);

#endif
