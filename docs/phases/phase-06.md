# P6. Độ bền: watchdog, dự phòng camera, tự nối lại Wi-Fi, rò PSRAM

| | |
|---|---|
| Nhánh | `feat/robustness` |
| Độ khó | Khó |
| Cần xong trước | P5 |
| Kết quả | Thiết bị chạy lâu không treo, không rò bộ nhớ. Khi một khối hỏng (camera, Wi-Fi, cảm biến, task bị treo) thì phần còn lại vẫn hoạt động, hoặc chip tự khởi động lại an toàn. |

## 1. Mục tiêu

- **TWDT:** cả hai task được đăng ký với Task Watchdog. Nếu một task treo thì chip tự reset (NFR6).
- **Dự phòng camera:** camera lỗi thì vẫn cảnh báo bằng còi, LED và UART (khối "Khởi tạo và chế độ dự phòng" trong spec).
- **Wi-Fi:** tự nối lại với thời gian chờ tăng dần. Mất mạng không ảnh hưởng tới cảnh báo tại chỗ (FR222 c).
- **PSRAM:** chứng minh không rò qua nhiều lần ALERT (NFR3).
- **Lỗi cảm biến:** đo thời gian phát hiện (NFR9).
- **Ghi nguyên nhân reset** lúc khởi động, để đếm được số lần reset ngoài ý muốn.

## 2. Không làm trong phase này

- Không đổi logic FSM hay giao thức. Nếu phát hiện lỗi logic thì sửa ở `fsm.c`, kèm test ở `tests/host`, và ghi lại trong phần "Sự cố" của `data/p6/results.md`.
- Không chuẩn hóa MISRA (P7).
- Không đo so sánh B3/B4 (P8).

## 3. File cần tạo hoặc sửa

| File | Nội dung |
|---|---|
| `firmware_esp32_cam/sdkconfig.defaults` | `CONFIG_ESP_TASK_WDT_EN=y`, `CONFIG_ESP_TASK_WDT_TIMEOUT_S=5`, `CONFIG_ESP_TASK_WDT_PANIC=y` (hết hạn watchdog thì reset). Bật brownout detector (mặc định đã bật, ghi rõ để không bị tắt nhầm). |
| `firmware_esp32_cam/main/main.c` | Hai task: `esp_task_wdt_add(NULL)` khi bắt đầu, `esp_task_wdt_reset()` mỗi vòng. `task_comm_network` dùng `xQueueReceive(..., pdMS_TO_TICKS(1000))`. Lúc boot ghi `esp_reset_reason()` bằng `ESP_LOGW` nếu lý do không phải bật nguồn. |
| `firmware_esp32_cam/main/camera_drv.c` | Đường lỗi của `camera_init()`. `camera_capture()` trả `ESP_ERR_INVALID_STATE` khi camera không dùng được. |
| `firmware_esp32_cam/main/comm_http.c` | Nối lại có chờ tăng dần: `WIFI_RETRY_MIN_MS` (1000) nhân đôi mỗi lần, tối đa `WIFI_RETRY_MAX_MS` (30000), dùng `esp_timer` một lần. Có IP thì đặt lại về giá trị nhỏ nhất. HTTP khi chưa có mạng thì trả lỗi ngay. |
| `firmware_esp32_cam/main/app_config.h`, `docs/spec.md` mục 4.1 | Thêm `WIFI_RETRY_MIN_MS`, `WIFI_RETRY_MAX_MS`, và macro chỉ dùng để thử `TEST_HOOK_HANG_COMM` (mặc định `0`) |
| `tools/psram_check.py` | Mục 4.4 |
| `tools/tests/test_psram_check.py` | Mục 5 |
| `data/p6/results.md` + log | Kết quả của từng bài thử ở mục 8 |

## 4. Công việc cụ thể

### 4.1. TWDT

