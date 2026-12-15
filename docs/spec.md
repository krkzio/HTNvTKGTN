# Đặc tả kỹ thuật firmware ESP32-CAM

Hệ thống giám sát và cảnh báo vật cản dùng ESP32-CAM (AI-Thinker), cảm biến siêu âm HC-SR04P, camera OV2640, còi và LED.

## 0. Cách đọc tài liệu này

- **Nguồn:** tài liệu này tổng hợp từ `docs/report.pdf` (báo cáo) và `docs/decisions.md` (các quyết định D01–D19). **Nếu hai nguồn khác nhau, theo `decisions.md`.**
- **Tài liệu liên quan:**
  - [`uart-protocol.md`](uart-protocol.md): khung tin `$ALRT` gửi qua UART.
  - [`fsm.md`](fsm.md): máy trạng thái, LED, còi, lỗi cảm biến.
- **Mã yêu cầu** (FR111, FR212...) giữ nguyên như ở mục 2.1 của báo cáo. Các yêu cầu phi chức năng báo cáo không đánh mã, ở đây đặt mã `NFRx`.
- Mỗi yêu cầu có **tiêu chí kiểm tra**: một việc làm được trên phần cứng thật hoặc trên máy tính, cho kết quả đạt hoặc không đạt.
- **Môi trường:** Ubuntu, ESP-IDF v5.5.1. `esp32-camera` lấy qua ESP Component Manager. Cổng nối tiếp trên PC là `/dev/ttyUSB0` (D15).

### Thuật ngữ

| Từ | Nghĩa |
|---|---|
| d, `d_filt` | Khoảng cách đã lọc (cm), là đầu ra của module `filter` |
| `d_raw` | Khoảng cách thô của một lần đo (cm) |
| Mẫu hỏng | Lần đo bị timeout Echo, hoặc cho kết quả ngoài [2, 400] cm (D10) |
| Lỗi cảm biến | Có hơn 10 mẫu hỏng liên tiếp (D16) |
| Mức (level) | 0 = bình thường, 1 = chú ý, 2 = nguy hiểm (D02, D03) |
| Chu kỳ | Một vòng của `task_sensor_fsm`, dài `SCAN_PERIOD_MS` |
| B3 / B4 | Bước 3: chạy baseline (`FILTER_ENABLED = 0`). Bước 4: bản cải tiến (`FILTER_ENABLED = 1`) (D12) |
| p95 | Giá trị mà 95 % số lần đo nhỏ hơn nó |

---

## 1. Yêu cầu chức năng

### FR1. Thu thập và tiền xử lý ngoại vi

#### FR111. Thu thập dữ liệu khoảng cách

| | |
|---|---|
| Yêu cầu | Đo khoảng cách bằng HC-SR04P: xung Trig `TRIG_PULSE_US` (10 µs) trên GPIO14, đo độ rộng xung Echo trên GPIO13 bằng `esp_timer_get_time()`. Mỗi chu kỳ `SCAN_PERIOD_MS` đo một lần. Công thức: d = t × 0.0343 / 2 (t tính bằng µs, d tính bằng cm). PIR không thuộc phạm vi (D14). |
| Tiêu chí kiểm tra | (a) Bật `MEASURE_LOG_ENABLED`, ghi dòng `#M` trong 60 s. Khoảng cách giữa hai TS liên tiếp có trung bình bằng `SCAN_PERIOD_MS` ± 1 ms, không có khoảng nào vượt 2 × `SCAN_PERIOD_MS`. (b) Đặt tấm phẳng ở 30, 80, 150, 300 cm (đo bằng thước), lấy trung bình 20 mẫu `d_raw` ở mỗi vị trí. Sai lệch \|d − thước\| ≤ max(2 cm, 2 % × d) (D19). |

#### FR112. Kiểm tra tính hợp lệ của dữ liệu thô và lỗi cảm biến

| | |
|---|---|
| Yêu cầu | Lần đo bị coi là **mẫu hỏng** khi chờ sườn lên hoặc chờ sườn xuống của Echo quá `ECHO_TIMEOUT_US`, hoặc khi `d_raw` nằm ngoài [`DIST_MIN_CM`, `DIST_MAX_CM`]. Mẫu hỏng không đưa vào bộ lọc, bộ đếm K đứng yên. Có **hơn** `SENSOR_FAULT_LIMIT` (10) mẫu hỏng liên tiếp thì vào **lỗi cảm biến**: log lỗi, LED nháy nhanh, còi tắt, không cảnh báo, gửi `DIST=0`. Thoát lỗi khi có `SENSOR_RECOVER_CYCLES` (5) mẫu hợp lệ liên tiếp. Chi tiết ở `fsm.md` mục 5 (D16). |
| Tiêu chí kiểm tra | (a) Rút dây Echo. Mỗi lần đo phải trả `ESP_ERR_TIMEOUT` trong ≤ 26 ms, và task không bị treo (TWDT không reset). (b) Rút dây Echo trong 2 s. Ở mẫu hỏng thứ 11 liên tiếp (khoảng 550 ms) có một dòng `E (...)`, LED nháy 100/100 ms, còi tắt, có khung `DIST=0,LVL=0,CAM=0` và khung này lặp lại mỗi 1000 ms, không có ảnh nào. (c) Cắm lại dây. Sau 5 mẫu hợp lệ (khoảng 250 ms), LED quay về mẫu theo mức và có một khung với `DIST` thật. (d) Che cảm biến để có 1–10 mẫu hỏng xen kẽ: mức cảnh báo không đổi chỉ vì các mẫu hỏng đó. |

#### FR121. Chụp ảnh theo sự kiện

