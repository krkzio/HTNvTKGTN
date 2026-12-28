#include "motion.h"
#include <stddef.h>
#include "app_config.h"

#define MS_PER_S            (1000)
#define SPEED_LIMIT_CM_S    (1000)

/* Cửa sổ mẫu để tính tốc độ */
static uint32_t s_t_ms[SPEED_WIN_SAMPLES];
static uint16_t s_d_cm[SPEED_WIN_SAMPLES];
static uint8_t s_idx;
static uint8_t s_count;

/* Học nền */
static bool s_ref_set;
static uint16_t s_ref_cm;
static uint32_t s_ref_start_ms;
static bool s_bg_valid;
static uint16_t s_bg_cm;
#if (BG_AI_GATE == 1)
static uint8_t s_ai_clear;
static uint32_t s_ai_last_ms;
static uint32_t s_now_ms;
#endif

/* Kết quả gần nhất */
static motion_t s_last;

/* Trị tuyệt đối của hiệu hai số không dấu */
static uint16_t abs_diff(uint16_t a, uint16_t b)
{
    return (a > b) ? (uint16_t)(a - b) : (uint16_t)(b - a);
}

/* Tốc độ tiến lại (cm/s) từ hồi quy tuyến tính */
static bool estimate_speed(int16_t *out_speed)
{
    bool ok = false;
    if (s_count >= SPEED_WIN_SAMPLES) {
        const uint32_t t0 = s_t_ms[s_idx];
        int64_t sum_t = 0;
        int64_t sum_d = 0;
        int64_t sum_tt = 0;
        int64_t sum_td = 0;
        for (uint8_t i = 0U; i < SPEED_WIN_SAMPLES; i++) {
            const int64_t t = (int64_t)(uint32_t)(s_t_ms[i] - t0);
            const int64_t d = (int64_t)s_d_cm[i];
            sum_t += t;
            sum_d += d;
            sum_tt += t * t;
            sum_td += t * d;
        }
        const int64_t n = (int64_t)SPEED_WIN_SAMPLES;
        const int64_t den = (n * sum_tt) - (sum_t * sum_t);
        if (den > 0) {
            const int64_t num = (n * sum_td) - (sum_t * sum_d);
            int64_t v = (-num * (int64_t)MS_PER_S) / den;
            if (v > (int64_t)SPEED_LIMIT_CM_S) {
                v = (int64_t)SPEED_LIMIT_CM_S;
            } else if (v < -(int64_t)SPEED_LIMIT_CM_S) {
                v = -(int64_t)SPEED_LIMIT_CM_S;
            } else {
            }
            *out_speed = (int16_t)v;
            const int64_t scale = n * den;
            const int64_t limit = (int64_t)SPEED_FIT_MAX_CM * scale;
            bool straight = true;
            for (uint8_t i = 0U; i < SPEED_WIN_SAMPLES; i++) {
                const int64_t t = (int64_t)(uint32_t)(s_t_ms[i] - t0);
                const int64_t pred = (sum_d * den) + (num * ((n * t) - sum_t));
                int64_t r = ((int64_t)s_d_cm[i] * scale) - pred;
                if (r < 0) {
                    r = -r;
                }
                if (r > limit) {
                    straight = false;
                }
            }
            ok = straight;
        }
    }
    return ok;
}

/* Thời gian tới va chạm (ms) */
static uint16_t compute_ttc(bool speed_valid, int16_t speed_cm_s, uint16_t dist_cm)
{
    uint16_t ttc = (uint16_t)TTC_NONE;
    if (speed_valid && (speed_cm_s >= (int16_t)SPEED_MIN_APPROACH_CM_S) && (dist_cm <= TTC_MAX_DIST_CM)) {
        const uint32_t ms = ((uint32_t)dist_cm * (uint32_t)MS_PER_S) / (uint32_t)speed_cm_s;
        ttc = (ms < (uint32_t)TTC_NONE) ? (uint16_t)ms : (uint16_t)(TTC_NONE - 1U);
    }
    return ttc;
}

/* AI có cho phép học nền không */
static bool learn_allowed(void)
{
#if (BG_AI_GATE == 1)
    return (s_ref_cm > BG_AI_MAX_CM) || (s_ai_clear >= BG_AI_CLEAR_MIN);
#else
    return true;
#endif
}

