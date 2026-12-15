# Máy trạng thái cảnh báo (FSM)

Tài liệu này mô tả cách firmware quyết định khi nào cảnh báo, khi nào chụp ảnh và khi nào gửi khung `$ALRT`.

- **Nguồn:** `docs/decisions.md` D01, D02, D03, D07, D12, D16, D17, D18. Nếu báo cáo khác decisions thì theo decisions.
- **Tài liệu liên quan:** [`spec.md`](spec.md), [`uart-protocol.md`](uart-protocol.md).

## 1. Ý tưởng chung

Mỗi chu kỳ (`SCAN_PERIOD_MS` = 50 ms), `task_sensor_fsm` làm năm việc theo thứ tự:

1. **Đo** một mẫu khoảng cách. Mẫu có thể **hợp lệ** hoặc **hỏng** (mục 5).
2. **Lọc:** nếu mẫu hợp lệ, đưa vào bộ lọc trung bình 5 mẫu để có `d` (khoảng cách đã lọc).
3. **Tính mức** cảnh báo 0/1/2 từ `d`, có trễ và xác nhận K chu kỳ (mục 2).
4. **Chạy FSM:** chọn trạng thái, quyết định có gửi sự kiện hay chụp ảnh không (mục 4).
5. **Đặt LED và còi** theo mức (mục 3).

Có hai khái niệm khác nhau, cần phân biệt (D02):

| | Mức (level) | Trạng thái FSM |
|---|---|---|
| Giá trị | 0, 1, 2 | `STATE_IDLE`, `STATE_WARN`, `STATE_ALERT`, `STATE_COOLDOWN` |
| Trả lời câu hỏi | "Vật đang gần tới mức nào?" | "Có được chụp ảnh lúc này không?" |
| Quyết định | `LVL` trong khung, nhịp còi, LED | Lúc chụp ảnh, thời gian khóa chụp |

Bình thường hai thứ này đi cùng nhau (IDLE ↔ mức 0, WARN ↔ mức 1, ALERT ↔ mức 2). Riêng ở COOLDOWN, mức vẫn thay đổi theo khoảng cách, nhưng việc chụp ảnh bị khóa cho tới khi hết giờ.

Ngoài 4 trạng thái còn có **cờ lỗi cảm biến** (mục 5). Khi cờ bật, mọi cảnh báo dừng lại.

## 2. Tính mức (có trễ và K)

Ký hiệu: `D` = `DIST_DANGER_CM` (80), `W` = `DIST_WARN_CM` (150), `H` = `HYST_CM` (10), `K` = `CONFIRM_CYCLES` (3).

Chỉ tính mức khi mẫu **hợp lệ** và bộ lọc đã **đủ** `FILTER_WIN_SIZE` mẫu (D18). Lúc đó, tính **mức đích** từ mức hiện tại và `d`:

| Mức hiện tại | Điều kiện trên `d` | Mức đích |
|---|---|---|
| 0 | d < D (< 80) | 2 |
| 0 | D ≤ d ≤ W (80–150) | 1 |
| 0 | d > W (> 150) | 0 |
| 1 | d < D (< 80) | 2 |
| 1 | D ≤ d ≤ W + H (80–160) | 1 |
| 1 | d > W + H (> 160) | 0 |
| 2 | d < D + H (< 90) | 2 |
| 2 | D + H ≤ d ≤ W + H (90–160) | 1 |
| 2 | d > W + H (> 160) | 0 |

**Xác nhận K chu kỳ:** mức chỉ đổi sang mức đích khi **cùng một** mức đích (khác mức hiện tại) xuất hiện ở K mẫu hợp lệ liên tiếp.
- Mức đích bằng mức hiện tại: bộ đếm về 0.
- Mức đích đổi sang giá trị khác: bộ đếm bắt đầu lại từ 1.
- **Mẫu hỏng:** bộ đếm đứng yên, không tăng cũng không về 0 (D16).
- Cho phép nhảy thẳng 0 → 2 và 2 → 0 (D18). Một vật xuất hiện đột ngột ở 50 cm sẽ được báo nguy hiểm sau K = 3 chu kỳ (150 ms).

**Vì sao có trễ:** giả sử vật đứng ở 80 cm, nhiễu ±2 cm. Nếu chỉ có một ngưỡng 80 thì mức sẽ nhảy 1 ↔ 2 liên tục và còi đổi nhịp liên tục. Có trễ thì phải lên tới 90 cm mới thoát mức 2.