| | |
|---|---|
| Yêu cầu | Camera chỉ chụp khi FSM **vào** `STATE_ALERT` (từ IDLE hoặc WARN khi mức lên 2, hoặc từ COOLDOWN khi hết giờ mà d < 90 cm, xem D02). Không stream liên tục. Mỗi lần vào ALERT chụp đúng 1 ảnh, theo quy trình: lấy khung thứ nhất rồi trả ngay, lấy khung thứ hai để gửi (D07). |
| Tiêu chí kiểm tra | (a) Trong 10 phút thử, số ảnh server nhận được bằng số dòng `$ALRT` có `CAM=1`, và bằng số lần vào ALERT trong log (trừ các lần HTTP lỗi, được đếm riêng). (b) Khi chỉ ở IDLE hoặc WARN (vật ở khoảng 100–300 cm) thì không có ảnh nào. (c) Đặt vật ở 50 cm lúc t = 0. Ảnh gửi đi phải có vật, tức không phải ảnh cũ chụp trước t = 0. (d) Vật đứng yên ở 50 cm trong 20 s: số ảnh trong khoảng 9–10 (mỗi khoảng 2.05 s một ảnh). |

#### FR122. Cấu hình khung hình

| | |
|---|---|
| Yêu cầu | JPEG nén phần cứng, `CAM_FRAME_SIZE = FRAMESIZE_VGA` (640 × 480), `CAM_JPEG_QUALITY = 12`, `fb_count = 1`, `fb_location = CAMERA_FB_IN_PSRAM`, `grab_mode = CAMERA_GRAB_WHEN_EMPTY` (D07, D19). |
| Tiêu chí kiểm tra | Log `fb->width`, `fb->height`, `fb->len` của 20 ảnh chụp trong phòng có đèn. Kích thước là 640 × 480 và `fb->len` ≤ 35840 byte. Nếu không đạt, đổi sang quality 15 rồi QVGA theo D19 và ghi số liệu cả hai lần. |

### FR2. Xử lý nhúng và truyền thông

#### FR211. Bộ lọc số giảm báo động giả

| | |
|---|---|
| Yêu cầu | Khi `FILTER_ENABLED == 1`: trung bình trượt trên bộ đệm vòng tĩnh `FILTER_WIN_SIZE` (5) mẫu hợp lệ, chỉ dùng phép toán số nguyên. Chưa tính mức cho tới khi đủ 5 mẫu (D18). Mức chỉ đổi khi điều kiện đúng đủ `CONFIRM_CYCLES` (3) chu kỳ liên tiếp, với trễ `HYST_CM` (10) (D03). Khi `FILTER_ENABLED == 0`: dùng `d_raw`, `CONFIRM_CYCLES = 1`, `HYST_CM = 0` (D12). |
| Tiêu chí kiểm tra | (a) Kiểm thử đơn vị `filter`: 4 mẫu đầu thì `filter_update()` trả `false`, mẫu thứ 5 trả `true`. `100,100,100,100,100` cho ra 100. Thêm 1 gai `20` thì ra 84, không nhỏ hơn 80, nên mức không lên 2. (b) Kiểm thử đơn vị `fsm`: từ mức 1, chuỗi d = 79, 79, 85 không làm mức lên 2. Chuỗi 79, 79, 79 làm mức lên 2 ở chu kỳ thứ 3. Chuỗi 79, (hỏng), 79, 79 cũng lên 2 ở mẫu hợp lệ thứ 3. (c) Biên dịch với `FILTER_ENABLED = 0`: d = 79 làm mức lên 2 ngay ở chu kỳ đầu. |

#### FR212. Máy trạng thái và COOLDOWN

| | |
|---|---|
| Yêu cầu | FSM 4 trạng thái `STATE_IDLE`, `STATE_WARN`, `STATE_ALERT`, `STATE_COOLDOWN`, với COOLDOWN dài `COOLDOWN_MS` (2000 ms). Đặc tả đầy đủ ở `fsm.md` mục 4. |
| Tiêu chí kiểm tra | (a) Mỗi dòng 0–14 trong bảng ở `fsm.md` mục 4, và mỗi dòng E1–E6 ở mục 5, có ít nhất một ca kiểm thử đơn vị của `fsm_step()` chạy trên máy tính (biên dịch `fsm.c` bằng gcc, không cần ESP32). (b) Trên phần cứng, chạy lại kịch bản ở `fsm.md` mục 8. Chuỗi khung `$ALRT` thu được khớp với bảng (sai số TS ± 1 chu kỳ). |

#### FR221. Giao tiếp UART có kiểm tra lỗi

| | |
|---|---|
| Yêu cầu | UART0, 115200 bps, 8N1, dùng chung với log (D04). Gửi khung `$ALRT` theo `uart-protocol.md`, tức là theo các quy tắc ở D01, D16, D18. Log ESP-IDF đặt mức INFO khi phát triển, WARN khi đo hoặc demo. |
| Tiêu chí kiểm tra | (a) Chạy 10 phút với kịch bản di chuyển vật. `serial_logger.py` nhận khung hợp lệ ≥ 99 % (Bảng 3.10). (b) Khi mức không đổi và khác 0: khoảng cách giữa các khung là `REPEAT_MS` ± 1 chu kỳ. (c) Mức 0 đứng yên thì không có khung nào. (d) Sau mỗi lần boot có đúng một khung đầu tiên trong vòng 500 ms. |

#### FR222. Truyền ảnh qua Wi-Fi HTTP

| | |
|---|---|
| Yêu cầu | `POST /upload`, `Content-Type: image/jpeg`, thân là JPEG thô. Header `X-Dist-Cm`, `X-Level`, `X-Ts` (D11). Timeout `HTTP_TIMEOUT_MS` (1000 ms). Lỗi hoặc timeout thì **không gửi lại**, chỉ ghi `ESP_LOGW` và tăng bộ đếm lỗi (D19). Gửi xong, lỗi hay timeout đều phải trả frame buffer. Wi-Fi tự kết nối lại khi mất mạng. |
| Tiêu chí kiểm tra | (a) Đo 50 lần thời gian của `esp_http_client_perform()`: p95 < 300 ms trong mạng LAN. Thời gian từ lúc vào ALERT đến lúc server trả lời được ghi lại để tham khảo (D19). (b) `curl -X POST --data-binary @a.jpg -H "Content-Type: image/jpeg" -H "X-Dist-Cm: 75" -H "X-Level: 2" -H "X-Ts: 1000" http://<ip>:<port>/upload` lưu được ảnh trên server. (c) Tắt router 30 s rồi bật lại. Firmware kết nối lại mà không reset, và ảnh của lần ALERT tiếp theo tới được server. Trong lúc mất mạng, còi, LED và UART vẫn chạy bình thường. |

