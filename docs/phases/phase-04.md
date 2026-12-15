# P4. `sensor_drv`, LED và còi, `task_sensor_fsm`, gửi UART thật

| | |
|---|---|
| Nhánh | `feat/sensor-filter`. Nhánh này đã được gộp ở P2: chạy `git switch feat/sensor-filter && git merge main` trước khi làm, hoặc xóa đi rồi tạo lại từ `main`. |
| Độ khó | Khó |
| Cần xong trước | P2, P3 |
| Kết quả | Thiết bị đo khoảng cách thật, cảnh báo bằng LED và còi đúng theo mức, gửi khung `$ALRT` thật lên PC. Chưa có camera và Wi-Fi. |

## 1. Mục tiêu

- Viết `sensor_drv` đo HC-SR04P, có timeout ở cả hai bước chờ (D10).
- Tạo `task_sensor_fsm` trên Core 1, chạy bằng `vTaskDelayUntil()` (D06), nối `sensor_drv` → `filter` → `fsm` → GPIO và UART.
- Đo thực tế: chu kỳ quét, sai số khoảng cách, thời gian chạy (NFR1), nhịp LED và còi, và việc còi không kêu lúc boot (D09).

## 2. Không làm trong phase này

- **Chưa có hàng đợi và `task_comm_network`.** Ở P4, `task_sensor_fsm` gọi thẳng `comm_uart_send_alert(&ev, false)`, đánh dấu bằng `/* TODO(P5): chuyển sang xAlertQueue */`. Vì vậy mọi khung đều có `CAM=0`.
- Không làm camera, Wi-Fi, HTTP.
- Chưa đăng ký TWDT (P6).

## 3. File cần tạo hoặc sửa

| File | Nội dung |
|---|---|
| `firmware_esp32_cam/main/sensor_drv.h` / `.c` | `sensor_init()`, `sensor_read_cm()` (`spec.md` mục 5.1) |
| `firmware_esp32_cam/main/main.c` | `app_main()` theo `spec.md` mục 5.4, bước 1–3 và 6 (chỉ một task). Hàm `task_sensor_fsm()` theo mục 5.5. |
| `firmware_esp32_cam/main/comm_uart.c` | Viết đầy đủ `comm_uart_send_measure()` (dòng `#M`, `spec.md` mục 5.3) |
| `firmware_esp32_cam/main/CMakeLists.txt` | Thêm `sensor_drv.c`, `comm_uart.c`, `alrt_frame.c` vào `SRCS`. `REQUIRES` các component `driver` và `esp_timer`. |
| `data/p4/` | Log và bảng đo ở mục 8 |
| `data/p4/buzzer_module.md` | Kết quả đo module còi và giá trị `BUZZER_ACTIVE_LEVEL` đã chọn (D09) |

## 4. Công việc cụ thể

### 4.1. `sensor_drv.c`

1. `sensor_init()`:
   - `gpio_config()`: GPIO14 là output, GPIO13 là input, không bật điện trở kéo.
   - Đặt GPIO14 ở mức 0.
2. `sensor_read_cm(uint16_t *out_cm)`:
   1. Kiểm tra `out_cm != NULL`, nếu không thì trả `ESP_ERR_INVALID_ARG`.
   2. Phát xung Trig: đặt GPIO14 lên 1, chờ `TRIG_PULSE_US` bằng `esp_rom_delay_us()`, đặt về 0.
   3. **Chờ sườn lên** của Echo. Mỗi vòng so `esp_timer_get_time()` với mốc bắt đầu. Quá `ECHO_TIMEOUT_US` thì trả `ESP_ERR_TIMEOUT`.
   4. Ghi lại `t_rise`.
   5. **Chờ sườn xuống**, có timeout giống hệt bước 3.
   6. Ghi lại `t_fall`, tính `t = t_fall − t_rise` (µs).
   7. Đổi sang cm bằng số nguyên: `cm = (t × 343 + 10000) / 20000`, tức `t × 0.0343 / 2`, làm tròn. Dùng `uint32_t`: `25000 × 343` vẫn chưa tràn.
   8. Ngoài [`DIST_MIN_CM`, `DIST_MAX_CM`] thì trả `ESP_ERR_INVALID_RESPONSE`. Ngược lại ghi `*out_cm` và trả `ESP_OK`.
3. Không tắt ngắt khi đo. Sai số do bị ngắt chen vào vài µs là chấp nhận được (1 µs ≈ 0.017 cm).

### 4.2. `task_sensor_fsm` và `app_main`

