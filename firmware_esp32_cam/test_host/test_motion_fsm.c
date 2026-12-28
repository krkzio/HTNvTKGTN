#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "filter.h"
#include "motion.h"
#include "fsm.h"

#define V2 ((BG_ENABLED == 1) && (TTC_ENABLED == 1))

#define PER_S ((int)(1000U / SCAN_PERIOD_MS))

static uint32_t g_now;
static uint16_t g_dist;
#define AI_DELAY_MS 1200U
static int g_ai_score = 5;
static bool g_ai_busy;
static uint32_t g_ai_photo_ms;
static int g_ai_photos;
typedef struct {
    int max_level;
    int captures;
    int events;
    int first_l1_dist;
    int first_l2_dist;
    uint8_t first_l2_why;
    int last_level;
    uint8_t last_why;
    bool saw_bg_event;
    bool saw_fault_event;
    motion_t last_motion;
} stats_t;
static stats_t g_st;
static int g_fail;

static void sim_reset(void)
{
    filter_reset();
    motion_reset();
    fsm_init();
    g_now = 0U;
    g_dist = 0U;
    g_ai_score = 5;
    g_ai_busy = false;
    g_ai_photos = 0;
}

static void stats_clear(void)
{
    g_st = (stats_t){0};
    g_st.first_l1_dist = -1;
    g_st.first_l2_dist = -1;
}

static void sim_step(int raw)
{
    fsm_input_t in;
    event_t ev;
    fsm_output_t out;
    const bool valid = (raw >= 0);
    bool ready = false;
    in.now_ms = g_now;
    if (valid) {
        ready = filter_update((uint16_t)raw, &g_dist);
    }
    in.sample_valid = valid;
    in.filter_ready = ready;
    in.raw_cm = valid ? (uint16_t)raw : 0U;
    in.dist_cm = g_dist;
    if (g_ai_busy && ((g_now - g_ai_photo_ms) >= AI_DELAY_MS)) {
        g_ai_busy = false;
        if (g_ai_score >= 0) {
            motion_note_ai(g_ai_photo_ms, (int16_t)g_ai_score);
        }
    }
    motion_update(valid && ready, g_dist, g_now, &in.motion);
    const bool has_ev = fsm_step(&in, &ev, &out);
    if (!g_ai_busy && (in.motion.want_ai || (has_ev && ev.capture))) {
        g_ai_busy = true;
        g_ai_photo_ms = g_now;
        g_ai_photos++;
    }
    if (out.reset_filter) {
        filter_reset();
        motion_reset();
    }
    if (has_ev) {
        g_st.events++;
        if (ev.capture) {
            g_st.captures++;
        }
        if ((ev.why & FSM_WHY_BG) != 0U) {
            g_st.saw_bg_event = true;
        }
        if (ev.dist_cm == DIST_FAULT_CM) {
            g_st.saw_fault_event = true;
        }
    }
    if ((int)out.level > g_st.max_level) {
        g_st.max_level = (int)out.level;
    }
    if ((out.level >= 1U) && (g_st.first_l1_dist < 0)) {
        g_st.first_l1_dist = (int)g_dist;
    }
    if ((out.level == 2U) && (g_st.first_l2_dist < 0)) {
        g_st.first_l2_dist = (int)g_dist;
        g_st.first_l2_why = out.why;
    }
    g_st.last_level = (int)out.level;
    g_st.last_why = out.why;
    g_st.last_motion = in.motion;
    g_now += SCAN_PERIOD_MS;
}

static void hold(int cm, double sec)
{
    const int n = (int)(sec * PER_S);
    for (int i = 0; i < n; i++) {
        sim_step(cm);
    }
}

static void move(int from, int to, double cm_s)
{
    const double step = cm_s / PER_S;
    double d = (double)from;
    if (to < from) {
        while (d > (double)to) {
            sim_step((int)(d + 0.5));
            d -= step;
        }
    } else {
        while (d < (double)to) {
            sim_step((int)(d + 0.5));
            d += step;
        }
    }
    sim_step(to);
}

static void check(const char *name, bool ok, const char *detail)
{
    printf("  [%s] %s  (%s)\n", ok ? "ĐẠT " : "LỖI ", name, detail);
    if (!ok) {
        g_fail++;
    }
}

static char g_buf[160];
#define DETAIL(...) (snprintf(g_buf, sizeof g_buf, __VA_ARGS__), g_buf)