#### Khởi tạo và chế độ dự phòng (mục 2.3.1 báo cáo)

| | |
|---|---|
| Yêu cầu | Khi boot, kiểm tra lần lượt GPIO, UART, camera, PSRAM, Wi-Fi. Nếu `camera_init()` thất bại: ghi `ESP_LOGE` kèm mã lỗi, chạy tiếp ở **chế độ dự phòng**. Ở chế độ này vẫn cảnh báo bằng còi, LED và UART, nhưng không chụp ảnh (`CAM=0`). LED không có mẫu riêng cho chế độ dự phòng: PC nhận ra qua các khung `LVL=2` có `CAM=0`. |
| Tiêu chí kiểm tra | Tháo cáp FPC camera rồi boot. Có dòng `E (...)` về camera, đưa vật tới 50 cm thì còi kêu 5 Hz, có `$ALRT ... LVL=2,CAM=0`, không có HTTP POST. |

### FR3. Cảnh báo và phản hồi trạng thái

#### FR31. Cảnh báo tại chỗ bằng âm thanh và ánh sáng

| | |
|---|---|
| Yêu cầu | LED và còi đi theo **mức** (D02), với các mẫu bật/tắt ở `fsm.md` mục 3 (D17). Cảnh báo tại chỗ không phụ thuộc Wi-Fi. |
| Tiêu chí kiểm tra | (a) Đặt vật ở 200, 120, 50 cm. Đo GPIO2 và GPIO15 bằng máy hiện sóng hoặc logic analyzer: thời gian bật/tắt khớp bảng ở `fsm.md` mục 3, sai số ± 1 chu kỳ. (b) Tắt router rồi lặp lại (a): kết quả như cũ. (c) Boot 10 lần: không lần nào còi kêu trước `app_main` (D09). |

#### FR32. Giao diện giám sát và log trên PC

| | |
|---|---|
| Yêu cầu | `serial_logger.py` (pyserial): đọc `/dev/ttyUSB0` ở 115200 bps, dùng hàm `parse()` ở `uart-protocol.md` mục 5, ghi CSV theo `uart-protocol.md` mục 8 (có giờ PC, cột lỗi cảm biến, phát hiện khởi động lại). `http_server.py` (Flask, cổng `SERVER_PORT`): nhận `POST /upload` bằng `request.get_data()`, lưu `capture_YYYYMMDD_HHMMSS_<ts>.jpg` theo giờ PC, hiển thị ảnh mới nhất, khoảng cách và trạng thái cảm biến trên Web UI. |
| Tiêu chí kiểm tra | (a) Cho `serial_logger.py` đọc tệp chứa 5 khung đúng và 3 khung sai ở `uart-protocol.md` mục 6–7. Kết quả là 5 dòng CSV (dòng 5 có `SENSOR_FAULT=1`) và 3 dòng báo lỗi. (b) Gửi ảnh bằng lệnh `curl` ở FR222(b) thì có tệp ảnh đúng tên mẫu, mở được. (c) Web UI hiện ảnh mới nhất trong ≤ 2 s sau khi server nhận. Khi khung gần nhất là `DIST=0`, Web UI hiện "Cảm biến lỗi". |

Thêm hậu tố `<ts>` vào tên tệp ảnh để hai ảnh trong cùng một giây không ghi đè nhau. Từ khi có quy tắc chụp lại khoảng 2 s/ảnh (D02), trường hợp này có thể xảy ra khi hai lần chụp nằm ở hai phía của mốc đổi giây.

---

## 2. Yêu cầu phi chức năng

| Mã | Yêu cầu | Nguồn | Tiêu chí kiểm tra |
|---|---|---|---|
| NFR1 | Lọc và chuyển trạng thái mỗi chu kỳ chạy < 0.1 ms. Không tính thời gian chờ Echo. | Bảng 3.3 | Đo bằng `esp_timer_get_time()` quanh `filter_update()` và `fsm_step()` qua 1000 chu kỳ. Giá trị lớn nhất < 100 µs. |
| NFR2 | Dữ liệu tĩnh của bộ lọc < 50 byte. | Bảng 3.3 (chặt hơn mức < 64 B ở Bảng 3.3a, nên đạt được cả hai) | `idf.py size-files`: phần `.bss` + `.data` của `filter.c.obj` < 50 byte. |
| NFR3 | Không rò rỉ PSRAM. | Bảng 3.10 | Ghi `heap_caps_get_free_size(MALLOC_CAP_SPIRAM)` sau mỗi lần ALERT, qua 100 lần ALERT. Lần thứ 100 nhỏ hơn lần thứ 1 không quá 1024 byte, và không có xu hướng giảm dần. |
| NFR4 | Biên dịch không có cảnh báo với `-Wall -Wextra`. | Bảng 3.10 | `idf.py build` cho 0 dòng `warning:` từ các tệp trong `main/`. |
| NFR5 | B4 giảm > 85 % số lần báo giả so với B3, **và** vẫn phát hiện đủ vật thật. | Bảng 3.3, Bảng 3.10, D12, D19 | Kịch bản "không có vật thật" ở D19 (3 lần × 5 phút). Đếm số lần vào ALERT: (B3 − B4) / B3 > 0.85. Đồng thời B4 phát hiện 10/10 lần một người bước vào 50 cm. Nếu B3 không có báo giả nào thì ghi nhận kết quả đó, không được tự tạo nhiễu. |
| NFR6 | Cả hai task được đăng ký với Task Watchdog (TWDT). | 3.1.6 | Ở một bản thử, cố ý chặn `task_comm_network` bằng `while(1){}`. TWDT báo lỗi và reset chip. |
| NFR7 | Không dùng `malloc`/`free` trong vòng lặp của hai task. | 3.1.6 | `grep -nE "\b(malloc\|calloc\|realloc\|free)\b" main/*.c` không có kết quả nào trong thân vòng lặp task. |
| NFR8 | Không commit thông tin bí mật. | D08 | `git ls-files main/secrets.h` cho kết quả rỗng. `.gitignore` có dòng `main/secrets.h`. |
| NFR9 | Lỗi cảm biến được báo trong ≤ 600 ms. | D16 | Từ lúc rút dây Echo (đánh dấu bằng logic analyzer) đến khung `DIST=0`: ≤ 600 ms. |

