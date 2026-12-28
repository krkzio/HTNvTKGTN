#include "fsm.h"
#include <stddef.h>

/* Kiểu nháy LED / còi */
typedef enum {
    PATTERN_NONE = 0,
    PATTERN_LEVEL0,
    PATTERN_LEVEL1,
    PATTERN_LEVEL2,
    PATTERN_FAULT
} pattern_t;

#define LEVEL_0             (0U)
#define LEVEL_1             (1U)
#define LEVEL_2             (2U)
#define BAD_COUNT_MAX       (UINT8_MAX)

/* Trạng thái nội bộ của FSM */
static fsm_state_t s_state;
static uint8_t s_level;
static uint8_t s_pending_level;
static uint8_t s_k_count;
static uint8_t s_bad_count;
static uint8_t s_good_count;
static bool s_fault;
static bool s_first_eval;
static uint32_t s_cooldown_start_ms;
static uint32_t s_last_event_ms;
static uint8_t s_last_sent_level;
static uint16_t s_dist_cm;
static motion_t s_motion;
static uint8_t s_why;
static pattern_t s_pattern;
static uint16_t s_phase;

/* Đổi ms ra số chu kỳ quét (tối thiểu 1) */
static uint16_t ms_to_cycles(uint32_t ms)
{
    uint32_t cycles = (ms + (SCAN_PERIOD_MS / 2U)) / SCAN_PERIOD_MS;
    if (cycles < 1U) {
        cycles = 1U;
    }
    return (uint16_t)cycles;
}

/* Đã đủ REPEAT_MS kể từ sự kiện trước chưa */
static bool repeat_due(uint32_t now_ms)
{
    return (uint32_t)(now_ms - s_last_event_ms) >= REPEAT_MS;
}

/* Điền sự kiện và ghi nhớ thời điểm, mức vừa gửi */
static bool make_event(uint32_t now_ms, uint16_t dist_cm, uint8_t level, bool capture, event_t *ev)
{
    ev->ts_ms = now_ms;
    ev->dist_cm = dist_cm;
    ev->level = level;
    ev->capture = capture;
    ev->why = s_why;
    s_last_event_ms = now_ms;
    s_last_sent_level = level;
    return true;
}

/* Sự kiện báo lỗi cảm biến (DIST=0, LVL=0) */
static bool make_fault_event(uint32_t now_ms, event_t *ev)
{
    return make_event(now_ms, DIST_FAULT_CM, LEVEL_0, false, ev);
}

/* Mức đích theo khoảng cách, có cộng trễ ngưỡng khi đang ở mức cao */
static uint8_t target_level(uint8_t level, uint16_t dist_cm)
{
    uint32_t enter_danger_cm;
    uint32_t warn_limit_cm;
    switch (level) {
    case LEVEL_0:
        enter_danger_cm = DIST_DANGER_CM;
        warn_limit_cm = DIST_WARN_CM;
        break;
    case LEVEL_1:
        enter_danger_cm = DIST_DANGER_CM;
        warn_limit_cm = DIST_WARN_CM + HYST_CM;
        break;
    case LEVEL_2:
        enter_danger_cm = DIST_DANGER_CM + HYST_CM;
        warn_limit_cm = DIST_WARN_CM + HYST_CM;
        break;
    default:
        enter_danger_cm = DIST_DANGER_CM;
        warn_limit_cm = DIST_WARN_CM;
        break;
    }
    uint8_t target = LEVEL_0;
    if ((uint32_t)dist_cm < enter_danger_cm) {
        target = LEVEL_2;
    } else if ((uint32_t)dist_cm <= warn_limit_cm) {
        target = LEVEL_1;
    } else {
        target = LEVEL_0;
    }
    return target;
}

/* Mức theo TTC */
#if (TTC_ENABLED == 1)
static uint8_t ttc_level(uint16_t ttc_ms)
{
    uint8_t level = LEVEL_0;
    if (ttc_ms < TTC_DANGER_MS) {
        level = LEVEL_2;
    } else if (ttc_ms < TTC_WARN_MS) {
        level = LEVEL_1;
    } else {
    }
    return level;
}
#endif

/* Mức đích theo khoảng cách, nền và TTC */
static uint8_t combined_target(uint8_t level, uint16_t dist_cm, const motion_t *m)
{
    uint8_t why = 0U;
    uint8_t target = target_level(level, dist_cm);
    if (target != LEVEL_0) {
        why |= FSM_WHY_ZONE;
    }
#if (BG_ENABLED == 1) || (TTC_ENABLED == 1)
    const bool critical = ((uint32_t)dist_cm < DIST_CRITICAL_CM);
#endif
#if (BG_ENABLED == 1)
    if (m->is_bg && !critical) {
        if (target != LEVEL_0) {
            why |= FSM_WHY_BG;
        }
        why &= (uint8_t)~FSM_WHY_ZONE;
        target = LEVEL_0;
    }
#endif
#if (TTC_ENABLED == 1)
    const uint8_t by_ttc = ttc_level(m->ttc_ms);
    if (by_ttc > target) {
        target = by_ttc;
        why |= FSM_WHY_TTC;
    }
#endif
#if (BG_ENABLED == 1) || (TTC_ENABLED == 1)
    if (critical) {
        target = LEVEL_2;
        why |= FSM_WHY_CRIT;
    }
#endif
    (void)m;
    s_why = why;
    return target;
}

