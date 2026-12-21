#ifndef TELEMETRY_H
#define TELEMETRY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "fsm.h"

/* Số liệu gửi về PC mỗi TELEMETRY_PERIOD_MS */
typedef struct {
    uint32_t up_ms;
    uint16_t raw_cm;
    uint16_t dist_cm;
    uint8_t  level;
    uint8_t  state;
    bool     fault;
    int8_t   rssi;
    uint32_t heap;
    int16_t  spd;
    uint16_t ttc;
    uint16_t bg;
    uint8_t  why;
    uint8_t  cfg;
} telemetry_t;

/* Dựng JSON telemetry vào buf; trả độ dài, 0 nếu lỗi hoặc tràn */
size_t tlm_format_telemetry(const telemetry_t *t, char *buf, size_t buf_len);

/* Dựng JSON sự kiện vào buf; trả độ dài, 0 nếu lỗi hoặc tràn */
size_t tlm_format_event(const event_t *ev, bool cam_ok, char *buf, size_t buf_len);

#endif