1. Đăng ký và reset watchdog như ở mục 3.
2. Kiểm tra thời gian dài nhất có thể của một vòng `task_comm_network` (2 lần `fb_get` + HTTP 1000 ms) vẫn nhỏ hơn 5 s nhiều.
3. Khi `TEST_HOOK_HANG_COMM == 1`: sau 10 s, `task_comm_network` vào `for (;;) {}`. Đây là bản build chỉ để thử (mục 8.1), không bao giờ dùng để demo.

### 4.2. Dự phòng camera

1. `camera_init()` lỗi: `ESP_LOGE(TAG, "camera init failed: %s", esp_err_to_name(err))`, đặt `s_available = false`, `app_main` chạy tiếp.
2. `task_comm_network`: khi `!camera_is_available()` thì chỉ gửi `$ALRT` với `CAM=0`.
3. Kiểm tra lại đường `fb_get` trả `NULL` khi đang chạy: gửi `CAM=0`, không gọi HTTP, không gọi `camera_release()` với `NULL` (hoặc `camera_release()` bỏ qua `NULL`).

### 4.3. Wi-Fi

1. `WIFI_EVENT_STA_DISCONNECTED`:
   - xóa cờ "đã kết nối";
   - hẹn giờ nối lại theo thời gian chờ hiện tại, rồi nhân đôi thời gian chờ;
   - `ESP_LOGW` kèm lý do (`reason`).
2. `IP_EVENT_STA_GOT_IP`: đặt lại thời gian chờ về 1 s, ghi `ESP_LOGW("wifi up")`. Dùng mức WARN để vẫn thấy khi log ở chế độ demo.
3. Khi mất mạng, ảnh chụp được bị bỏ: trả frame buffer, ghi `#H ... HTTP=-1`. Khung UART vẫn có `CAM=1`, vì ảnh đã chụp thành công (D05). Ảnh không được gửi lại (D19).

### 4.4. `tools/psram_check.py`

```
python3 tools/psram_check.py <log> [--max-drop 1024] [--max-slope -1.0]
```

- Đọc mọi dòng `#P`. In: số điểm, giá trị PSRAM đầu, cuối, nhỏ nhất, và độ dốc của đường thẳng khớp theo bình phương tối thiểu (byte mỗi lần ALERT).
- **Đạt** (mã thoát 0) khi có ≥ 100 điểm, và `cuối ≥ đầu − max_drop`, và `độ dốc ≥ max_slope`. Ngược lại mã thoát 1.
- In tương tự cho `HEAP` (heap nội) để tham khảo, không tính vào kết quả đạt hay không.

## 5. Test cần viết

| Test | Loại | Kiểm tra |
|---|---|---|
| `test_psram_flat` | pytest | 150 điểm `#P` có PSRAM không đổi (± 32 byte ngẫu nhiên, seed cố định): đạt |
| `test_psram_leak` | pytest | Mỗi lần ALERT giảm 40 byte: không đạt, độ dốc in ra ≈ −40 |
| `test_psram_too_few` | pytest | 50 điểm: không đạt, có thông báo "cần ≥ 100" |
| `test_psram_ignores_noise` | pytest | Log có lẫn `$ALRT`, `#M`, log ESP-IDF: kết quả giống hệt khi chỉ có dòng `#P` |
| Test C | ctest | Không thêm, trừ khi sửa `fsm.c` (sửa thì phải có test tái hiện lỗi). |

## 6. Tiêu chí nghiệm thu

- [ ] **NFR6:** với `TEST_HOOK_HANG_COMM=1`, sau khoảng 15 s log có thông báo của TWDT nhắc tới `comm`, rồi chip reset. Lúc boot lại, log ghi lý do reset là watchdog.
- [ ] **Dự phòng:** tháo camera rồi boot. Có `camera init failed`, còi kêu 5 Hz khi vật ở 50 cm, khung `LVL=2,CAM=0`, không có `#H`.
- [ ] **FR222 (c):** tắt router 30 s rồi bật. Còi, LED và UART không bị gián đoạn. Có `wifi up` trong vòng 60 s sau khi router phát Wi-Fi trở lại. Ảnh của lần ALERT sau đó tới được server. Chip không reset.
- [ ] **NFR3:** chạy liên tục ≥ 30 phút với vật đứng yên ở 50 cm (khoảng 800 lần ALERT). `psram_check.py` đạt.
- [ ] **NFR9:** từ dòng `#M` có `RAW=0` đầu tiên tới khung `DIST=0`: chênh lệch TS ≤ 600 ms.
- [ ] Trong cả bài chạy 30 phút: 0 dòng `Brownout`. Không có reset ngoài ý muốn: lệnh `grep -c "rst:"` chỉ ra 1.
- [ ] Bản build demo (`TEST_HOOK_HANG_COMM=0`) đã được nạp lại, và chạy đúng như P5.
- [ ] `ctest` và `pytest` qua. `idf.py build` có 0 cảnh báo.