**Ở chế độ B3** (`FILTER_ENABLED = 0`, D12): `H = 0`, `K = 1`, `d` là khoảng cách thô, tính mức ngay từ mẫu hợp lệ đầu tiên. Bảng trên vẫn dùng được, chỉ là ngưỡng vào và ngưỡng thoát trùng nhau (80 và 150).

## 3. Đầu ra LED và còi (D17)

LED và còi đi theo **mức**, không theo trạng thái (D02):

| Tình trạng | LED (GPIO2) | Còi (GPIO15) | Ý nghĩa với người đứng cạnh |
|---|---|---|---|
| Trước `app_main` (ROM, bootloader) | Tắt | **Tắt**: nhờ điện trở kéo hoặc cấp nguồn đúng loại module (D09) | |
| Mức 0 (thường ở IDLE) | "Nhịp tim": sáng 100 ms, tắt 900 ms | Tắt | Thiết bị đang chạy, không có gì |
| Mức 1 (thường ở WARN) | Sáng liên tục | Bật 250 / tắt 250 ms (2 Hz) | Có vật trong vùng chú ý |
| Mức 2 (thường ở ALERT) | Sáng liên tục | Bật 100 / tắt 100 ms (5 Hz) | Nguy hiểm |
| COOLDOWN | Theo mức hiện tại (3 dòng trên) | Theo mức hiện tại | |
| **Lỗi cảm biến** | Sáng 100 / tắt 100 ms (nháy nhanh) | Tắt | Thiết bị **không** đo được. Đừng tin là "không có vật". |

- Mẫu bật/tắt được tạo bằng cách **đếm chu kỳ**: số chu kỳ = làm tròn(ms / `SCAN_PERIOD_MS`), tối thiểu 1.
  - Với 50 ms: 100 ms = 2 chu kỳ, 250 ms = 5 chu kỳ, 900 ms = 18 chu kỳ.
  - Với 60 ms: nhịp 2 Hz thành 240/240 ms, nhịp 5 Hz thành 120/120 ms. Chấp nhận được (D17).
- Khi mẫu đổi (ví dụ mức 1 sang mức 2), bộ đếm pha về 0 và mẫu mới bắt đầu ở pha "bật", để còi phản ứng ngay.
- "Bật" còi nghĩa là đặt GPIO15 bằng `BUZZER_ACTIVE_LEVEL`. `fsm_step()` chỉ trả ra `led_on` / `buzzer_on`. `task_sensor_fsm` là nơi ghi GPIO.
- Cảnh báo tại chỗ vẫn chạy khi không có Wi-Fi hoặc camera lỗi.

## 4. Bảng chuyển trạng thái

**Cách đọc bảng:**
- Mỗi chu kỳ, xử lý mẫu hỏng và lỗi cảm biến trước (mục 5). Nếu cờ lỗi đang bật thì **bỏ qua** bảng này.
- Sau đó tính mức (mục 2), rồi tìm **dòng đầu tiên** khớp với trạng thái hiện tại và điều kiện.
- "Gửi sự kiện" nghĩa là đẩy một `event_t` vào `xAlertQueue` (không chờ). `task_comm_network` nhận sự kiện rồi gửi khung `$ALRT` (và ảnh, nếu có yêu cầu chụp).
- "Đến hạn nhắc lại" nghĩa là đã qua ≥ `REPEAT_MS` (1000 ms) kể từ sự kiện gần nhất. Mọi sự kiện đều đặt lại mốc này (D01).
- `d` là `d` đã lọc mới nhất. Nếu mẫu của chu kỳ này hỏng thì dùng `d` của mẫu hợp lệ gần nhất.