---

## 3. Bảng nối chân

Theo Bảng 3.8 của báo cáo, đã sửa theo D09.

| Thiết bị | Chân thiết bị | Chân ESP32-CAM | Cấu hình | Macro | Ghi chú |
|---|---|---|---|---|---|
| Nguồn | 5V / GND | 5V / GND | Nguồn chính | | Nguồn ≥ 1 A, tụ 100 µF đặt sát chân 5V–GND. Mọi khối dùng chung GND. |
| HC-SR04P | VCC | 3V3 | Nguồn | | Cấp 3.3 V để Echo ra mức 3.3 V. |
| HC-SR04P | Trig | GPIO14 | Output, mức đầu là thấp | `PIN_HC_TRIG` | Chân của khe SD, rảnh vì không dùng thẻ. |
| HC-SR04P | Echo | GPIO13 | Input | `PIN_HC_ECHO` | Không phải chân strapping. |
| HC-SR04P | GND | GND | | | |
| Module còi 3 chân | VCC | 5V (hoặc 3V3, xem D09) | Nguồn | | Chọn theo loại module, cách đo ở D09. |
| Module còi 3 chân | I/O | GPIO15 | Output | `PIN_ALERT_BUZZER` | Chân strapping (MTDO). Nếu module kích mức cao thì thêm điện trở 10 kΩ kéo xuống GND, khi đó ROM không in log lúc boot (vô hại). Mức kích: `BUZZER_ACTIVE_LEVEL`. |
| Module còi 3 chân | GND | GND | | | |
| LED trạng thái | Anode, qua 330 Ω | GPIO2 | Output | `PIN_ALERT_LED` | Cathode nối GND. Điện trở giữ GPIO2 ở mức thấp khi boot, nên vẫn vào được chế độ nạp. |
| USB-TTL / PC | RX / TX | U0TXD (GPIO1) / U0RXD (GPIO3) | UART0, 115200 8N1 | `UART_BAUD_RATE` | Dùng để nạp code, xem log và nhận `$ALRT` (D04). |
| Jumper nạp | | GPIO0 | Strapping | | Nối GND khi nạp, để hở khi chạy. Lúc chạy, GPIO0 làm XCLK cho camera. |

**Chân camera.** Cố định trên board AI-Thinker, không được dùng cho việc khác. Giá trị theo cấu hình `CAMERA_MODEL_AI_THINKER` trong ví dụ của `esp32-camera`:

| Tín hiệu | GPIO | Macro | Tín hiệu | GPIO | Macro |
|---|---|---|---|---|---|
| PWDN | 32 | `CAM_PIN_PWDN` | D7 (Y9) | 35 | `CAM_PIN_D7` |
| RESET | −1 (không nối) | `CAM_PIN_RESET` | D6 (Y8) | 34 | `CAM_PIN_D6` |
| XCLK | 0 | `CAM_PIN_XCLK` | D5 (Y7) | 39 | `CAM_PIN_D5` |
| SIOD (SDA) | 26 | `CAM_PIN_SIOD` | D4 (Y6) | 36 | `CAM_PIN_D4` |
| SIOC (SCL) | 27 | `CAM_PIN_SIOC` | D3 (Y5) | 21 | `CAM_PIN_D3` |
| VSYNC | 25 | `CAM_PIN_VSYNC` | D2 (Y4) | 19 | `CAM_PIN_D2` |
| HREF | 23 | `CAM_PIN_HREF` | D1 (Y3) | 18 | `CAM_PIN_D1` |
| PCLK | 22 | `CAM_PIN_PCLK` | D0 (Y2) | 5 | `CAM_PIN_D0` |

**Không dùng:** GPIO4 (LED flash công suất lớn) và GPIO12 (strapping điện áp Flash, nếu ở mức cao lúc boot thì không boot được).

---

## 4. Hằng số

Tất cả nằm trong `main/app_config.h`, trừ bảng 4.2 nằm trong `main/secrets.h`. Mã nguồn không được có số trần (magic number): mọi số phải lấy qua các macro này. Cột "Nguồn" ghi chỗ quyết định giá trị: **BC** = báo cáo, **Dxx** = decisions.

### 4.1. `app_config.h`

**Chân**

| Macro | Giá trị | Nguồn |
|---|---|---|
| `PIN_HC_TRIG` | `14U` | BC |
| `PIN_HC_ECHO` | `13U` | BC |
| `PIN_ALERT_BUZZER` | `15U` | BC, D09 |
| `PIN_ALERT_LED` | `2U` | BC |
| `CAM_PIN_*` | xem mục 3 | AI-Thinker |
| `BUZZER_ACTIVE_LEVEL` | `1U` hoặc `0U`, theo kết quả đo module | D09 |

**Đo và lọc**

| Macro | Giá trị | Đơn vị | Nguồn | Ý nghĩa |
|---|---|---|---|---|
| `SCAN_PERIOD_MS` | `50U` | ms | BC, D06, D10 | Chu kỳ quét. Đổi thành `60U` nếu có khoảng cách bóng ma. |
| `TRIG_PULSE_US` | `10U` | µs | BC | Độ rộng xung Trig |
| `ECHO_TIMEOUT_US` | `25000U` | µs | BC, D10 | Timeout cho từng bước chờ Echo |
| `DIST_MIN_CM` | `2U` | cm | BC | Cận dưới của mẫu hợp lệ |
| `DIST_MAX_CM` | `400U` | cm | BC | Cận trên của mẫu hợp lệ |
| `DIST_FAULT_CM` | `0U` | cm | D16 | Giá trị `DIST` trong khung báo lỗi cảm biến |
| `FILTER_ENABLED` | `1` (B4) / `0` (B3) | cờ | D12 | |
| `FILTER_WIN_SIZE` | `5U` | mẫu | BC | |
| `CONFIRM_CYCLES` | `3U` (B4) / `1U` (B3) | chu kỳ | BC, D03, D12 | K |
| `HYST_CM` | `10U` (B4) / `0U` (B3) | cm | D03, D12 | Độ trễ |
| `DIST_DANGER_CM` | `80U` | cm | BC | Vào mức 2 khi d < 80, thoát khi d ≥ 90 |
| `DIST_WARN_CM` | `150U` | cm | BC | Vào mức 1 khi d ≤ 150, thoát khi d > 160 |
| `SENSOR_FAULT_LIMIT` | `10U` | mẫu | D16 | Vào lỗi khi số mẫu hỏng liên tiếp **> 10** |
| `SENSOR_RECOVER_CYCLES` | `5U` | mẫu | D16 | Thoát lỗi khi có 5 mẫu hợp lệ liên tiếp |