int main(void)
{
    printf("Bản đang thử: %s (BG_ENABLED=%d, TTC_ENABLED=%d)\n\n", (BG_AI_GATE == 1) ? "V3" : (V2 ? "V2" : "V0/V1"), BG_ENABLED, TTC_ENABLED);

    printf("T1 người đi chậm 50 cm/s, 250 → 50 cm\n");
    sim_reset();
    hold(250, 2.0);
    stats_clear();
    move(250, 50, 50.0);
    hold(50, 1.0);
    check("lên mức 1 quanh 150 cm", (g_st.first_l1_dist >= 135) && (g_st.first_l1_dist <= 150),
          DETAIL("mức 1 lúc %d cm", g_st.first_l1_dist));
    check("lên mức 2 quanh 80 cm", (g_st.first_l2_dist >= 68) && (g_st.first_l2_dist < 80),
          DETAIL("mức 2 lúc %d cm", g_st.first_l2_dist));

    printf("T2 lao tới 200 cm/s, 300 → 60 cm\n");
    sim_reset();
    hold(300, 1.0);
    stats_clear();
    move(300, 60, 200.0);
    hold(60, 0.5);
#if V2
    check("mức 2 khi còn trên 150 cm", g_st.first_l2_dist > 150,
          DETAIL("mức 2 lúc %d cm, why=0x%02X", g_st.first_l2_dist, g_st.first_l2_why));
    check("lý do có TTC", (g_st.first_l2_why & FSM_WHY_TTC) != 0U, DETAIL("why=0x%02X", g_st.first_l2_why));
#else
    check("V0: mức 2 chỉ khi dưới 80 cm", (g_st.first_l2_dist > 0) && (g_st.first_l2_dist < 80),
          DETAIL("mức 2 lúc %d cm", g_st.first_l2_dist));
#endif
    check("có chụp ảnh", g_st.captures >= 1, DETAIL("%d ảnh", g_st.captures));

    printf("T3 ghế đứng yên ở 60 cm trong 30 s\n");
    sim_reset();
    stats_clear();
    hold(60, 12.0);
    const int caps_first12 = g_st.captures;
    (void)caps_first12;
    stats_clear();
    hold(60, 18.0);
#if V2
    check("12 s đầu: có báo mức 2 rồi thôi", caps_first12 >= 1, DETAIL("%d ảnh trong 12 s đầu", caps_first12));
    check("18 s sau: không chụp nữa", g_st.captures == 0, DETAIL("%d ảnh", g_st.captures));
    check("cuối cùng về mức 0, lý do nền", (g_st.last_level == 0) && ((g_st.last_why & FSM_WHY_BG) != 0U),
          DETAIL("mức %d, why=0x%02X, nền %u cm", g_st.last_level, g_st.last_why, g_st.last_motion.bg_cm));
#else
    check("V0: vẫn mức 2 và vẫn chụp", (g_st.last_level == 2) && (g_st.captures >= 5),
          DETAIL("mức %d, %d ảnh trong 18 s", g_st.last_level, g_st.captures));
#endif

    printf("T5 sau T3, người tiến vào 35 cm\n");
    stats_clear();
    move(60, 35, 80.0);
    hold(35, 2.0);
    check("báo lại mức 2, có chụp", (g_st.max_level == 2) && (g_st.captures >= 1),
          DETAIL("mức cao nhất %d, %d ảnh", g_st.max_level, g_st.captures));

    printf("T4 ghế bị dời đi (60 → 300 cm)\n");
    sim_reset();
    hold(60, 12.0);
    stats_clear();
    hold(300, 12.0);
#if (BG_ENABLED == 1)
    check("không báo gì khi nền ra xa", g_st.max_level == 0, DETAIL("mức cao nhất %d", g_st.max_level));
#else
    check("V0: hết mức 2 khi ghế bị dời", g_st.last_level == 0, DETAIL("mức cuối %d", g_st.last_level));
#endif
#if (BG_ENABLED == 1)
    check("học nền mới khoảng 300 cm", g_st.last_motion.bg_valid && (g_st.last_motion.bg_cm >= 290),
          DETAIL("nền %u cm", g_st.last_motion.bg_cm));
#endif

    printf("T6 một mẫu nhiễu 40 cm giữa chuỗi 200 cm\n");
    sim_reset();
    hold(200, 2.0);
    stats_clear();
    sim_step(40);
    hold(200, 2.0);
    check("không đổi mức", g_st.max_level == 0, DETAIL("mức cao nhất %d", g_st.max_level));

    printf("T7 vật sát cảm biến 20 cm trong 20 s\n");
    sim_reset();
    hold(20, 15.0);
    stats_clear();
    hold(20, 5.0);
    check("vẫn mức 2 sau 15 s", g_st.last_level == 2, DETAIL("mức %d, why=0x%02X", g_st.last_level, g_st.last_why));
#if V2
    check("lý do có SÁT", (g_st.last_why & FSM_WHY_CRIT) != 0U, DETAIL("why=0x%02X", g_st.last_why));
#endif

    printf("T8 người đi ngang qua ở 120 cm trong 0,5 s\n");
    sim_reset();
    hold(300, 2.0);
    stats_clear();
    hold(120, 0.5);
    hold(300, 2.0);
    check("không lên mức 2, không chụp", (g_st.max_level < 2) && (g_st.captures == 0),
          DETAIL("mức cao nhất %d, %d ảnh", g_st.max_level, g_st.captures));
    printf("       ghi nhận: mức cao nhất %d (mức 1 đến từ luật khoảng cách: 120 cm nằm trong vùng 150 cm)\n",
           g_st.max_level);

    printf("T9 lỗi cảm biến rồi hồi phục\n");
    sim_reset();
    hold(100, 15.0);
    const bool bg_before = g_st.last_motion.bg_valid;
    stats_clear();
    for (int i = 0; i < 15; i++) {
        sim_step(-1);
    }
    check("có sự kiện lỗi cảm biến", g_st.saw_fault_event, DETAIL("%d sự kiện", g_st.events));
    hold(100, 1.0);
    const bool bg_after_recover = g_st.last_motion.bg_valid;
    (void)bg_before;
    (void)bg_after_recover;
    hold(100, 14.0);
#if (BG_ENABLED == 1)
    check("nền bị xóa khi lỗi", bg_before && !bg_after_recover,
          DETAIL("trước lỗi %d, ngay sau hồi phục %d", bg_before, bg_after_recover));
    check("học lại nền sau khi hồi phục", g_st.last_motion.bg_valid, DETAIL("nền %u cm", g_st.last_motion.bg_cm));
#endif

    printf("T10 nền 60 cm, người đứng ở 50 cm\n");
    sim_reset();
    hold(60, 12.0);
    stats_clear();
    move(60, 50, 40.0);
    hold(50, 3.0);
    check("báo lại mức 2", g_st.last_level == 2, DETAIL("mức %d, why=0x%02X", g_st.last_level, g_st.last_why));
#if (BG_ENABLED == 1)
    check("lý do là vùng, không phải nền", ((g_st.last_why & FSM_WHY_ZONE) != 0U) && ((g_st.last_why & FSM_WHY_BG) == 0U),
          DETAIL("why=0x%02X", g_st.last_why));
#endif

    printf("T11 nền 60 cm, vật nhích dần 1 cm/s vào 40 cm\n");
    sim_reset();
    hold(60, 12.0);
    stats_clear();
    move(60, 40, 1.0);
    hold(40, 1.0);
    check("lên mức 2 khi lệch khoảng 8 cm (từ 50 cm trở lên)", g_st.first_l2_dist >= 50,
          DETAIL("mức 2 lúc %d cm", g_st.first_l2_dist));
    check("cuối cùng vẫn mức 2", g_st.last_level == 2, DETAIL("mức %d", g_st.last_level));

    printf("T12 nền 60 cm, vật lùi ra 120 cm\n");
    sim_reset();
    hold(60, 12.0);
    stats_clear();
    move(60, 120, 60.0);
    hold(120, 3.0);
    check("báo mức 1", g_st.last_level == 1, DETAIL("mức %d, why=0x%02X", g_st.last_level, g_st.last_why));
    hold(120, 11.0);
#if (BG_ENABLED == 1)
    check("đứng yên thêm 10 s thì thành nền mới ở 120 cm",
          (g_st.last_level == 0) && g_st.last_motion.bg_valid && (g_st.last_motion.bg_cm >= 112) &&
              (g_st.last_motion.bg_cm <= 128),
          DETAIL("mức %d, nền %u cm", g_st.last_level, g_st.last_motion.bg_cm));
#endif

    printf("T13 nền 60 cm, nhiễu ±3 cm\n");
    sim_reset();
    hold(60, 12.0);
    stats_clear();
    for (int i = 0; i < 120; i++) {
        sim_step(((i % 4) < 2) ? 57 : 63);
    }
#if (BG_ENABLED == 1)
    check("vẫn là nền, không báo", (g_st.max_level == 0) && g_st.last_motion.bg_valid,
          DETAIL("mức cao nhất %d, nền %u cm", g_st.max_level, g_st.last_motion.bg_cm));
#else
    check("V0: vẫn mức 2 theo khoảng cách", g_st.last_level == 2, DETAIL("mức %d", g_st.last_level));
#endif

    printf("T14 vật ở 200 cm, mẫu nhiễu 5 cm lẻ, 10 mẫu một lần\n");
    sim_reset();
    hold(200, 2.0);
    stats_clear();
    int dist_min = 400;
    for (int i = 0; i < 400; i++) {
        sim_step(((i % 10) == 5) ? 5 : 200);
        if ((int)g_dist < dist_min) {
            dist_min = (int)g_dist;
        }
    }
    check("không báo gì", g_st.max_level == 0, DETAIL("mức cao nhất %d", g_st.max_level));
    check("khoảng cách lọc không bị kéo lệch", dist_min == 200, DETAIL("nhỏ nhất %d cm", dist_min));

#if (BG_AI_GATE == 1)
    printf("T15 người đứng yên 60 s, AI thấy người\n");
    static const int stand_cm[2] = {60, 120};
    for (int i = 0; i < 2; i++) {
        const int want = (stand_cm[i] < (int)DIST_DANGER_CM) ? 2 : 1;
        sim_reset();
        g_ai_score = 45;
        hold(stand_cm[i], 3.0);
        int low = 2;
        for (int k = 0; k < (60 * PER_S); k++) {
            sim_step(stand_cm[i] + (((k / 20) % 2) ? 3 : -3));
            low = (g_st.last_level < low) ? g_st.last_level : low;
        }
        check("còi kêu suốt", (low == want) && !g_st.last_motion.bg_valid,
              DETAIL("%d cm: mức thấp nhất %d, %d ảnh AI", stand_cm[i], low, g_ai_photos));
    }

    printf("T16 thùng hàng để yên, AI không thấy người\n");
    for (int i = 0; i < 2; i++) {
        sim_reset();
        int quiet_ms = -1;
        for (int k = 0; (k < (30 * PER_S)) && (quiet_ms < 0); k++) {
            sim_step(stand_cm[i]);
            if (g_st.last_motion.bg_valid && (g_st.last_level == 0)) {
                quiet_ms = (int)g_now;
            }
        }
        check("im sau 10-15 s", (quiet_ms >= 10000) && (quiet_ms <= 15000),
              DETAIL("%d cm: im sau %d ms, %d ảnh AI", stand_cm[i], quiet_ms, g_ai_photos));
    }

    printf("T17 AI hỏng, vật đứng yên 60 s\n");
    sim_reset();
    g_ai_score = -1;
    hold(60, 60.0);
    check("không học nền, vẫn mức 2", (g_st.last_level == 2) && !g_st.last_motion.bg_valid,
          DETAIL("mức %d", g_st.last_level));

    printf("T18 AI thấy người ở một ảnh giữa chừng\n");
    sim_reset();
    hold(60, 7.0);
    g_ai_score = 45;
    hold(60, 2.5);
    g_ai_score = 5;
    hold(60, 6.0);
    check("chưa học nền sau 15 s", (g_st.last_level == 2) && !g_st.last_motion.bg_valid,
          DETAIL("mức %d", g_st.last_level));
    hold(60, 8.0);
    check("không thấy người thêm 10 s thì học nền", g_st.last_motion.bg_valid,
          DETAIL("mức %d, nền %u cm", g_st.last_level, g_st.last_motion.bg_cm));

    printf("T19 vật ở 300 cm\n");
    sim_reset();
    hold(300, 12.0);
    check("học nền không cần ảnh", g_st.last_motion.bg_valid && (g_ai_photos == 0),
          DETAIL("%d ảnh AI", g_ai_photos));
#endif

    printf("\n%s: %d lỗi\n", g_fail == 0 ? "TẤT CẢ ĐẠT" : "CÓ LỖI", g_fail);
    return (g_fail == 0) ? 0 : 1;
}