| # | Trạng thái | Điều kiện | Hành động | Trạng thái kế |
|---|---|---|---|---|
| 0 | (bất kỳ) | Lần tính mức **đầu tiên** sau boot hoặc sau khi thoát lỗi cảm biến | Gửi sự kiện (LVL = mức hiện tại, `DIST` = d, không chụp) (D18). Sau đó xét tiếp các dòng dưới trong cùng chu kỳ. | |
| 1 | IDLE | Mức vừa đổi 0 → 1 | Gửi sự kiện (LVL=1, không chụp) | WARN |
| 2 | IDLE | Mức vừa đổi 0 → 2 | Gửi sự kiện (LVL=2, **chụp**) | ALERT |
| 3 | IDLE | Còn lại | Không có | IDLE |
| 4 | WARN | Mức vừa đổi 1 → 2 | Gửi sự kiện (LVL=2, **chụp**) | ALERT |
| 5 | WARN | Mức vừa đổi 1 → 0 | Gửi sự kiện (LVL=0, không chụp) | IDLE |
| 6 | WARN | Mức vẫn là 1 và đến hạn nhắc lại | Gửi sự kiện (LVL=1, không chụp) | WARN |
| 7 | WARN | Còn lại | Không có | WARN |
| 8 | ALERT | Luôn luôn (ALERT chỉ kéo dài 1 chu kỳ) | Ghi mốc bắt đầu COOLDOWN = thời điểm hiện tại | COOLDOWN |
| 9 | COOLDOWN | Chưa hết `COOLDOWN_MS` và mức vừa đổi | Gửi sự kiện (LVL = mức mới, không chụp) | COOLDOWN |
| 10 | COOLDOWN | Chưa hết `COOLDOWN_MS`, mức khác 0, không đổi, đến hạn nhắc lại | Gửi sự kiện (LVL = mức hiện tại, không chụp) | COOLDOWN |
| 11 | COOLDOWN | Chưa hết `COOLDOWN_MS`, còn lại | Không có | COOLDOWN |
| 12 | COOLDOWN | Hết `COOLDOWN_MS` và d < `DIST_DANGER_CM + HYST_CM` (< 90) | Đặt mức = 2, bộ đếm K = 0. Gửi sự kiện (LVL=2, **chụp**). | ALERT |
| 13 | COOLDOWN | Hết `COOLDOWN_MS` và 90 ≤ d ≤ `DIST_WARN_CM + HYST_CM` (160) | Đặt mức = 1, bộ đếm K = 0. Gửi sự kiện nếu mức thay đổi (LVL=1). | WARN |
| 14 | COOLDOWN | Hết `COOLDOWN_MS` và d > 160 | Đặt mức = 0, bộ đếm K = 0. Gửi sự kiện nếu mức thay đổi (LVL=0). | IDLE |

**Thêm về các dòng có chụp ảnh (2, 4, 12):**
- Nếu camera hỏng (chế độ dự phòng, `spec.md`), sự kiện vẫn được gửi, khung có `CAM=0` và không có HTTP.
- Việc chụp và gửi chạy ở `task_comm_network`, nên vòng đo không phải chờ.

**Thêm về dòng 12–14:** khi hết cooldown, hệ thống phân loại ngay theo `d`, không cần K, và **đặt lại mức** theo kết quả đó, để trạng thái và mức luôn khớp nhau (D02). Kết quả là một vật đứng yên ở dưới 90 cm được chụp lại khoảng mỗi 2 s (`COOLDOWN_MS` + 1 chu kỳ).

**Ở chế độ B3:** ngưỡng ở dòng 12–14 thành 80 và 150, vì `HYST_CM = 0`.

## 5. Mẫu không hợp lệ và lỗi cảm biến (D16)

**Mẫu hỏng** là lần đo bị timeout khi chờ sườn lên hoặc sườn xuống của Echo (`ECHO_TIMEOUT_US`), hoặc cho `d_raw` nằm ngoài [`DIST_MIN_CM`, `DIST_MAX_CM`] = [2, 400] cm (D10).

Mỗi chu kỳ, trước bảng ở mục 4:

| # | Cờ lỗi | Mẫu | Hành động |
|---|---|---|---|
| E1 | Tắt | Hợp lệ | Đặt bộ đếm mẫu hỏng về 0. Chạy tiếp mục 2 và mục 4. |
| E2 | Tắt | Hỏng, bộ đếm sau khi tăng ≤ `SENSOR_FAULT_LIMIT` (10) | Tăng bộ đếm. Không đưa mẫu vào bộ lọc, `d` giữ giá trị cũ, không tính lại mức, bộ đếm K đứng yên. Bảng ở mục 4 vẫn chạy với mức cũ (để hết giờ COOLDOWN và nhắc lại vẫn hoạt động). LED và còi giữ theo mức cũ. |
| E3 | Tắt | Hỏng, bộ đếm sau khi tăng > 10, tức **mẫu hỏng thứ 11 liên tiếp** (khoảng 550 ms) | **Vào lỗi:** bật cờ lỗi, `ESP_LOGE` (một lần), trạng thái = IDLE, mức = 0, hủy COOLDOWN, bộ đếm K = 0, yêu cầu `filter_reset()`. Gửi sự kiện **lỗi cảm biến** (`DIST=0, LVL=0`, không chụp). LED nháy nhanh, còi tắt. |
| E4 | Bật | Hỏng | Bộ đếm mẫu hợp lệ = 0. Yêu cầu `filter_reset()`. Nếu đến hạn nhắc lại thì gửi lại sự kiện lỗi cảm biến. |
| E5 | Bật | Hợp lệ, bộ đếm mẫu hợp lệ sau khi tăng < `SENSOR_RECOVER_CYCLES` (5) | Tăng bộ đếm. Đưa mẫu vào bộ lọc. Nếu đến hạn nhắc lại thì gửi lại sự kiện lỗi cảm biến. |
| E6 | Bật | Hợp lệ, bộ đếm mẫu hợp lệ đạt 5 | **Thoát lỗi:** tắt cờ lỗi, `ESP_LOGW` "sensor recovered". Lúc này bộ lọc vừa đủ 5 mẫu, nên chu kỳ này là "lần tính mức đầu tiên": áp dụng dòng 0 ở mục 4 (gửi khung với `DIST` thật), rồi chạy bảng như sau khi boot. |