**Thời gian và đầu ra**

| Macro | Giá trị | Đơn vị | Nguồn | Ý nghĩa |
|---|---|---|---|---|
| `COOLDOWN_MS` | `2000U` | ms | BC, D02 | Thời gian khóa chụp |
| `REPEAT_MS` | `1000U` | ms | D01 | Chu kỳ nhắc lại khung |
| `LED_HEARTBEAT_ON_MS` | `100U` | ms | D17 | Mức 0: thời gian LED sáng |
| `LED_HEARTBEAT_PERIOD_MS` | `1000U` | ms | D17 | Mức 0: chu kỳ "nhịp tim" |
| `LED_FAULT_HALF_MS` | `100U` | ms | D17 | Lỗi cảm biến: nửa chu kỳ nháy |
| `BUZZER_WARN_HALF_MS` | `250U` | ms | D17 | Mức 1: nửa chu kỳ còi (2 Hz) |
| `BUZZER_DANGER_HALF_MS` | `100U` | ms | D17 | Mức 2: nửa chu kỳ còi (5 Hz) |

**Truyền thông và camera**

| Macro | Giá trị | Nguồn | Ý nghĩa |
|---|---|---|---|
| `UART_BAUD_RATE` | `115200U` | BC | |
| `ALRT_MAX_LEN` | `64U` | D05 | Độ dài tối đa của khung, tính cả `\r\n` |
| `MEASURE_LOG_ENABLED` | `0` (demo) / `1` (đo) | D04 | In các dòng `#M`, `#H`, `#P` (mục 5.3) |
| `APP_LOG_LEVEL` | `ESP_LOG_INFO` (phát triển) / `ESP_LOG_WARN` (đo, demo) | D04 | Đối số của `esp_log_level_set("*", ...)` |
| `WIFI_RETRY_MIN_MS` | `1000U` | P6 | Thời gian chờ nối lại Wi-Fi ban đầu, nhân đôi sau mỗi lần thất bại |
| `WIFI_RETRY_MAX_MS` | `30000U` | P6 | Thời gian chờ nối lại tối đa |
| `TEST_HOOK_HANG_COMM` | `0` | P6 | **Chỉ để thử TWDT.** Bằng `1` thì `task_comm_network` cố ý treo sau 10 s. Không bao giờ bật trong bản demo. |
| `HTTP_TIMEOUT_MS` | `1000U` | BC 3.1.6 | |
| `CAM_FRAME_SIZE` | `FRAMESIZE_VGA` | D19 | |
| `CAM_JPEG_QUALITY` | `12U` | BC, D19 | |
| `CAM_FB_COUNT` | `1U` | D07 | |

**Task và hàng đợi**

| Macro | Giá trị | Nguồn | Ý nghĩa |
|---|---|---|---|
| `TASK_SENSOR_STACK` | `4096U` | BC | byte |
| `TASK_COMM_STACK` | `8192U` | BC | byte |
| `TASK_SENSOR_PRIO` | `10U` | mục 5.4 | Cao hơn `task_comm_network`, thấp hơn các task hệ thống của ESP-IDF |
| `TASK_COMM_PRIO` | `5U` | mục 5.4 | |
| `TASK_SENSOR_CORE` | `1` | BC | |
| `TASK_COMM_CORE` | `0` | BC | |
| `ALERT_QUEUE_LEN` | `8U` | mục 5.4 | |

Các giá trị phụ thuộc `FILTER_ENABLED` được viết bằng `#if`. `FILTER_ENABLED` và `MEASURE_LOG_ENABLED` bọc trong `#ifndef`, để đổi được từ ngoài mà không phải sửa mã. Ví dụ: `idf.py -B build_b3 -DFILTER_ENABLED=0 build`, hoặc `-DFILTER_ENABLED=0` khi biên dịch test trên PC.

```c
#ifndef FILTER_ENABLED
#define FILTER_ENABLED   (1)
#endif

#if (FILTER_ENABLED == 1)
#define CONFIRM_CYCLES   (3U)
#define HYST_CM          (10U)
#else
#define CONFIRM_CYCLES   (1U)
#define HYST_CM          (0U)
#endif
```

### 4.2. `secrets.h`

Không commit `secrets.h`. Repo chỉ chứa `secrets.example.h` (D08).

| Macro | Ví dụ trong `secrets.example.h` |
|---|---|
| `WIFI_SSID` | `"your-ssid"` |
| `WIFI_PASSWORD` | `"your-password"` |
| `SERVER_IP` | `"192.168.1.10"` |
| `SERVER_PORT` | `5000U` |

`main.c` chèn `secrets.h` bằng `#include`. Nếu chưa có tệp này, bước build báo lỗi rõ ràng: "Chép `secrets.example.h` thành `secrets.h` và điền giá trị."

---

## 5. Module phần mềm

Cây thư mục của repo. Cách chia giai đoạn làm việc ở `docs/overview.md`.

