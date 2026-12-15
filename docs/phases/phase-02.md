# P2. `app_config.h`, `filter`, `fsm` và test trên PC

| | |
|---|---|
| Nhánh | `feat/sensor-filter` (`app_config.h`, `filter`), gộp vào `main`, rồi `feat/fsm-alert` (`fsm`) |
| Độ khó | Vừa |
| Cần xong trước | P0 |
| Kết quả | Toàn bộ logic quyết định (lọc, tính mức, FSM, lỗi cảm biến, mẫu LED và còi) chạy và được test đầy đủ trên PC, chưa cần board. |

## 1. Mục tiêu

- Viết `app_config.h` với **mọi** hằng số ở `spec.md` mục 4.1.
- Viết `filter.c` và `fsm.c` bằng C thuần: không gọi ESP-IDF, biên dịch được bằng gcc trên PC (`spec.md` M12).
- Có test bao phủ mọi dòng của bảng chuyển trạng thái (`fsm.md` mục 4: dòng 0–14) và bảng lỗi cảm biến (mục 5: E1–E6), ở cả chế độ B4 và B3.

## 2. Không làm trong phase này

- Không viết driver: cảm biến, GPIO, UART, camera, Wi-Fi.
- Không tạo task FreeRTOS. `main.c` vẫn giữ như P0.
- Không đo NFR1 (thời gian chạy) trên board. Việc này làm ở P4.

## 3. File cần tạo hoặc sửa

| File | Nhánh | Nội dung |
|---|---|---|
| `firmware_esp32_cam/main/app_config.h` | `feat/sensor-filter` | Mọi macro ở `spec.md` mục 4.1, `fsm_state_t`, các khối `#ifndef FILTER_ENABLED` / `#ifndef MEASURE_LOG_ENABLED` |
| `firmware_esp32_cam/main/filter.h` / `.c` | `feat/sensor-filter` | `filter_reset()`, `filter_update()` theo `spec.md` mục 5.1 |
| `firmware_esp32_cam/main/CMakeLists.txt` | `feat/sensor-filter` | Thêm `filter.c` (và `fsm.c` ở nhánh sau) vào `SRCS`. Chuyển tiếp biến CMake: nếu có `FILTER_ENABLED` hoặc `MEASURE_LOG_ENABLED` thì `target_compile_definitions(${COMPONENT_LIB} PRIVATE ...)`. |
| `tests/host/CMakeLists.txt` | cả hai nhánh | Target `test_filter_b4`, `test_filter_b3` (`-DFILTER_ENABLED=0`), `test_fsm_b4`, `test_fsm_b3` |
| `tests/host/test_filter.c` | `feat/sensor-filter` | Mục 5.1 |
| `firmware_esp32_cam/main/fsm.h` / `.c` | `feat/fsm-alert` | `event_t`, `fsm_input_t`, `fsm_output_t`, `fsm_init()`, `fsm_step()` theo `spec.md` mục 5.1–5.2 và `fsm.md` |
| `tests/host/test_fsm.c` | `feat/fsm-alert` | Mục 5.2 |
| `tests/host/fsm_trace.h` | `feat/fsm-alert` | Hàm trợ giúp: cho một chuỗi `(now_ms, valid, raw)` chạy qua `filter` và `fsm` giống `task_sensor_fsm`, rồi trả danh sách sự kiện và đầu ra |

## 4. Công việc cụ thể

### 4.1. Nhánh `feat/sensor-filter`

1. Viết `app_config.h`. Tên macro và giá trị chép đúng từ `spec.md` mục 4.1. Mỗi khối macro có chú thích nguồn (Dxx).
2. Viết `filter.c`:
   - Bộ đệm tĩnh `static uint16_t s_ring_buf[FILTER_WIN_SIZE]`, chỉ số ghi, số mẫu đã có, tổng `uint32_t`.
   - `filter_update()`: trừ mẫu cũ, cộng mẫu mới, trả về `(sum + FILTER_WIN_SIZE / 2U) / FILTER_WIN_SIZE`, tức **làm tròn gần nhất**. Hàm trả `true` khi số mẫu ≥ `FILTER_WIN_SIZE`.
   - Khi `FILTER_ENABLED == 0`: ghi lại `raw_cm`, luôn trả `true`.
   - `out_cm == NULL` thì trả `false` và không thay đổi trạng thái bên trong.