/* Chỉ đổi mức khi mức đích lặp lại CONFIRM_CYCLES chu kỳ liên tiếp */
static void update_level(uint16_t dist_cm, const motion_t *m)
{
    const uint8_t target = combined_target(s_level, dist_cm, m);
    if (target == s_level) {
        s_k_count = 0U;
    } else if ((s_k_count > 0U) && (target == s_pending_level)) {
        s_k_count++;
    } else {
        s_pending_level = target;
        s_k_count = 1U;
    }
    if (s_k_count >= CONFIRM_CYCLES) {
        s_level = target;
        s_k_count = 0U;
    }
}

/* Vào chế độ lỗi cảm biến */
static void enter_fault(void)
{
    s_fault = true;
    s_good_count = 0U;
    s_state = STATE_IDLE;
    s_level = LEVEL_0;
    s_k_count = 0U;
    s_why = 0U;
}

/* Đặt mức khi hết COOLDOWN */
static void set_level_after_cooldown(uint8_t level)
{
    s_level = level;
    s_k_count = 0U;
}

/* Trạng thái COOLDOWN: báo đổi mức trong lúc chờ, */
/* hết thời gian thì chuyển về ALERT/WARN/IDLE theo khoảng cách */
static bool step_cooldown(const fsm_input_t *in, event_t *ev)
{
    bool has_ev = false;
    const bool level_changed = (s_level != s_last_sent_level);
    const bool expired = (uint32_t)(in->now_ms - s_cooldown_start_ms) >= COOLDOWN_MS;
    if (!expired) {
        if (level_changed) {
            has_ev = make_event(in->now_ms, s_dist_cm, s_level, false, ev);
        } else if ((s_level != LEVEL_0) && repeat_due(in->now_ms)) {
            has_ev = make_event(in->now_ms, s_dist_cm, s_level, false, ev);
        } else {
        }
    } else {
        const uint8_t after = combined_target(LEVEL_2, s_dist_cm, &s_motion);
        if (after == LEVEL_2) {
            set_level_after_cooldown(LEVEL_2);
            has_ev = make_event(in->now_ms, s_dist_cm, LEVEL_2, true, ev);
            s_state = STATE_ALERT;
        } else if (after == LEVEL_1) {
            set_level_after_cooldown(LEVEL_1);
            if (s_last_sent_level != LEVEL_1) {
                has_ev = make_event(in->now_ms, s_dist_cm, LEVEL_1, false, ev);
            }
            s_state = STATE_WARN;
        } else {
            set_level_after_cooldown(LEVEL_0);
            if (s_last_sent_level != LEVEL_0) {
                has_ev = make_event(in->now_ms, s_dist_cm, LEVEL_0, false, ev);
            }
            s_state = STATE_IDLE;
        }
    }
    return has_ev;
}

/* Bảng chuyển trạng thái IDLE / WARN / ALERT / COOLDOWN */
static bool run_state_table(const fsm_input_t *in, uint8_t old_level, event_t *ev)
{
    bool has_ev = false;
    const bool level_changed = (s_level != old_level);
    switch (s_state) {
    case STATE_IDLE:
        if (level_changed && (s_level == LEVEL_1)) {
            has_ev = make_event(in->now_ms, s_dist_cm, LEVEL_1, false, ev);
            s_state = STATE_WARN;
        } else if (level_changed && (s_level == LEVEL_2)) {
            has_ev = make_event(in->now_ms, s_dist_cm, LEVEL_2, true, ev);
            s_state = STATE_ALERT;
        } else {
        }
        break;
    case STATE_WARN:
        if (level_changed && (s_level == LEVEL_2)) {
            has_ev = make_event(in->now_ms, s_dist_cm, LEVEL_2, true, ev);
            s_state = STATE_ALERT;
        } else if (level_changed && (s_level == LEVEL_0)) {
            has_ev = make_event(in->now_ms, s_dist_cm, LEVEL_0, false, ev);
            s_state = STATE_IDLE;
        } else if ((s_level == LEVEL_1) && repeat_due(in->now_ms)) {
            has_ev = make_event(in->now_ms, s_dist_cm, LEVEL_1, false, ev);
        } else {
        }
        break;
    case STATE_ALERT:
        s_cooldown_start_ms = in->now_ms;
        s_state = STATE_COOLDOWN;
        break;
    case STATE_COOLDOWN:
        has_ev = step_cooldown(in, ev);
        break;
    default:
        s_state = STATE_IDLE;
        s_level = LEVEL_0;
        s_k_count = 0U;
        break;
    }
    return has_ev;
}