```
HTNvTKGTN/
├── .gitignore                  # build/, sdkconfig, secrets.h, venv, ảnh chụp
├── docs/                       # tài liệu, phases/, figures/ (hình cho báo cáo)
├── firmware_esp32_cam/         # project ESP-IDF
│   ├── CMakeLists.txt
│   ├── sdkconfig.defaults
│   └── main/
│       ├── CMakeLists.txt
│       ├── idf_component.yml   # phụ thuộc espressif/esp32-camera
│       ├── app_config.h
│       ├── secrets.example.h
│       ├── secrets.h           # không commit
│       ├── sensor_drv.h / .c
│       ├── camera_drv.h / .c
│       ├── filter.h / .c       # thuần C, không ESP-IDF
│       ├── fsm.h / .c          # thuần C, không ESP-IDF
│       ├── alrt_frame.h / .c   # thuần C: dựng khung $ALRT (thuộc module comm_uart)
│       ├── comm_uart.h / .c
│       ├── comm_http.h / .c
│       └── main.c
├── tests/
│   ├── host/                   # kiểm thử C trên PC (gcc + CMake + ctest)
│   └── vectors/                # bộ khung mẫu dùng chung cho test C và pytest
├── tools/                      # chạy trên PC: capture_serial.py, alrt.py, serial_logger.py,
│   │                           # http_server.py, psram_check.py, metrics.py
│   └── tests/                  # pytest
└── data/                       # log và số liệu đo (P1, P6, P8)
```

Trong các lệnh kiểm tra ở mục 2 và mục 6, đường dẫn `main/` được tính từ `firmware_esp32_cam/`.

`filter.c`, `fsm.c` và `alrt_frame.c` **không** gọi bất kỳ API ESP-IDF nào (không GPIO, không log, không timer), để biên dịch được bằng gcc trên PC cho các kiểm thử ở FR211, FR212 và FR221. Module `comm_uart` gồm hai tệp: `alrt_frame.c` (dựng khung, thuần C) và `comm_uart.c` (driver UART và stdout).

### 5.1. Giao diện hàm

Quy ước kiểu trả về:
- Hàm nào có thể thất bại thì trả `esp_err_t`.
- Hàm tính toán thuần thì trả `bool` hoặc `void`.
- Mọi tham số con trỏ đều được kiểm tra khác `NULL`. Nếu `NULL` thì trả `ESP_ERR_INVALID_ARG` (với hàm trả `bool` thì trả `false`).

| Module | Hàm | Trả về | Nhiệm vụ |
|---|---|---|---|
| `sensor_drv` | `esp_err_t sensor_init(void)` | `ESP_OK` / lỗi của `gpio_config()` | GPIO14 làm output (mức thấp), GPIO13 làm input |
| | `esp_err_t sensor_read_cm(uint16_t *out_cm)` | `ESP_OK`: `*out_cm` hợp lệ. `ESP_ERR_TIMEOUT`: quá `ECHO_TIMEOUT_US` ở một trong hai bước chờ. `ESP_ERR_INVALID_RESPONSE`: ngoài [2, 400]. | Phát xung Trig, đo Echo |
| `camera_drv` | `esp_err_t camera_init(void)` | `ESP_OK` / lỗi của `esp_camera_init()` | Cấu hình theo FR122. Thất bại thì đánh dấu camera không dùng được. |
| | `bool camera_is_available(void)` | | `false` khi đang ở chế độ dự phòng |
| | `esp_err_t camera_capture(camera_fb_t **fb)` | `ESP_OK`, `ESP_ERR_INVALID_STATE` (camera không dùng được), `ESP_FAIL` (`esp_camera_fb_get()` trả `NULL`) | Lấy khung rồi trả ngay, sau đó lấy khung thứ hai và ghi vào `*fb` (D07) |
| | `void camera_release(camera_fb_t *fb)` | | `esp_camera_fb_return(fb)`. Bỏ qua nếu `fb == NULL`. |
| `filter` | `void filter_reset(void)` | | Xóa bộ đệm vòng `static uint16_t s_ring_buf[FILTER_WIN_SIZE]` và bộ đếm mẫu |
| | `bool filter_update(uint16_t raw_cm, uint16_t *out_cm)` | `true` khi đã đủ `FILTER_WIN_SIZE` mẫu kể từ lần reset gần nhất. Ở B3 luôn `true`. | Ghi `d_filt` vào `*out_cm`. Ở B3 ghi lại `raw_cm`. |
| `fsm` | `void fsm_init(void)` | | IDLE, mức 0, xóa mọi bộ đếm, bật cờ "lần tính mức đầu tiên" |
| | `bool fsm_step(const fsm_input_t *in, event_t *ev, fsm_output_t *out)` | `true` khi `*ev` chứa sự kiện cần gửi | Một chu kỳ theo `fsm.md` mục 6 |
| `comm_uart` | `esp_err_t comm_uart_init(void)` | | Cài driver UART0 115200 8N1, chuyển console sang dùng driver, đặt mức log (D04) |
| | `size_t alrt_format(const event_t *ev, bool cam_ok, char *buf, size_t buf_len)` (trong `alrt_frame.c`) | Số byte đã ghi, không tính `'\0'`. Trả 0 nếu lỗi (con trỏ `NULL`, bộ đệm không đủ chỗ, khung > `ALRT_MAX_LEN`). | Dựng khung theo `uart-protocol.md`, kết thúc bằng `\n` (D04), bằng `snprintf()`. Thuần C. |
| | `esp_err_t comm_uart_send_alert(const event_t *ev, bool cam_ok)` | `ESP_ERR_INVALID_SIZE` nếu `alrt_format()` trả 0 | Gọi `alrt_format()` vào bộ đệm tĩnh, ghi ra stdout. `CAM = cam_ok ? 1 : 0`. |
| | `void comm_uart_send_measure(const fsm_input_t *in, const fsm_output_t *out, uint32_t exec_us)` | | Dòng `#M`. Chỉ in khi `MEASURE_LOG_ENABLED == 1`. Định dạng ở mục 5.3. |
| | `void comm_uart_send_http_stat(uint32_t ts_ms, uint32_t http_ms, uint32_t len, int32_t status)` | | Dòng `#H` (mục 5.3) |
| | `void comm_uart_send_mem_stat(uint32_t ts_ms)` | | Dòng `#P` (mục 5.3) |
| `comm_http` | `esp_err_t comm_wifi_init(void)` | | Kết nối bằng `WIFI_SSID`/`WIFI_PASSWORD`. Đăng ký handler tự kết nối lại khi mất mạng. Không chờ kết nối xong mới trả về. |
| | `esp_err_t comm_http_post_image(const camera_fb_t *fb, const event_t *ev)` | `ESP_OK` khi server trả 2xx | `POST /upload` tới `SERVER_IP:SERVER_PORT` (D11). Không trả frame buffer trong hàm này. |