/* Có cần xin ảnh kiểm tra không */
static bool check_due(uint32_t now_ms)
{
    bool due = false;
#if (BG_AI_GATE == 1)
    if (!s_bg_valid && (s_ref_cm <= BG_AI_MAX_CM) &&
        ((uint32_t)(now_ms - s_ai_last_ms) >= BG_AI_CHECK_MS)) {
        s_ai_last_ms = now_ms;
        due = true;
    }
#else
    (void)now_ms;
#endif
    return due;
}

/* Theo dõi đứng yên, học nền và quên nền */
static void update_background(uint16_t dist_cm, uint32_t now_ms)
{
    if (s_bg_valid && (abs_diff(dist_cm, s_bg_cm) > BG_TOL_CM)) {
        s_bg_valid = false;
        s_bg_cm = 0U;
    }
    if (!s_ref_set || (abs_diff(dist_cm, s_ref_cm) > BG_TOL_CM)) {
        s_ref_set = true;
        s_ref_cm = dist_cm;
        s_ref_start_ms = now_ms;
#if (BG_AI_GATE == 1)
        s_ai_clear = 0U;
        s_ai_last_ms = now_ms;
#endif
    } else if (!s_bg_valid && ((uint32_t)(now_ms - s_ref_start_ms) >= BG_LEARN_MS) &&
               learn_allowed()) {
        s_bg_valid = true;
        s_bg_cm = s_ref_cm;
    } else {
    }
}

/* Xóa bộ đệm tốc độ và nền */
void motion_reset(void)
{
    for (uint8_t i = 0U; i < SPEED_WIN_SAMPLES; i++) {
        s_t_ms[i] = 0U;
        s_d_cm[i] = 0U;
    }
    s_idx = 0U;
    s_count = 0U;
    s_ref_set = false;
    s_ref_cm = 0U;
    s_ref_start_ms = 0U;
    s_bg_valid = false;
    s_bg_cm = 0U;
#if (BG_AI_GATE == 1)
    s_ai_clear = 0U;
    s_ai_last_ms = 0U;
    s_now_ms = 0U;
#endif
    s_last.speed_cm_s = 0;
    s_last.speed_valid = false;
    s_last.ttc_ms = (uint16_t)TTC_NONE;
    s_last.bg_cm = 0U;
    s_last.bg_valid = false;
    s_last.is_bg = false;
    s_last.want_ai = false;
}

/* Báo kết quả AI của một ảnh cho phần học nền */
void motion_note_ai(uint32_t photo_ms, int16_t score_pct)
{
#if (BG_AI_GATE == 1)
    const bool fresh = s_ref_set && ((int32_t)(photo_ms - s_ref_start_ms) >= 0);
    if (fresh && (score_pct >= 0)) {
        s_ai_last_ms = s_now_ms;
        if (score_pct >= (int16_t)BG_AI_PERSON_PCT) {
            s_ai_clear = 0U;
            s_ref_start_ms = photo_ms;
        } else if (s_ai_clear < BG_AI_CLEAR_MIN) {
            s_ai_clear++;
        } else {
        }
    }
#else
    (void)photo_ms;
    (void)score_pct;
#endif
}

/* Thêm một mẫu và tính tốc độ, TTC, nền */
void motion_update(bool valid, uint16_t dist_cm, uint32_t now_ms, motion_t *out)
{
    if (out != NULL) {
        s_last.want_ai = false;
        if (valid) {
#if (BG_AI_GATE == 1)
            s_now_ms = now_ms;
#endif
            s_t_ms[s_idx] = now_ms;
            s_d_cm[s_idx] = dist_cm;
            s_idx = (uint8_t)((s_idx + 1U) % SPEED_WIN_SAMPLES);
            if (s_count < SPEED_WIN_SAMPLES) {
                s_count++;
            }
            update_background(dist_cm, now_ms);
            s_last.want_ai = check_due(now_ms);
            int16_t speed = 0;
            const bool speed_ok = estimate_speed(&speed);
            s_last.speed_cm_s = speed_ok ? speed : 0;
            s_last.speed_valid = speed_ok;
            s_last.ttc_ms = compute_ttc(speed_ok, speed, dist_cm);
            s_last.bg_valid = s_bg_valid;
            s_last.bg_cm = s_bg_cm;
            s_last.is_bg = s_bg_valid && (abs_diff(dist_cm, s_bg_cm) <= BG_TOL_CM);
        }
        *out = s_last;
    }
}