Khi cờ lỗi bật: không cảnh báo, không chụp, không chạy bảng ở mục 4. Cơ chế này áp dụng ở cả B3 và B4.

## 6. Mã giả `fsm_step()`

Mã giả dưới đây giúp hiểu thứ tự xử lý. Mã thật phải theo các quy tắc ở `spec.md` mục 6.

```c
bool fsm_step(const fsm_input_t *in, event_t *ev, fsm_output_t *out)
{
    bool has_ev = false;
    out->reset_filter = false;

    /* --- Mục 5: mẫu hỏng và lỗi cảm biến --- */
    if (!in->sample_valid) {
        bad_cnt = sat_inc(bad_cnt);
        good_cnt = 0U;
        if (fault) {
            out->reset_filter = true;                              /* E4 */
        } else if (bad_cnt > SENSOR_FAULT_LIMIT) {
            enter_fault(); out->reset_filter = true;               /* E3 */
            has_ev = make_fault_event(in, ev);
        }
    } else {
        bad_cnt = 0U;                                              /* E1 */
        if (fault) {
            good_cnt++;                                            /* E5 */
            if (good_cnt >= SENSOR_RECOVER_CYCLES) {
                exit_fault();                                      /* E6 */
                first_eval = true;
            }
        }
    }
    if (fault) {
        if (!has_ev && repeat_due(in->now_ms)) {
            has_ev = make_fault_event(in, ev);
        }
        set_outputs_fault(out);                 /* LED nháy nhanh, còi tắt */
        return has_ev;
    }

    /* --- Mục 2: tính mức (chỉ khi mẫu hợp lệ và bộ lọc đã đủ mẫu) --- */
    uint8_t old_level = level;
    if (in->sample_valid && in->filter_ready) {
        update_level_with_hysteresis_and_k(in->dist_cm);
        if (first_eval) {                                          /* dòng 0 */
            first_eval = false;
            has_ev = make_event(in, level, false, ev);
        }
    }

    /* --- Mục 4: bảng chuyển trạng thái, dòng 1–14 --- */
    has_ev = run_state_table(in, old_level, ev) || has_ev;

    /* --- Mục 3: đầu ra theo mức --- */
    set_outputs_by_level(out, level);
    return has_ev;
}
```

Mỗi chu kỳ có tối đa một sự kiện. Nếu dòng 0 và một dòng ở bảng 1–14 cùng muốn gửi trong một chu kỳ, thì giữ sự kiện của bảng 1–14. Sự kiện đó mang mức mới nhất, và có thể có yêu cầu chụp.

## 7. Sơ đồ

Trong code, lỗi cảm biến là một **cờ**. Sơ đồ vẽ nó như một trạng thái cho dễ hiểu.