## 7. Lệnh xác minh

```bash
cd firmware_esp32_cam
idf.py -B build_hang -DTEST_HOOK_HANG_COMM=1 build && idf.py -B build_hang -p /dev/ttyUSB0 flash
cd .. && python3 tools/capture_serial.py --seconds 40 --out data/p6/twdt.log && grep -iE "task_wdt|reset reason" data/p6/twdt.log

cd firmware_esp32_cam && idf.py -B build_meas -DMEASURE_LOG_ENABLED=1 build && idf.py -B build_meas -p /dev/ttyUSB0 flash
cd .. && python3 tools/capture_serial.py --seconds 1800 --out data/p6/soak_30min.log
python3 tools/psram_check.py data/p6/soak_30min.log
grep -c "Brownout" data/p6/soak_30min.log; grep -c "rst:" data/p6/soak_30min.log
```

Bản build có `TEST_HOOK_HANG_COMM` thì main/CMakeLists phải chuyển tiếp macro này, giống `FILTER_ENABLED` ở P2.

## 8. Việc làm tay trên phần cứng

### 8.1. Thử watchdog

1. Nạp bản `build_hang` (mục 7). Ghi log 40 s.
2. Khoảng giây thứ 15, log phải báo task watchdog, rồi chip khởi động lại.
3. **Nạp lại bản build bình thường ngay sau đó.**

### 8.2. Thử tháo camera

1. **Rút nguồn hoàn toàn.** Không tháo hay cắm cáp FPC khi đang có điện, vì có thể hỏng camera.
2. Mở nắp khóa FPC, rút cáp camera ra.
3. Cấp nguồn, ghi log. Đưa vật vào 50 cm, kiểm tra còi và khung `CAM=0`.
4. Rút nguồn, lắp camera lại như P1 mục 8.1, kiểm tra lại là ảnh chụp được.

### 8.3. Thử mất Wi-Fi

1. Chạy hệ thống bình thường, ghi log (`--seconds 300`), mở Web UI.
2. Rút nguồn router (hoặc tắt Wi-Fi trong trang quản trị router). Ghi lại giờ.
3. Trong lúc router tắt, đưa vật vào 50 cm vài lần: còi và LED phải vẫn đúng.
4. Sau 30 s, cắm lại router. Ghi lại giờ router phát Wi-Fi trở lại (đèn Wi-Fi sáng).
5. Tìm `wifi up` trong log. Đưa vật vào lại: ảnh phải hiện trên Web UI.

### 8.4. Chạy dài 30 phút

1. Đặt một vật cố định (hộp, chai nước) ở khoảng 50 cm trước cảm biến. Hệ thống sẽ chụp khoảng mỗi 2 s.
2. Chạy `http_server.py` và `capture_serial.py --seconds 1800`. Nguồn phải là nguồn riêng 5 V ≥ 1 A.
3. Trong 30 phút không chạm vào thiết bị. Còi sẽ kêu liên tục: có thể dán băng dính lên lỗ còi để giảm tiếng (không ảnh hưởng tới kết quả).
4. Chạy `psram_check.py` và hai lệnh `grep` ở mục 7. Ghi kết quả vào `results.md`.

### 8.5. Đo thời gian phát hiện lỗi cảm biến

Dùng bản build đo. Rút dây Echo trong lúc ghi log. Dùng TS trong log để tính NFR9 (mục 6), không cần dụng cụ.