1. `app_main()`:
   1. **Dòng đầu tiên:** đặt GPIO15 làm output ở mức tắt còi.
   2. `comm_uart_init()`, cấu hình GPIO2, `sensor_init()`, `filter_reset()`, `fsm_init()`.
   3. `xTaskCreatePinnedToCore(task_sensor_fsm, "sensor_fsm", TASK_SENSOR_STACK, NULL, TASK_SENSOR_PRIO, NULL, TASK_SENSOR_CORE)`.
   4. Bước nào thất bại thì `ESP_LOGE` rồi `esp_restart()` (`spec.md` mục 5.4).
2. `task_sensor_fsm`: làm đúng 7 bước ở `spec.md` mục 5.5. Đo `exec_us` quanh `filter_update()` + `fsm_step()` để in vào `#M`.
3. Ghi GPIO15: `gpio_set_level(PIN_ALERT_BUZZER, out.buzzer_on ? BUZZER_ACTIVE_LEVEL : !BUZZER_ACTIVE_LEVEL)`. Viết thành một hàm `static` cho rõ ràng.

### 4.3. Hai bản build cần dùng

- **Demo:** `MEASURE_LOG_ENABLED = 0`, `APP_LOG_LEVEL = ESP_LOG_WARN`.
- **Đo:** `idf.py -B build_meas -DMEASURE_LOG_ENABLED=1 build`.

## 5. Test cần viết

- **Test trên PC:** không thêm test mới cho `sensor_drv` (nó gọi GPIO). Mọi test của P2 và P3 phải vẫn qua.
- **Test trên board** (thủ công, mục 8): mỗi bước có tệp log trong `data/p4/` và một dòng kết quả trong `data/p4/results.md`.
- **Script phân tích nhỏ** (đưa vào `tools/` để P8 dùng lại):
  - `tools/m_stats.py <log>`: đọc các dòng `#M`, in chu kỳ trung bình và lớn nhất, `US` lớn nhất, trung bình và độ lệch chuẩn của `RAW` theo từng đoạn.
  - pytest `test_m_stats.py`: dùng log giả có số liệu biết trước, kiểm tra từng con số in ra.

## 6. Tiêu chí nghiệm thu

Mỗi mục ghi kết quả đo thật vào `data/p4/results.md`.

- [ ] **FR111 (a):** trong 60 s, chu kỳ trung bình là 50 ± 1 ms, lớn nhất ≤ 100 ms.
- [ ] **FR111 (b):** ở 30, 80, 150, 300 cm, sai lệch trung bình (20 mẫu) ≤ max(2 cm, 2 %).
- [ ] **FR112 (a):** rút dây Echo, mỗi mẫu trả lỗi. TS giữa các dòng `#M` vẫn đều 50 ms.
- [ ] **FR112 (b) (c):** vào lỗi cảm biến ở mẫu hỏng thứ 11 (khoảng 550 ms), có khung `DIST=0` lặp lại mỗi 1 s. Cắm lại dây thì sau 5 mẫu hợp lệ có khung với `DIST` thật.
- [ ] **FR31 (a):** ở 200, 120, 50 cm, LED và còi đúng bảng ở `fsm.md` mục 3, sai số ± 1 chu kỳ.
- [ ] **FR31 (c):** boot 10 lần, không lần nào còi kêu.
- [ ] **FR221 (b) (c) (d):** nhắc lại đúng 1 s. Ở mức 0 không có khung nào. Sau boot có khung đầu tiên trong vòng 500 ms.
- [ ] **NFR1:** `US` lớn nhất < 100 µs qua ít nhất 1000 chu kỳ.
- [ ] **NFR2:** `idf.py size-files`: phần dữ liệu tĩnh của `filter` < 50 byte.
- [ ] Kịch bản ở `fsm.md` mục 8 (phần không có ảnh) chạy lại được bằng tay. Chuỗi khung khớp bảng, chỉ khác `CAM=0`.
- [ ] `ctest` và `pytest` vẫn qua. `idf.py build` có 0 cảnh báo.

## 7. Lệnh xác minh

```bash
. ~/esp/esp-idf/export.sh && cd firmware_esp32_cam
idf.py -B build_meas -DMEASURE_LOG_ENABLED=1 build && idf.py -B build_meas -p /dev/ttyUSB0 flash
cd .. && python3 tools/capture_serial.py --seconds 60 --out data/p4/period_60s.log
python3 tools/m_stats.py data/p4/period_60s.log                 # chu kỳ, US lớn nhất
python3 tools/serial_logger.py --replay data/p4/levels.log      # khung ở các mức
cd firmware_esp32_cam && idf.py -B build_meas size-files | grep -E "filter|fsm"
```