```mermaid
stateDiagram-v2
    [*] --> IDLE : boot, bộ lọc đủ 5 mẫu / gửi khung đầu tiên

    IDLE --> WARN : mức 0→1 / gửi LVL=1
    IDLE --> ALERT : mức 0→2 / gửi LVL=2, chụp
    WARN --> IDLE : mức 1→0 / gửi LVL=0
    WARN --> ALERT : mức 1→2 / gửi LVL=2, chụp
    WARN --> WARN : nhắc lại mỗi 1000 ms

    ALERT --> COOLDOWN : chu kỳ kế tiếp / bắt đầu đếm 2000 ms

    COOLDOWN --> COOLDOWN : mức đổi hoặc nhắc lại / gửi LVL, không chụp
    COOLDOWN --> ALERT : hết giờ và d nhỏ hơn 90 / gửi LVL=2, chụp lại
    COOLDOWN --> WARN : hết giờ và d từ 90 đến 160
    COOLDOWN --> IDLE : hết giờ và d lớn hơn 160

    state "LỖI CẢM BIẾN" as FAULT
    IDLE --> FAULT : mẫu hỏng thứ 11 liên tiếp
    WARN --> FAULT : mẫu hỏng thứ 11 liên tiếp
    ALERT --> FAULT : mẫu hỏng thứ 11 liên tiếp
    COOLDOWN --> FAULT : mẫu hỏng thứ 11 liên tiếp
    FAULT --> FAULT : nhắc lại DIST=0 mỗi 1000 ms
    FAULT --> IDLE : 5 mẫu hợp lệ liên tiếp / gửi khung với DIST thật

    note right of COOLDOWN
        Mức vẫn cập nhật theo khoảng cách.
        LED và còi theo mức.
        Không chụp ảnh.
    end note
    note left of FAULT
        Log lỗi, LED nháy nhanh,
        còi tắt, không cảnh báo.
    end note
```

## 8. Ví dụ theo thời gian

Ví dụ chạy ở chế độ B4, K = 3, mỗi chu kỳ 50 ms. TS tính bằng ms kể từ lúc boot. Các khung `$ALRT` tương ứng nằm ở `uart-protocol.md` mục 6.

| TS (ms) | d (cm) | Mức | Trạng thái | Việc xảy ra |
|---|---|---|---|---|
| 312 | 230 | 0 | IDLE | Bộ lọc vừa đủ 5 mẫu. Gửi khung đầu tiên `LVL=0` (dòng 0). LED "nhịp tim". |
| 15130–15230 | 149, 150, 148 | 0 → 1 ở mẫu thứ 3 | IDLE → WARN | Gửi `LVL=1`. LED sáng, còi 2 Hz. |
| 16230 | 120 | 1 | WARN | Nhắc lại `LVL=1` |
| 18350–18450 | 79, 77, 76 | 1 → 2 ở mẫu thứ 3 | WARN → ALERT | Gửi `LVL=2` và chụp ảnh. Khung có `CAM=1`. Còi 5 Hz. |
| 18500 | 75 | 2 | ALERT → COOLDOWN | Bắt đầu đếm 2000 ms (hết giờ ở 20500) |
| 19450 | 74 | 2 | COOLDOWN | Nhắc lại `LVL=2`, `CAM=0` |
| 20450 | 74 | 2 | COOLDOWN | Nhắc lại `LVL=2`, `CAM=0` |
| 20500 | 74 | 2 | COOLDOWN → ALERT | Hết giờ, d < 90: chụp lại (dòng 12) |
| 20550 | 74 | 2 | ALERT → COOLDOWN | |
| ... | | | | Vật rời đi, mức về 0, trạng thái về IDLE |
| 41600–42100 | (hỏng) | 0 | IDLE | Dây Echo lỏng. Mẫu hỏng thứ 11 ở 42100: **lỗi cảm biến**, gửi `DIST=0`, LED nháy nhanh. |
| 43100 | (hỏng) | | lỗi | Nhắc lại `DIST=0` |
| 43500–43700 | 231, 230, 230, 229, 230 | 0 | lỗi → IDLE | Cắm lại dây. Mẫu hợp lệ thứ 5 ở 43700: thoát lỗi, gửi `LVL=0` với `DIST` thật. |

## 9. Các câu hỏi đã chốt

Bản trước của tài liệu này có các câu hỏi F1–F9. Tất cả đã được chốt như sau:

| Câu hỏi cũ | Đã chốt ở |
|---|---|
| F1: chụp lại sau cooldown, mâu thuẫn với D02 | D02 (đã sửa): chụp lại khi d < 90 |
| F2: mức và trạng thái lệch nhau sau cooldown | D02: đặt lại mức theo phân loại |
| F3: nhảy thẳng 0 ↔ 2 | D18: cho phép, vẫn cần K |
| F4: mẫu hỏng và bộ đếm K | D16: bộ đếm K đứng yên |
| F5: lỗi cảm biến (thoát lỗi, trạng thái, khung, cooldown, B3) | D16 |
| F6: chu kỳ nháy LED, LED ở mức 2, tỉ lệ bật/tắt còi | D17 |
| F7: bộ lọc lúc mới khởi động | D18 |
| F8: nhịp còi khi chu kỳ quét là 60 ms | D17 |
| F9: có vật ngay lúc boot | D18: được, khung đầu tiên rồi vào ALERT sau K chu kỳ |

**Còn mở:** không còn câu hỏi nào.