3. Viết `test_filter.c`, thêm hai target vào CMake, chạy `ctest`.
4. Chạy `idf.py build` để chắc `filter.c` cũng biên dịch sạch với trình biên dịch của ESP32.
5. Tự rà soát (M1–M12), gộp vào `main`.

### 4.2. Nhánh `feat/fsm-alert` (tách từ `main` sau khi gộp 4.1)

1. Viết `fsm.h` với 3 struct ở `spec.md` mục 5.2.
2. Viết `fsm.c` theo đúng thứ tự trong mã giả ở `fsm.md` mục 6:
   - Toàn bộ trạng thái nội bộ là biến `static`: trạng thái, mức, mức đích đang chờ và bộ đếm K, bộ đếm mẫu hỏng và mẫu tốt, cờ lỗi, cờ "lần tính mức đầu tiên", mốc bắt đầu COOLDOWN, mốc sự kiện gần nhất, bộ đếm pha LED và còi.
   - Hàm `static` riêng cho từng việc: tính mức đích (bảng ở `fsm.md` mục 2), bảng chuyển trạng thái (mục 4), đầu ra (mục 3), lỗi cảm biến (mục 5).
   - Đổi ms sang số chu kỳ bằng một hàm `static`: `(ms + SCAN_PERIOD_MS / 2U) / SCAN_PERIOD_MS`, tối thiểu là 1.
   - So sánh thời gian bằng phép trừ không dấu (`(uint32_t)(now - mốc) >= khoảng`), để vẫn đúng khi `uint32_t` quay vòng.
   - `switch` theo trạng thái có nhánh `default`: về IDLE, mức 0 (M5).
3. Viết `fsm_trace.h` và `test_fsm.c`. Chạy `ctest`.
4. `idf.py build` (thêm `fsm.c` vào `SRCS`). Tự rà soát, gộp vào `main`.

## 5. Test cần viết

### 5.1. `test_filter.c` (chạy ở cả B4 và B3)

| Ca | Mong đợi (B4) | Mong đợi (B3) |
|---|---|---|
| 4 mẫu đầu sau `filter_reset()` | trả `false` | trả `true`, `out = raw` |
| Mẫu thứ 5: `100 ×5` | `true`, `out = 100` | `out = 100` |
| `100 ×4, 20` | `out = 84` | `out = 20` |
| Bộ đệm quay vòng: `10,20,30,40,50,60` | `out = 40` (trung bình của 20..60) | `out = 60` |
| Làm tròn: `1,1,1,1,3` (tổng 7) | `out = 1` (7/5 = 1.4) | |
| Làm tròn: `1,1,1,3,3` (tổng 9) | `out = 2` (9/5 = 1.8) | |
| `filter_reset()` giữa chừng | 4 mẫu sau đó lại trả `false` | |
| `out_cm == NULL` | trả `false`, mẫu không được tính | trả `false` |
| Giá trị biên `400 ×5` | `out = 400`, không tràn | |

### 5.2. `test_fsm.c`

Mỗi ca dùng `fsm_trace.h` để chạy một chuỗi mẫu, rồi kiểm tra trạng thái, mức, sự kiện (`ts`, `dist`, `level`, `capture`) và đầu ra.

