#ifndef FSM_H
#define FSM_H

#include <stdbool.h>
#include <stdint.h>
#include "app_config.h"
#include "motion.h"

/* Lý do của mức hiện tại */
#define FSM_WHY_ZONE    (0x01U)
#define FSM_WHY_TTC     (0x02U)
#define FSM_WHY_CRIT    (0x04U)
#define FSM_WHY_BG      (0x08U)

/* Sự kiện gửi từ task đo sang task mạng */
typedef struct {
    uint32_t ts_ms;
    uint16_t dist_cm;
    uint8_t  level;
    bool     capture;
    uint8_t  why;
} event_t;

/* Đầu vào FSM mỗi chu kỳ */
typedef struct {
    bool     sample_valid;
    bool     filter_ready;
    uint16_t raw_cm;
    uint16_t dist_cm;
    uint32_t now_ms;
    motion_t motion;
} fsm_input_t;

/* Đầu ra FSM: LED, còi, mức, trạng thái */
typedef struct {
    bool        led_on;
    bool        buzzer_on;
    bool        reset_filter;
    bool        sensor_fault;
    uint8_t     level;
    fsm_state_t state;
    uint8_t     why;
} fsm_output_t;

/* Đưa FSM về trạng thái ban đầu */
void fsm_init(void);

/* Chạy một chu kỳ FSM; true nếu có sự kiện cần gửi (ghi vào ev) */
bool fsm_step(const fsm_input_t *in, event_t *ev, fsm_output_t *out);

#endif