## 8. Việc làm tay trên phần cứng

### 8.1. Đo module còi để chọn cách nối (D09)

Làm việc này **trước khi** nối còi vào ESP32.

1. Cần một đồng hồ vạn năng. Vặn về thang đo **điện áp một chiều** (V⎓), mức 20 V.
2. Cấp nguồn cho riêng module còi: VCC nối 5 V, GND nối GND. **Chân I/O để hở**, không nối gì.
3. Que đen đặt vào GND, que đỏ đặt vào chân I/O. Đọc số.
4. Đọc kết quả:
   - **Gần 0 V:** module kích mức cao (thường dùng transistor NPN). Thử chạm I/O vào 3.3 V: còi phải kêu. Chọn `BUZZER_ACTIVE_LEVEL = 1U`, và lắp thêm điện trở 10 kΩ từ GPIO15 xuống GND.
   - **Khoảng 4–5 V:** module kích mức thấp (thường dùng PNP). **Không** nối thẳng I/O vào ESP32. Thử cấp VCC của module bằng 3.3 V: nếu còi vẫn kêu khi chạm I/O xuống GND và im khi I/O ở 3.3 V, thì cấp module bằng 3V3 và chọn `BUZZER_ACTIVE_LEVEL = 0U`. Nếu không được thì đổi sang module kích mức cao, hoặc thêm một transistor NPN đệm.
5. Ghi số đo, loại module và lựa chọn vào `data/p4/buzzer_module.md`. Sửa `BUZZER_ACTIVE_LEVEL` trong `app_config.h`.

### 8.2. Nối mạch

**Rút nguồn trước khi nối.** Nối theo bảng ở `spec.md` mục 3.

| Linh kiện | Nối |
|---|---|
| HC-SR04P | VCC → 3V3, GND → GND, Trig → GPIO14, Echo → GPIO13 |
| LED | GPIO2 → điện trở 330 Ω → chân dài (anode) của LED. Chân ngắn (cathode) → GND. |
| Module còi | VCC → 5 V (hoặc 3V3, theo kết quả 8.1), GND → GND, I/O → GPIO15. Thêm 10 kΩ từ GPIO15 xuống GND nếu là module kích mức cao. |

Kiểm tra trước khi cấp nguồn:
- Mọi GND đã nối chung.
- Không có dây 5 V nào chạm vào chân GPIO.
- GPIO0 chỉ nối GND khi nạp code.

### 8.3. Đo chu kỳ và sai số khoảng cách

1. Nạp bản build "Đo" (mục 4.3).
2. Đặt cảm biến cố định, hướng vào một tấm phẳng và cứng (bìa cứng, cửa tủ), vuông góc với cảm biến.
3. Dùng thước đo khoảng cách từ **mặt trước** cảm biến tới tấm: 30, 80, 150, 300 cm.
4. Ở mỗi vị trí, ghi log 5 s (`--seconds 5 --out data/p4/dist_<cm>.log`).
5. Chạy `m_stats.py` cho từng tệp. Ghi kết quả vào `results.md`.
6. Nếu thấy giá trị nhảy ngẫu nhiên về vài chục cm ("bóng ma", D10), thử đổi `SCAN_PERIOD_MS` thành 60, đo lại, rồi ghi cả hai kết quả.

### 8.4. Kiểm tra LED và còi

Nếu có **logic analyzer** (loại rẻ, dùng với PulseView: `sudo apt install pulseview`):
- Nối kênh 0 vào GPIO2, kênh 1 vào GPIO15, GND chung.
- Ghi ở 1 kHz trong 5 s cho mỗi vị trí 200, 120, 50 cm.
- Đo độ rộng các mức cao và mức thấp, so với bảng ở `fsm.md` mục 3.

Nếu không có logic analyzer:
- Quay video điện thoại ở chế độ chậm (slow motion) để xem LED.
- Ghi âm còi rồi mở bằng Audacity (`sudo apt install audacity`) để đo khoảng cách giữa các tiếng bíp.

### 8.5. Kiểm tra lỗi cảm biến

1. Đang chạy, đang ghi log thì rút dây Echo. Đếm thời gian tới khi LED bắt đầu nháy nhanh.
2. Sau khoảng 3 s, cắm lại dây.
3. Đọc log: tìm khung `DIST=0` và khung đầu tiên sau khi cắm lại.

### 8.6. Còi lúc boot

Nhấn RST 10 lần, mỗi lần chờ 3 s. Lắng nghe: không lần nào có tiếng kêu ngắn trước khi chương trình chạy. Nếu có, xem lại điện trở kéo ở 8.1.