### 5.2. Kiểu dữ liệu chung (`fsm.h`)

```c
typedef struct {
    uint32_t ts_ms;      /* TS của khung, X-Ts (D13) */
    uint16_t dist_cm;    /* d đã lọc; DIST_FAULT_CM (0) khi lỗi cảm biến (D16) */
    uint8_t  level;      /* 0, 1, 2 */
    bool     capture;    /* true: task_comm_network phải chụp và gửi ảnh */
} event_t;

typedef struct {
    bool     sample_valid;  /* sensor_read_cm() == ESP_OK */
    bool     filter_ready;  /* kết quả của filter_update() */
    uint16_t raw_cm;        /* chỉ dùng để in #M; 0 khi mẫu hỏng */
    uint16_t dist_cm;       /* d đã lọc mới nhất */
    uint32_t now_ms;        /* esp_timer_get_time() / 1000 */
} fsm_input_t;

typedef struct {
    bool        led_on;
    bool        buzzer_on;     /* task ghi GPIO15 theo BUZZER_ACTIVE_LEVEL */
    bool        reset_filter;  /* task gọi filter_reset() */
    bool        sensor_fault;
    uint8_t     level;
    fsm_state_t state;
} fsm_output_t;
```

### 5.3. Dòng số liệu `#M`, `#H`, `#P`

Các dòng này chỉ có khi `MEASURE_LOG_ENABLED == 1`. Chúng dùng để đo ở P6 và P8. Chúng không có checksum, parser `$ALRT` bỏ qua chúng.

Lý do có các dòng này: lúc đo, log ESP-IDF đặt ở mức WARN (D04), nên mọi số liệu cần lấy phải đi qua `printf`, không qua `ESP_LOGI`.

```
#M,TS=<ts>,RAW=<cm hoặc 0>,FILT=<cm>,LVL=<0|1|2>,ST=<0..3>,F=<0|1>,US=<µs>
#H,TS=<ts>,MS=<ms>,LEN=<byte>,HTTP=<mã trạng thái hoặc -1>
#P,TS=<ts>,PSRAM=<byte>,HEAP=<byte>
```

| Dòng | Khi nào in | Trường |
|---|---|---|
| `#M` | Mỗi chu kỳ đo | `RAW=0` khi mẫu hỏng. `ST` là giá trị của `fsm_state_t` (0 IDLE, 1 WARN, 2 ALERT, 3 COOLDOWN). `F=1` khi đang lỗi cảm biến. `US` là thời gian chạy `filter_update()` và `fsm_step()` (NFR1). |
| `#H` | Sau mỗi lần `esp_http_client_perform()` | `TS` bằng `TS` của sự kiện. `MS` là thời gian của `esp_http_client_perform()` (FR222). `HTTP=-1` khi lỗi mạng hoặc timeout. |
| `#P` | Sau mỗi lần `camera_release()` | `PSRAM` = `heap_caps_get_free_size(MALLOC_CAP_SPIRAM)`, `HEAP` = `heap_caps_get_free_size(MALLOC_CAP_INTERNAL)` (NFR3) |

Mỗi dòng dài khoảng 50 byte. 20 dòng mỗi giây chiếm khoảng 9 % băng thông UART 115200, chấp nhận được.

### 5.4. `app_main()` (`main.c`)

1. **Dòng đầu tiên:** đặt GPIO15 làm output ở mức tắt còi (`BUZZER_ACTIVE_LEVEL == 1U ? 0 : 1`) (D09).
2. `comm_uart_init()`.
3. Cấu hình GPIO2 (LED). `sensor_init()`, `filter_reset()`, `fsm_init()`.
4. `camera_init()`: thất bại thì `ESP_LOGE` và chạy tiếp ở chế độ dự phòng.
5. `comm_wifi_init()`: thất bại thì `ESP_LOGE`, cảnh báo tại chỗ vẫn chạy.
6. Tạo `xAlertQueue` (`ALERT_QUEUE_LEN` phần tử `event_t`). Tạo hai task bằng `xTaskCreatePinnedToCore()`.

Bước 1–3 hoặc bước 6 thất bại là lỗi không cứu được: ghi `ESP_LOGE` rồi `esp_restart()`.

### 5.5. Hai task FreeRTOS và hàng đợi

| | `task_sensor_fsm` | `task_comm_network` |
|---|---|---|
| Lõi | Core 1 | Core 0, chạy chung lõi với Wi-Fi/TCP-IP |
| Ưu tiên | 10 | 5 |
| Stack | 4096 B | 8192 B |
| Nhịp | `vTaskDelayUntil()` với `pdMS_TO_TICKS(SCAN_PERIOD_MS)` (D06) | Chặn ở `xQueueReceive(xAlertQueue, &ev, portMAX_DELAY)` |
| TWDT | `esp_task_wdt_add(NULL)` lúc bắt đầu, `esp_task_wdt_reset()` mỗi vòng | Như bên trái. Dùng `xQueueReceive` với timeout 1000 ms thay vì `portMAX_DELAY`, để vòng lặp vẫn reset được TWDT khi không có sự kiện. |

**Vòng lặp của `task_sensor_fsm`:**
1. `valid = (sensor_read_cm(&raw) == ESP_OK)`
2. Nếu `valid` thì `ready = filter_update(raw, &d)`.
3. Điền `fsm_input_t`, gọi `fsm_step()`.
4. Nếu `out.reset_filter` thì `filter_reset()`.
5. Ghi GPIO2 và GPIO15 theo `out`.
6. Nếu có sự kiện thì `xQueueSend(xAlertQueue, &ev, 0)`.
7. `comm_uart_send_measure()`.

**Vòng lặp của `task_comm_network`:**
1. Nhận `event_t`.
2. Nếu `ev.capture` và `camera_is_available()`: `camera_capture(&fb)`.
   - Thành công: `comm_uart_send_alert(&ev, true)`, `comm_http_post_image(fb, &ev)`, rồi **luôn** gọi `camera_release(fb)`.
   - Thất bại: `comm_uart_send_alert(&ev, false)`.
3. Ngược lại: `comm_uart_send_alert(&ev, false)`.