| Nhóm | Ca cần có |
|---|---|
| Bảng mức (`fsm.md` mục 2) | Mỗi dòng trong 9 dòng của bảng, kể cả giá trị biên: 79/80, 89/90, 150/151, 160/161 |
| K | Đúng 3 mẫu liên tiếp thì đổi mức. 2 mẫu rồi 1 mẫu khác mức đích thì không đổi. Mức đích đổi giữa chừng thì bộ đếm bắt đầu lại. Mẫu hỏng xen giữa thì bộ đếm đứng yên (D16). |
| Dòng 0 | Khung đầu tiên gửi đúng một lần, sau 5 mẫu hợp lệ (B4) hoặc sau 1 mẫu (B3). Sau khi thoát lỗi cảm biến cũng gửi lại khung đầu tiên. |
| Dòng 1–14 | **Mỗi dòng ít nhất một ca.** Tên hàm test có số dòng, ví dụ `test_row_12_cooldown_expire_alert`. |
| Nhắc lại | Đúng 1000 ms một lần ở mức 1 và 2. Không nhắc lại ở mức 0. Mọi sự kiện đều đặt lại mốc nhắc lại. |
| Cooldown | Vật đứng yên ở 50 cm trong 20 s: số sự kiện có `capture` là 10, cách nhau 2050 ms (FR121 d). |
| E1–E6 | Mỗi dòng ít nhất một ca. Mẫu hỏng thứ 10 chưa vào lỗi, mẫu thứ 11 vào lỗi. Đang lỗi thì khung `DIST=0` lặp lại mỗi 1000 ms. 4 mẫu tốt rồi 1 mẫu hỏng thì đếm lại từ đầu. `reset_filter` được bật đúng lúc. |
| Đầu ra (D17) | Mức 0: LED sáng 2 chu kỳ, tắt 18 chu kỳ. Mức 1: LED sáng liên tục, còi 5 chu kỳ bật / 5 chu kỳ tắt. Mức 2: còi 2 bật / 2 tắt. Lỗi cảm biến: LED 2 bật / 2 tắt, còi tắt. Khi đổi mẫu thì bắt đầu ở pha "bật". |
| Kịch bản | Chạy lại đúng bảng ở `fsm.md` mục 8. Danh sách sự kiện và TS khớp bảng. |
| Quay vòng thời gian | `now_ms` bắt đầu ở `0xFFFFF000`. COOLDOWN và nhắc lại vẫn đúng khi vượt qua mốc quay vòng. |
| Phòng thủ | `in`, `ev` hoặc `out` là `NULL` thì trả `false`, không crash. |
| B3 | `test_fsm_b3`: K = 1, H = 0. Một mẫu 79 làm mức lên 2. Ngưỡng thoát trùng ngưỡng vào. Lỗi cảm biến vẫn hoạt động. |

## 6. Tiêu chí nghiệm thu

- [ ] `app_config.h` có đủ mọi macro ở `spec.md` mục 4.1, đúng tên và giá trị (rà theo bảng).
- [ ] `ctest` qua cả 4 target: `test_filter_b4`, `test_filter_b3`, `test_fsm_b4`, `test_fsm_b3`.
- [ ] Mỗi dòng 0–14 và E1–E6 có ít nhất một hàm test mang số dòng trong tên. Lệnh đếm ở mục 7 phải ra 21.
- [ ] Lệnh `gcc ... -fsyntax-only` ở mục 7 không có lỗi hay cảnh báo (M12).
- [ ] Lệnh `grep` tìm `#include` của ESP-IDF ở mục 7 không có kết quả.
- [ ] `idf.py build` có 0 cảnh báo từ `main/`.
- [ ] `idf.py size-files | grep filter`: `.bss` + `.data` < 50 byte (NFR2).
- [ ] Khuyến nghị: độ phủ dòng của `fsm.c` ≥ 90 % (`gcov`).

## 7. Lệnh xác minh

```bash
cmake -S tests/host -B build/host && cmake --build build/host && ctest --test-dir build/host --output-on-failure
grep -oE "test_(row_[0-9]+|e[1-6])_" tests/host/test_fsm.c | sort -u | wc -l      # mong đợi 21
gcc -std=c11 -Wall -Wextra -Werror -fsyntax-only -Ifirmware_esp32_cam/main \
    firmware_esp32_cam/main/filter.c firmware_esp32_cam/main/fsm.c                 # mong đợi không in gì
grep -nE "#include <(esp_|freertos|driver)" firmware_esp32_cam/main/filter.c firmware_esp32_cam/main/fsm.c   # mong đợi không có kết quả
. ~/esp/esp-idf/export.sh && cd firmware_esp32_cam && idf.py build && idf.py size-files | grep -E "filter|fsm"

# Độ phủ (tùy chọn)
cmake -S tests/host -B build/cov -DCMAKE_C_FLAGS="--coverage" && cmake --build build/cov && ctest --test-dir build/cov
gcov -o build/cov/CMakeFiles/test_fsm_b4.dir/<đường dẫn tới>/fsm.c.o firmware_esp32_cam/main/fsm.c
```

## 8. Việc làm tay trên phần cứng

Không có. Phase này chỉ chạy trên PC.

Nên làm thêm một việc tay: in bảng ở `fsm.md` mục 4 ra giấy và đánh dấu từng dòng khi đã có test cho dòng đó. Cách này giúp nhìn ra dòng nào còn sót.