/* Tính trạng thái LED và còi theo kiểu nháy và pha hiện tại */
static void set_outputs(pattern_t pattern, fsm_output_t *out)
{
    uint16_t on_cycles;
    uint16_t period_cycles;
    bool led_blinks;
    bool buzzer_used;
    if (pattern != s_pattern) {
        s_pattern = pattern;
        s_phase = 0U;
    }
    switch (pattern) {
    case PATTERN_LEVEL1:
        on_cycles = ms_to_cycles(BUZZER_WARN_HALF_MS);
        period_cycles = (uint16_t)(on_cycles * 2U);
        led_blinks = false;
        buzzer_used = true;
        break;
    case PATTERN_LEVEL2:
        on_cycles = ms_to_cycles(BUZZER_DANGER_HALF_MS);
        period_cycles = (uint16_t)(on_cycles * 2U);
        led_blinks = false;
        buzzer_used = true;
        break;
    case PATTERN_FAULT:
        on_cycles = ms_to_cycles(LED_FAULT_HALF_MS);
        period_cycles = (uint16_t)(on_cycles * 2U);
        led_blinks = true;
        buzzer_used = false;
        break;
    case PATTERN_LEVEL0:
    case PATTERN_NONE:
    default:
        on_cycles = ms_to_cycles(LED_HEARTBEAT_ON_MS);
        period_cycles = ms_to_cycles(LED_HEARTBEAT_PERIOD_MS);
        led_blinks = true;
        buzzer_used = false;
        break;
    }
    const bool phase_on = (s_phase < on_cycles);
    out->led_on = led_blinks ? phase_on : true;
    out->buzzer_on = buzzer_used ? phase_on : false;
    s_phase++;
    if (s_phase >= period_cycles) {
        s_phase = 0U;
    }
}

/* Chọn kiểu nháy theo mức */
static pattern_t pattern_for_level(uint8_t level)
{
    pattern_t pattern;
    switch (level) {
    case LEVEL_1:
        pattern = PATTERN_LEVEL1;
        break;
    case LEVEL_2:
        pattern = PATTERN_LEVEL2;
        break;
    case LEVEL_0:
    default:
        pattern = PATTERN_LEVEL0;
        break;
    }
    return pattern;
}

/* Đặt lại toàn bộ biến trạng thái */
void fsm_init(void)
{
    s_state = STATE_IDLE;
    s_level = LEVEL_0;
    s_pending_level = LEVEL_0;
    s_k_count = 0U;
    s_bad_count = 0U;
    s_good_count = 0U;
    s_fault = false;
    s_first_eval = true;
    s_cooldown_start_ms = 0U;
    s_last_event_ms = 0U;
    s_last_sent_level = LEVEL_0;
    s_dist_cm = 0U;
    s_motion.speed_cm_s = 0;
    s_motion.speed_valid = false;
    s_motion.ttc_ms = (uint16_t)TTC_NONE;
    s_motion.bg_cm = 0U;
    s_motion.bg_valid = false;
    s_motion.is_bg = false;
    s_motion.want_ai = false;
    s_why = 0U;
    s_pattern = PATTERN_NONE;
    s_phase = 0U;
}

/* Một chu kỳ: đếm mẫu lỗi/tốt để vào hoặc thoát lỗi cảm biến, */
/* cập nhật mức, chạy bảng trạng thái và tính đầu ra */
bool fsm_step(const fsm_input_t *in, event_t *ev, fsm_output_t *out)
{
    bool has_ev = false;
    if ((in != NULL) && (ev != NULL) && (out != NULL)) {
        out->reset_filter = false;
        if (!in->sample_valid) {
            if (s_bad_count < BAD_COUNT_MAX) {
                s_bad_count++;
            }
            s_good_count = 0U;
            if (s_fault) {
                out->reset_filter = true;
            } else if (s_bad_count > SENSOR_FAULT_LIMIT) {
                enter_fault();
                out->reset_filter = true;
                has_ev = make_fault_event(in->now_ms, ev);
            } else {
            }
        } else {
            s_bad_count = 0U;
            if (s_fault) {
                s_good_count++;
                if (s_good_count >= SENSOR_RECOVER_CYCLES) {
                    s_fault = false;
                    s_good_count = 0U;
                    s_first_eval = true;
                }
            }
        }
        if (s_fault) {
            if (!has_ev && repeat_due(in->now_ms)) {
                has_ev = make_fault_event(in->now_ms, ev);
            }
            set_outputs(PATTERN_FAULT, out);
            out->sensor_fault = true;
            out->level = s_level;
            out->state = s_state;
            out->why = s_why;
        } else {
            const uint8_t old_level = s_level;
            if (in->sample_valid && in->filter_ready) {
                s_dist_cm = in->dist_cm;
                s_motion = in->motion;
                update_level(in->dist_cm, &s_motion);
                if (s_first_eval) {
                    s_first_eval = false;
                    has_ev = make_event(in->now_ms, s_dist_cm, s_level, false, ev);
                }
            }
            has_ev = run_state_table(in, old_level, ev) || has_ev;
            set_outputs(pattern_for_level(s_level), out);
            out->sensor_fault = false;
            out->level = s_level;
            out->state = s_state;
            out->why = s_why;
        }
    }
    return has_ev;
}
