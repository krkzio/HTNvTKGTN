#include "telemetry.h"
#include <inttypes.h>
// cppcheck-suppress misra-c2012-21.6
#include <stdio.h>
#include "app_config.h"

#define TLM_LEVEL_DANGER    (2U)

/* Kiểm tra kết quả snprintf: trả độ dài nếu vừa bộ đệm, ngược lại 0 */
static size_t fit(int n, size_t buf_len)
{
    size_t len = 0U;
    if ((n > 0) && ((size_t)n < buf_len)) {
        len = (size_t)n;
    }
    return len;
}

/* {"up":..,"raw":..,"dist":..,"level":..,"state":..,"fault":0/1,"rssi":..,"heap":..,
    "spd":..,"ttc":..,"bg":..,"why":..,"cfg":..} */
size_t tlm_format_telemetry(const telemetry_t *t, char *buf, size_t buf_len)
{
    size_t len = 0U;
    if ((t != NULL) && (buf != NULL) && (buf_len != 0U)) {
        const int n = snprintf(buf, buf_len,
                               "{\"up\":%" PRIu32 ",\"raw\":%" PRIu32 ",\"dist\":%" PRIu32
                               ",\"level\":%" PRIu32 ",\"state\":%" PRIu32 ",\"fault\":%" PRIu32
                               ",\"rssi\":%" PRId32 ",\"heap\":%" PRIu32
                               ",\"spd\":%" PRId32 ",\"ttc\":%" PRIu32 ",\"bg\":%" PRIu32
                               ",\"why\":%" PRIu32 ",\"cfg\":%" PRIu32 "}",
                               t->up_ms, (uint32_t)t->raw_cm, (uint32_t)t->dist_cm,
                               (uint32_t)t->level, (uint32_t)t->state,
                               t->fault ? (uint32_t)1U : (uint32_t)0U,
                               (int32_t)t->rssi, t->heap,
                               (int32_t)t->spd, (uint32_t)t->ttc, (uint32_t)t->bg,
                               (uint32_t)t->why, (uint32_t)t->cfg);
        len = fit(n, buf_len);
    }
    return len;
}

/* {"up":..,"dist":..,"level":..,"cam":0/1,"why":..}; lỗi cảm biến luôn dist=0, level=0, cam=0.
   cam=1 chỉ ở mức 2. */
size_t tlm_format_event(const event_t *ev, bool cam_ok, char *buf, size_t buf_len)
{
    size_t len = 0U;
    if ((ev != NULL) && (buf != NULL) && (buf_len != 0U)) {
        const bool fault = (ev->dist_cm == DIST_FAULT_CM);
        const uint32_t level = fault ? 0U : (uint32_t)ev->level;
        const bool cam = cam_ok && !fault && (level == TLM_LEVEL_DANGER);
        const int n = snprintf(buf, buf_len,
                               "{\"up\":%" PRIu32 ",\"dist\":%" PRIu32 ",\"level\":%" PRIu32
                               ",\"cam\":%" PRIu32 ",\"why\":%" PRIu32 "}",
                               ev->ts_ms, (uint32_t)ev->dist_cm, level,
                               cam ? (uint32_t)1U : (uint32_t)0U,
                               fault ? (uint32_t)0U : (uint32_t)ev->why);
        len = fit(n, buf_len);
    }
    return len;
}