**Hàng đợi `xAlertQueue`:** 8 phần tử `event_t`. Bên gửi không chờ (timeout = 0) để vòng đo không bị trễ vì mạng. Nếu hàng đợi đầy, bỏ sự kiện mới, tăng bộ đếm `s_queue_drop`, ghi `ESP_LOGW` (tối đa 1 lần/s).

**Vì sao chọn các con số này:**
- Một lần chụp và gửi mất tối đa khoảng 1.1 s (timeout HTTP). Trong 1.1 s, FSM sinh nhiều nhất khoảng 3 sự kiện (đổi mức, nhắc lại). 8 phần tử là đủ dư.
- Ưu tiên 10 và 5 đều thấp hơn các task hệ thống của ESP-IDF (Wi-Fi, esp_timer, khoảng 22–23), nên không chặn được Wi-Fi.
- Task đo được ưu tiên cao hơn task mạng, để còi không bao giờ bị trễ vì mạng.

**Vì sao chia hai task:** gửi HTTP có thể mất tới 1000 ms. Nếu làm trong vòng đo thì sẽ trễ mất 20 chu kỳ đo, và còi không đổi nhịp kịp. Tách sang Core 0 thì vòng đo luôn chạy đúng 50 ms.

---

## 6. Quy tắc MISRA-C và Ganssle

Lấy từ mục 3.1.5, 3.1.6 và Bảng 3.10 của báo cáo. Dùng làm checklist tự rà soát trước khi gộp nhánh `feat/*` vào `main` (D15).

| Mã | Quy tắc | Cách kiểm tra |
|---|---|---|
| M1 | Chỉ dùng kiểu có độ rộng cố định (`uint8_t`, `uint16_t`, `int32_t`, `bool`...) từ `<stdint.h>` và `<stdbool.h>`. Không dùng `int`, `long`, `short`, `char` cho số. | `grep -nwE "(unsigned\s+)?(int\|long\|short)" main/*.c main/*.h`: chỉ được phép xuất hiện ở chỗ API của ESP-IDF bắt buộc, và chỗ đó có chú thích. |
| M2 | Kiểm tra giá trị trả về của mọi hàm trả `esp_err_t`, và mọi con trỏ trước khi dùng (`if (fb == NULL)`). | Rà soát mỗi lời gọi trả `esp_err_t`: kết quả được gán rồi kiểm tra, hoặc nằm trong `ESP_ERROR_CHECK` (chỉ dùng ở `app_main` cho lỗi không cứu được). `cppcheck --addon=misra main/` không báo giá trị trả về bị bỏ qua. |
| M3 | Không dùng đệ quy. | Rà soát, hoặc `cppcheck --addon=misra` (MISRA rule 17.2). |
| M4 | Không cấp phát động trong vòng lặp task. | Xem NFR7. |
| M5 | Mọi `switch` có nhánh `default` xử lý trạng thái lạ. Ví dụ ở `fsm`: ghi lỗi, về IDLE. | Trong từng tệp, số lần `switch` bằng số lần `default:`. |
| M6 | Mọi vòng chờ phần cứng có giới hạn thời gian. | Rà soát mọi `while` trong `sensor_drv.c`: điều kiện có so sánh với `ECHO_TIMEOUT_US`. |
| M7 | Mỗi module tách `.h` (giao diện) và `.c` (cài đặt). Biến và hàm nội bộ là `static`. | Mỗi tệp `.c` trong `main/` (trừ `main.c`) có đúng một tệp `.h` cùng tên. `nm` không thấy ký hiệu toàn cục nào ngoài các hàm ở mục 5.1. |
| M8 | Mỗi tệp và mỗi hàm có khối chú thích: mục đích, tham số vào/ra, giá trị trả về, ràng buộc. | Mỗi hàm ở mục 5.1 có chú thích `@brief`, `@param`, `@return`. |
| M9 | Không có số trần. Mọi hằng số nằm trong `app_config.h` hoặc `secrets.h`. | Rà soát các số khác 0 và 1 trong `main/*.c`. Mỗi số phải có lý do được chú thích. |
| M10 | Biên dịch sạch với `-Wall -Wextra`. | Xem NFR4. |
| M11 | Không commit `secrets.h`. | Xem NFR8. |
| M12 | `filter.c`, `fsm.c` và `alrt_frame.c` không phụ thuộc ESP-IDF. | `gcc -std=c11 -Wall -Wextra -c main/filter.c main/fsm.c main/alrt_frame.c -Imain` biên dịch được trên PC. |

---

## 7. Các câu hỏi đã chốt

Bản trước của tài liệu này có các câu hỏi S1–S14. Tất cả đã được chốt như sau:

| Câu hỏi cũ | Đã chốt ở |
|---|---|
| S1: kiểu trả về của các hàm | Mục 5.1 |
| S2: định nghĩa `event_t` | Mục 5.2 |
| S3: độ dài hàng đợi và xử lý khi đầy | Mục 5.5: 8 phần tử, đầy thì bỏ sự kiện mới và ghi log |
| S4: mức ưu tiên của hai task | Mục 5.5: 10 và 5 |
| S5: QVGA hay VGA | D19: VGA, có lối lùi về QVGA |
| S6: kích thước ảnh | D19: ≤ 35 KB |
| S7: sai số đo khoảng cách | D19: max(2 cm, 2 %) |
| S8: dòng `#M` | Mục 5.3 |
| S9: tên macro mới | Mục 4 |
| S10: HTTP lỗi thì gửi lại không | D19: không gửi lại |
| S11: LED ở chế độ dự phòng | FR "Khởi động": không có mẫu LED riêng |
| S12: cách đo độ trễ | D19: p95 của `esp_http_client_perform()` |
| S13: dung lượng bộ lọc và ngưỡng rò rỉ | NFR2 (< 50 B), NFR3 (≤ 1 KB) |
| S14: chữ ký `fsm_step()` và kịch bản NFR5 | Mục 5.1–5.2, D19 |

**Còn mở:** không còn câu hỏi nào. Việc còn lại là **đo module còi** để chọn `BUZZER_ACTIVE_LEVEL` và cách nối (D09). Đây là việc đo phần cứng, không phải câu hỏi thiết kế.
