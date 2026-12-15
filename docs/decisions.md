# Các quyết định sửa và làm rõ báo cáo

Tài liệu này ghi lại các quyết định đã chốt để sửa `docs/report.pdf` (bản ở commit `82cc9a0`).

- Số mục, số bảng và số hình ghi trong cột "Mục cần sửa" là **số hiện tại trong báo cáo**. Số mới (nếu đổi) ghi trong ngoặc, xem D14.
- Bối cảnh: đồ án làm **một mình**, trên **Ubuntu**, dùng **ESP-IDF v5.5.1**.

## Tổng hợp hằng số trong `app_config.h`

| Hằng số | Giá trị | Quyết định |
|---|---|---|
| `SCAN_PERIOD_MS` | `50U` (đổi thành `60U` nếu có khoảng cách bóng ma) | D06, D10 |
| `ECHO_TIMEOUT_US` | `25000U` | D10 |
| `FILTER_ENABLED` | `1` (B4) / `0` (B3) | D12 |
| `FILTER_WIN_SIZE` | `5U` | D12 |
| `CONFIRM_CYCLES` | `3U` (bằng 1 khi `FILTER_ENABLED == 0`) | D03, D12 |
| `DIST_DANGER_CM` | `80U` | D03 |
| `DIST_WARN_CM` | `150U` | D03 |
| `HYST_CM` | `10U` (bằng 0 khi `FILTER_ENABLED == 0`) | D03, D12 |
| `COOLDOWN_MS` | `2000U` | D02 |
| `REPEAT_MS` | `1000U` | D01 |
| `SENSOR_FAULT_LIMIT` | `10U` | D16 |
| `SENSOR_RECOVER_CYCLES` | `5U` | D16 |
| `CAM_FRAME_SIZE` | `FRAMESIZE_VGA` | D19 |
| `UART_BAUD_RATE` | `115200U` | D04 |
| `ALRT_MAX_LEN` | `64U` | D05 |
| `PIN_ALERT_BUZZER` | `15U` | D09 |
| `BUZZER_ACTIVE_LEVEL` | `1U` hoặc `0U`, theo module thực tế | D09 |

SSID, mật khẩu Wi-Fi, IP và cổng server **không** nằm trong `app_config.h` mà nằm trong `main/secrets.h` (D08).

---

## D01. Tần suất gửi bản tin UART

**Vấn đề.** Báo cáo (3.1.6) viết `task_sensor_fsm` đẩy `event_t` vào `xAlertQueue` "khi xuất hiện cảnh báo Mức 2 hoặc Mức 3". Câu này không nói rõ là gửi một lần hay gửi ở mọi chu kỳ. Nếu gửi ở mọi chu kỳ thì có 20 bản tin/s: hàng đợi bị ngập và log trên PC bị nhiễu.

**Quyết định.**
- Gửi một bản tin `$ALRT` mỗi khi **mức** cảnh báo đổi (0 → 1, 1 → 2, 2 → 1, 1 → 0...). Lần về mức 0 cũng được gửi.
- Khi mức khác 0 và không đổi, gửi một bản tin nhắc lại mỗi `REPEAT_MS = 1000` ms.
- Khi mức bằng 0 thì không nhắc lại.
- Áp dụng chung cho LVL = 1 và LVL = 2. `CAM = 1` chỉ xuất hiện ở bản tin đi kèm một ảnh đã chụp (D07). Mọi bản tin nhắc lại có `CAM = 0`.

**Lý do.** Với cách này, số bản tin tỉ lệ với số sự kiện chứ không tỉ lệ với tần số quét. PC vẫn biết hệ thống còn sống và vẫn đang cảnh báo (bản tin nhắc lại đóng vai trò heartbeat). Nhờ đó thống kê "tần suất cảnh báo" ở 2.2.2 đếm đúng số lần đổi mức.

**Mục cần sửa.**
- 2.1.3 FR31 Mức 2: "gửi bản tin cảnh báo mức 1 qua UART" → gửi khi vào mức và nhắc lại mỗi 1 s.
- 2.1.3 FR31 Mức 3: tương tự, bản tin đầu có `CAM=1`.
- 3.1.6 (→ 3.11), đoạn "Phân bổ đa nhiệm FreeRTOS": mô tả quy tắc đẩy sự kiện vào `xAlertQueue`.
- 3.1.6 (→ 3.11), khối mã `app_config.h`: thêm `REPEAT_MS`.

---

## D02. FSM 4 trạng thái, tách khỏi mức cảnh báo

**Vấn đề.** Báo cáo dùng FSM 3 trạng thái (IDLE/ALERT/COOLDOWN) nhưng lại có 3 mức cảnh báo, nên mức "chú ý" (0.8 m ≤ d ≤ 1.5 m) không có trạng thái riêng. COOLDOWN là thời gian khóa chụp, không phải một mức. Vì vậy hai câu hỏi chưa có lời giải: đang COOLDOWN thì gửi LVL mấy, và hết COOLDOWN thì đi đâu.

**Quyết định.**
- Có hai lớp riêng:
  1. **Mức cảnh báo** `level ∈ {0, 1, 2}`: tính từ khoảng cách đã lọc, có trễ và K (D03). LVL trong bản tin, nhịp còi và nhịp LED **luôn lấy theo mức**, kể cả khi đang ở COOLDOWN.
  2. **FSM** 4 trạng thái `STATE_IDLE`, `STATE_WARN`, `STATE_ALERT`, `STATE_COOLDOWN`: chỉ dùng để quyết định khi nào chụp ảnh.
- Các bước chuyển trạng thái:
  - IDLE ↔ WARN: theo `level` (0 ↔ 1).
  - IDLE/WARN → ALERT: khi `level` trở thành 2. Vào ALERT thì gửi yêu cầu chụp và gửi ảnh.
  - ALERT → COOLDOWN: ngay sau khi đã đẩy yêu cầu chụp vào hàng đợi. Bước này không cần K.
  - COOLDOWN → ALERT/WARN/IDLE: khi đã hết `COOLDOWN_MS = 2000` ms, phân loại ngay theo khoảng cách đã lọc d, không cần K:
    - d < 90 cm: vào ALERT, tức **chụp lại**;
    - 90 ≤ d ≤ 160 cm: vào WARN;
    - d > 160 cm: vào IDLE.

    Mức được đặt lại theo kết quả phân loại này (2/1/0) để trạng thái và mức luôn khớp nhau.
- *(Sửa ngày 2026-12-15. Bản trước có quy tắc "chỉ chụp lại khi mức đã rời 2". Quy tắc đó bị thay bằng quy tắc trên.)* Một vật đứng yên ở dưới 90 cm sẽ được chụp khoảng mỗi `COOLDOWN_MS` một ảnh.

**Lý do.**
- Tách mức khỏi FSM thì nhịp còi, LED và LVL luôn khớp với khoảng cách thực tế.
- Chụp lại định kỳ khi vật vẫn đang ở vùng nguy hiểm thì phía giám sát có ảnh mới theo diễn biến. Ví dụ: người còn đứng đó hay đã đi, đang làm gì. COOLDOWN giới hạn tần suất chụp ở mức khoảng 1 ảnh/2 s (khoảng 15 KB/s trong mạng LAN), PSRAM không bị nghẽn vì mỗi lúc chỉ có một ảnh.
- `STATE_WARN` có thì hình FSM khớp với 3 mức cảnh báo ở 2.1.3.

**Mục cần sửa.**
- 2.1.2 FR212: "3 trạng thái IDLE → ALERT → COOLDOWN" → 4 trạng thái, kèm quy tắc chụp lại.
- 2.3.2 bước 3: điều kiện vào ALERT, bước ALERT → COOLDOWN và trạng thái sau COOLDOWN.
- 3.1.3 mục 2 "Khâu điều phối trạng thái": thêm `STATE_WARN` và tách mức khỏi FSM.
- Hình 3.1: vẽ lại với 4 trạng thái.
- 3.8.1 TR6.
- 3.1.6 (→ 3.11), Bảng 3.3a (→ Bảng 3.10), hàng `fsm`: "Điều phối 3 trạng thái" → 4 trạng thái.
- 3.1.6 (→ 3.11), khối mã `app_config.h`: thêm `STATE_WARN` vào `fsm_state_t`.

---

## D03. Ngưỡng có trễ và xác nhận K chu kỳ

**Vấn đề.** Báo cáo chỉ có ngưỡng đơn (80 cm, 150 cm). Khi vật đứng ngay tại ngưỡng, nhiễu ±1–2 cm làm mức nhảy qua lại, còi đổi nhịp liên tục và bản tin bị gửi lặp. Ở 2.3.2, tên ngưỡng cũng không thống nhất: "dalert (ví dụ dthreshold = 80 cm)".

**Quyết định.** Trễ `HYST_CM = 10` cm:

| Chuyển mức | Điều kiện trên d đã lọc |
|---|---|
| vào mức 2 (nguy hiểm) | d < 80 cm |
| rời mức 2 (về mức 1) | d ≥ 90 cm |
| vào mức 1 (chú ý) | d ≤ 150 cm |
| rời mức 1 (về mức 0) | d > 160 cm |

Mọi **thay đổi mức theo khoảng cách** đều cần điều kiện đúng đủ `K = 3` chu kỳ liên tiếp. Các bước chuyển FSM do sự kiện hoặc do hết thời gian (ALERT → COOLDOWN, COOLDOWN → ...) không cần K. Trong báo cáo, thống nhất dùng hai tên `DIST_DANGER_CM` và `DIST_WARN_CM`.

**Lý do.** Trễ 10 cm lớn hơn nhiều so với nhiễu còn lại sau bộ lọc N = 5, nhưng vẫn nhỏ so với khoảng cách giữa hai ngưỡng (70 cm). Với chu kỳ 50 ms, K = 3 chỉ thêm 150 ms trễ phản hồi.

**Mục cần sửa.**
- 2.1.3 FR31: ghi ngưỡng vào và ngưỡng thoát cho từng mức.
- 2.3.2 bước 3: sửa tên ngưỡng và thêm điều kiện thoát.
- 3.1.3: K = 3 áp dụng cho cả chiều vào lẫn chiều ra.
- 3.6.2 (nhịp 2 Hz/5 Hz) và 3.8.1 TR5: thêm ngưỡng thoát.
- 3.8.1 TR6.
- 3.1.6 (→ 3.11), đoạn `task_sensor_fsm`: điều kiện LVL.
- 3.1.6 (→ 3.11), khối mã `app_config.h`: thêm `HYST_CM`.

---

## D04. Dùng chung UART0 cho log và bản tin

**Vấn đề.** UART0 (GPIO1/GPIO3) vừa là cổng nạp code, vừa là console log của ESP-IDF, vừa là kênh gửi `$ALRT`. Báo cáo chưa nói cách tách ba loại dữ liệu này. Nếu hai luồng ghi bằng hai cách khác nhau (`uart_write_bytes` và `printf`) thì các dòng có thể chen vào nhau.

**Quyết định.**
- Giữ chung UART0, 115200 bps, 8N1.
- Log ESP-IDF đặt mức **INFO** khi phát triển và **WARN** khi đo hoặc demo (`esp_log_level_set("*", ESP_LOG_WARN)`).
- Dòng số liệu đo bắt đầu bằng `#M` (ví dụ `#M,TS=...,RAW=...,FILT=...`).
- Parser trên PC **chỉ nhận dòng bắt đầu bằng `$ALRT`** và bỏ qua mọi dòng khác (log ROM, log bootloader, `I (...)`, `W (...)`, `#M`). Một công cụ riêng có thể đọc các dòng `#M` khi cần lấy số liệu.
- Mọi dòng `$ALRT` và `#M` đều ghi qua stdout (`printf`/`fputs`) để dùng chung khóa với `ESP_LOGx`. Chuỗi định dạng kết thúc bằng `\n`: mặc định ESP-IDF đổi `\n` thành `\r\n` trên console, nên viết `\r\n` sẽ ra `\r\r\n`.
- Không dùng `ESP_LOGx` cho `#M`. Nếu dùng thì dòng có tiền tố `I (123) tag:` và bị ẩn ở mức WARN.

**Lý do.** Dùng chung UART0 thì không tốn thêm chân GPIO (ESP32-CAM gần như hết chân rảnh, xem 3.4.3) và không cần thêm mạch USB-TTL. Lọc theo tiền tố cộng checksum (D05) đủ để PC tách bản tin hợp lệ ra khỏi log.

**Mục cần sửa.**
- 3.2 mục 1: ghi rõ UART0 dùng chung cho log và bản tin, cách lọc theo tiền tố.
- 3.4.3, chân U0TXD/U0RXD.
- Bảng 3.8, hàng USB-to-TTL/PC.
- 3.8.1 TR41.
- 2.2.2 Bước 1.
- 3.1.6 (→ 3.11), mô tả `serial_logger.py`: chỉ nhận `$ALRT`, bỏ qua các dòng khác.

---

## D05. Định dạng khung tin `$ALRT`

**Vấn đề.** Báo cáo mô tả khung tin không thống nhất:
- 2.1.2 FR221 ghi "Checksum/CRC-8".
- Bảng 3.3a có trường `CHK=...` đứng trước `*`.
- 2.2.2 nói về "ký tự bắt đầu/kết thúc" nhưng không định nghĩa.

**Quyết định.** Khung kiểu NMEA:

```
$ALRT,TS=<uint32>,DIST=<uint16 cm>,LVL=<0|1|2>,CAM=<0|1>*HH\r\n
```

- `HH`: XOR mọi byte nằm **giữa** `$` và `*` (không tính hai ký tự này), in thành 2 chữ số hex in hoa.
- Không có trường `CHK=`, checksum chỉ nằm sau `*`.
- Độ dài tối đa 64 byte. Khung dài nhất thực tế khoảng 47 byte (`TS` 10 chữ số, `DIST` 5 chữ số).
- `LVL=0`: hết cảnh báo. `LVL=1`: chú ý. `LVL=2`: nguy hiểm.
- `DIST=0` (cùng `LVL=0,CAM=0`): lỗi cảm biến (D16).
- `CAM=1`: bản tin này đi kèm một ảnh đã chụp thành công. Mọi bản tin khác có `CAM=0`.
- `TS` theo D13, `DIST` là khoảng cách đã lọc.

Ví dụ: `$ALRT,TS=123456,DIST=75,LVL=2,CAM=1*HH`, trong đó HH tính bằng XOR của chuỗi `ALRT,TS=123456,DIST=75,LVL=2,CAM=1`.

**Lý do.** Định dạng NMEA đọc được bằng mắt trên terminal và dễ parse bằng Python. Nó cũng không trùng với tiền tố log của ESP-IDF. XOR 8 bit đủ để phát hiện lỗi đường dây ở 115200 bps trên dây ngắn, và rẻ hơn CRC-8.

**Mục cần sửa.**
- 2.1.2 FR221: "Checksum/CRC-8" → XOR kiểu NMEA, liệt kê đúng các trường.
- 2.2.2 Bước 1.
- 3.2 mục 1: thêm định dạng khung.
- 3.8.1 TR41.
- 3.1.6 (→ 3.11), Bảng 3.3a (→ Bảng 3.10), hàng `comm_uart`: bỏ `CHK=...`.
- 3.1.6 (→ 3.11), mô tả `serial_logger.py`: "đối chiếu trường CHK" → đối chiếu `HH` sau `*`.
- Bảng 3.10 (→ Bảng 3.11), tiêu chí B4.

---

## D06. Định thời chu kỳ quét bằng `vTaskDelayUntil()`

**Vấn đề.** Báo cáo tự mâu thuẫn:
- 3.4.4 và 3.8.1 TR11 ghi "ngắt Timer phần cứng chu kỳ 50 ms".
- 3.1.6 ghi `task_sensor_fsm` chạy bằng `vTaskDelayUntil()`.
- Đo Echo mất tới 25 ms (D10), không thể làm trong ISR.

**Quyết định.** Dùng `vTaskDelayUntil()` với chu kỳ `pdMS_TO_TICKS(SCAN_PERIOD_MS)` trong `task_sensor_fsm` (Core 1, ưu tiên cao). Không dùng ngắt Timer phần cứng.

**Lý do.** Mốc thời gian của `vTaskDelayUntil()` là tuyệt đối nên không bị trôi dần theo thời gian thực thi. Với tick mặc định 100 Hz, 50 ms bằng 5 tick (60 ms bằng 6 tick). Đo Echo bằng vòng chờ chỉ được phép trong task, không được làm trong ISR.

**Mục cần sửa.**
- 2.3.2, câu "Tại mỗi chu kỳ Timer".
- 3.4.4, gạch đầu dòng "Giám sát và lọc tín hiệu".
- 3.8.1 TR11.
- Bảng 3.5, hàng "Giao tiếp & Ngoại vi": bỏ "1 Timer chu kỳ".

---

## D07. Cấu hình bộ đệm camera và lấy ảnh mới

**Vấn đề.** Báo cáo chưa nói số frame buffer và cách lấy ảnh. Với `fb_count = 1` và chế độ mặc định `CAMERA_GRAB_WHEN_EMPTY`, driver chụp sẵn một khung vào buffer ngay khi buffer trống. Vì vậy lần `esp_camera_fb_get()` đầu tiên trả về ảnh **cũ** (có thể đã chụp từ nhiều giây trước, lúc chưa có vật cản).

**Quyết định.**
- Cấu hình `fb_count = 1`, `fb_location = CAMERA_FB_IN_PSRAM`, `grab_mode = CAMERA_GRAB_WHEN_EMPTY`.
- Khi có sự kiện: gọi `esp_camera_fb_get()` rồi `esp_camera_fb_return()` ngay để bỏ khung cũ. Sau đó gọi `esp_camera_fb_get()` lần nữa để lấy khung gửi đi.
- Gửi xong thì `esp_camera_fb_return()`. Nếu gửi lỗi hoặc timeout cũng phải return.

**Lý do.** Một buffer là đủ vì COOLDOWN và quy tắc chụp lại (D02) bảo đảm mỗi lúc chỉ có một ảnh đang được xử lý. Cách này tốn ít PSRAM nhất. Bỏ khung đầu thì ảnh gửi đi là ảnh chụp sau sự kiện, đổi lại thêm khoảng một chu kỳ khung hình.

**Mục cần sửa.**
- 2.1.2 FR212 (nếu nhắc tới frame buffer) và 2.1.1 FR121.
- 3.8.1 TR12 và TR3.
- 3.1.6 (→ 3.11), Bảng 3.3a (→ Bảng 3.10), hàng `camera_drv`: thêm `fb_count`, `fb_location`, quy trình bỏ khung đầu.
- 3.1.6 (→ 3.11), đoạn `task_comm_network`.

---

## D08. Thông tin bí mật nằm ngoài repo

**Vấn đề.** 3.1.6 ghi `app_config.h` chứa "cấu hình Wi-Fi/UART", tức SSID và mật khẩu sẽ bị commit lên Git.

**Quyết định.**
- SSID, mật khẩu Wi-Fi, IP và cổng của server nằm trong `main/secrets.h`. File này có trong `.gitignore`.
- Repo chỉ chứa `main/secrets.example.h` với giá trị mẫu. Người build chép thành `secrets.h` rồi điền giá trị thật.
- `app_config.h` chỉ chứa hằng số không bí mật.

**Lý do.** Không đưa mật khẩu lên lịch sử Git. Một khi đã commit thì phải viết lại lịch sử mới xóa được.

**Mục cần sửa.**
- 3.1.6 (→ 3.11), cây thư mục: thêm `secrets.example.h` và `.gitignore`. Sửa chú thích `app_config.h`.
- 3.1.6 (→ 3.11), Bảng 3.3a (→ Bảng 3.10), hàng `app_config.h`.
- 3.11.2 (→ 3.12.2): thêm quy ước không commit `secrets.h`.

---

## D09. Còi là module tích cực 3 chân cấp 5 V

**Vấn đề.**
- 3.6.2 mô tả còi trần 3.3–5 V, dòng < 15 mA, nối thẳng GPIO. Bảng 3.8 ghi chân "SIG (+)". Linh kiện thực tế là **module 3 chân (VCC, I/O, GND)** có transistor bên trong.
- GPIO15 là chân strapping (MTDO) và được kéo lên trong lúc ROM/bootloader chạy, trước khi vào `app_main`. Mức kích của module chưa được ghi.

**Quyết định.**
- Module cấp **5 V**, chân I/O nối **GPIO15**.
- Mức kích khai báo bằng `BUZZER_ACTIVE_LEVEL` trong `app_config.h`.
- Dòng đầu tiên của `app_main` đặt GPIO15 về mức tắt còi.

Trước khi nối, kiểm tra loại module. Để hở chân I/O, cấp 5 V, đo áp chân I/O so với GND:
- **Gần 0 V** (thường là NPN kích mức cao): nối thẳng GPIO15 được, `BUZZER_ACTIVE_LEVEL = 1`. Thêm điện trở kéo xuống 10 kΩ từ GPIO15 xuống GND để còi không kêu lúc boot. GPIO15 ở mức thấp lúc boot chỉ làm ROM không in log, vô hại.
- **Khoảng 4–5 V** (thường là PNP kích mức thấp): **không nối thẳng**. GPIO lên 3.3 V vẫn để Vbe ≈ 1.7 V nên còi không tắt, và 5 V chảy ngược vào GPIO15. Có hai cách:
  - cấp module từ 3V3 (nếu module vẫn kêu ở 3.3 V), `BUZZER_ACTIVE_LEVEL = 0`;
  - hoặc thay bằng module kích mức cao, hay thêm một transistor NPN đệm.

**Lý do.** Module có transistor thì GPIO chỉ cấp dòng base, không cấp dòng còi. Khai báo mức kích bằng macro thì đổi module không phải sửa logic. Tắt ở dòng đầu `app_main` không che được khoảng thời gian boot, nên cần điện trở kéo cố định.

**Mục cần sửa.**
- 3.6.2: thay mô tả còi trần bằng module 3 chân 5 V, nêu mức kích và cách kiểm tra.
- Hình 3.5: vẽ lại với VCC 5 V, I/O GPIO15, GND, điện trở kéo 10 kΩ (nếu dùng).
- Bảng 3.8, hàng còi: "SIG (+)" → I/O, thêm VCC 5 V và GND. Sửa ghi chú "mặc định kéo cao khi boot; không kéo thấp lúc khởi động" theo phương án đã chọn.
- 3.8.1 TR5: bỏ "dòng điều khiển GPIO dưới 15–20 mA".
- Bảng 3.9, hàng "Khối cảnh báo": thêm rủi ro chân I/O bị kéo lên 5 V và còi kêu lúc boot.
- 3.1.6 (→ 3.11), khối mã `app_config.h`: thêm `BUZZER_ACTIVE_LEVEL`.

---

## D10. Đo Echo và chu kỳ quét

**Vấn đề.** Bảng 3.9 ghi "giới hạn timeout **phần cứng** 25 ms", nhưng thực tế timeout nằm trong vòng chờ phần mềm. Báo cáo chưa nói timeout áp dụng cho bước nào. Ngoài ra, khi chu kỳ quét ngắn, tiếng vọng của xung trước có thể về đúng lúc đo xung sau và tạo ra **khoảng cách bóng ma** (thường là vài chục cm, xuất hiện ngẫu nhiên).

**Quyết định.**
- Đo Echo bằng vòng chờ dùng `esp_timer_get_time()`, timeout `ECHO_TIMEOUT_US = 25000`. Timeout áp dụng cho **cả** bước chờ sườn lên lẫn bước chờ sườn xuống.
- Hết timeout thì mẫu bị coi là không hợp lệ và bị loại (cùng quy tắc với mẫu ngoài khoảng [2 cm, 400 cm]).
- `SCAN_PERIOD_MS = 50`. Nếu đo thực tế thấy khoảng cách bóng ma thì đổi thành 60 và ghi lại số liệu trước/sau.

**Lý do.** 25 ms tương ứng khoảng 428 cm, đủ cho tầm 400 cm. Datasheet HC-SR04 khuyến nghị chu kỳ ≥ 60 ms. Trong phạm vi cảnh báo ≤ 1.6 m, 50 ms thường đủ và phản hồi nhanh hơn. Vòng chờ 25 ms trong task Core 1 không ảnh hưởng tới Wi-Fi chạy trên Core 0.

**Mục cần sửa.**
- 2.1.1 FR111 và FR112.
- 3.5.2 bước 4.
- 3.8.1 TR2.
- Bảng 3.9, hàng HC-SR04P: "timeout phần cứng" → timeout phần mềm.
- 3.1.6 (→ 3.11), Bảng 3.3a (→ Bảng 3.10), hàng `sensor_drv`.

---

## D11. Định dạng HTTP POST `/upload`

**Vấn đề.** Bảng 3.3a ghi `multipart/form-data`. Dạng này khó dựng thủ công bằng `esp_http_client`, vì phải tự ghép boundary và tính độ dài, và cũng tốn thêm bộ nhớ.

**Quyết định.**
- `POST /upload`, `Content-Type: image/jpeg`, thân là dữ liệu JPEG thô của frame buffer.
- Tham số gửi trong header: `X-Dist-Cm` (khoảng cách đã lọc), `X-Level` (0/1/2), `X-Ts` (D13).
- Phía Flask đọc ảnh bằng `request.get_data()` (không dùng `request.files`) và đọc tham số từ `request.headers`.

**Lý do.** Gửi thẳng con trỏ `fb->buf` với độ dài `fb->len` thì không phải chép hay ghép thêm gì trong PSRAM. Dạng này cũng dễ kiểm thử bằng `curl --data-binary @a.jpg -H "Content-Type: image/jpeg"`.

**Mục cần sửa.**
- 2.1.2 FR222.
- 2.2.2 Bước 2.
- 3.1.6 (→ 3.11), Bảng 3.3a (→ Bảng 3.10), hàng `comm_http`: bỏ `multipart/form-data`.
- 3.1.6 (→ 3.11), mô tả `http_server.py`.

---

## D12. Chế độ B3 bằng cờ `FILTER_ENABLED` và vai trò của ví dụ camera gốc

**Vấn đề.** Bảng 3.10 lấy ví dụ gốc `espressif/esp32-camera` làm baseline B3. Nhưng ví dụ đó không có cảm biến siêu âm hay ngưỡng, nên không thể dùng để đo con số "giảm > 85 % kích hoạt chụp giả" (Bảng 3.3, Bảng 3.10).

**Quyết định.**
- Firmware có cờ `FILTER_ENABLED`:
  - `1` (B4): lọc trung bình trượt N = 5, `CONFIRM_CYCLES = 3`, `HYST_CM = 10`.
  - `0` (B3): dùng khoảng cách thô, `CONFIRM_CYCLES = 1`, `HYST_CM = 0`.
- **COOLDOWN và quy tắc chụp lại được giữ ở cả hai chế độ** để bảo vệ PSRAM. Chỉ số so sánh là **số lần vào ALERT** (số lần kích hoạt chụp) trong cùng một kịch bản thử.
- Ví dụ camera gốc chỉ dùng để kiểm tra phần cứng (camera, PSRAM, Wi-Fi) và lấy số liệu bộ nhớ nền (heap, PSRAM trống, kích thước firmware).

**Lý do.** Cùng một firmware, chỉ đổi một cờ, thì phép so sánh B3/B4 công bằng: hai bản chỉ khác nhau đúng phần lọc nhiễu. Tắt cả trễ ở B3 thì baseline đúng nghĩa "ngưỡng thô".

**Mục cần sửa.**
- Bảng 3.10 (→ Bảng 3.11), hàng B3: tách hai việc (chạy ví dụ gốc để lấy số liệu nền, chạy firmware với `FILTER_ENABLED = 0` làm baseline đo báo giả).
- Bảng 3.10 (→ Bảng 3.11), hàng B4: định nghĩa cách đo "giảm > 85 %".
- Bảng 3.3, hàng "Khả năng tái hiện & cải tiến".
- 2.2.2 Bước 3.
- 3.11.2 (→ 3.12.2), nhánh `baseline-b3`.
- 3.1.6 (→ 3.11), khối mã `app_config.h`: thêm `FILTER_ENABLED`.

---

## D13. Ý nghĩa và kiểu của timestamp

**Vấn đề.** Báo cáo ghi "timestamp" nhưng không nói đơn vị hay mốc. ESP32-CAM không có RTC, và báo cáo cũng không có SNTP.

**Quyết định.**
- `TS` là số mili giây kể từ lúc boot, kiểu `uint32_t`: `(uint32_t)(esp_timer_get_time() / 1000)`.
- Dùng chung cho `$ALRT` (D05), `#M` (D04) và header `X-Ts` (D11).
- PC tự gắn giờ thật khi nhận. `serial_logger.py` ghi thêm cột giờ PC. Tên tệp `capture_YYYYMMDD_HHMMSS.jpg` lấy theo giờ PC.

**Lý do.** Không phụ thuộc mạng Internet hay SNTP. Bộ đếm quay vòng sau khoảng 49.7 ngày, đủ cho mọi buổi đo và demo. Có cả TS và giờ PC thì vẫn ghép được bản tin UART với ảnh HTTP của cùng một sự kiện.

**Mục cần sửa.**
- 2.1.2 FR221.
- 2.2.2 Bước 3.
- 3.1.6 (→ 3.11), mô tả `serial_logger.py` (thêm cột giờ PC) và `http_server.py` (tên tệp theo giờ PC).

---

## D14. Bỏ PIR và đánh số lại mục, bảng

**Vấn đề.**
- PIR HC-SR501 xuất hiện như một phương án thay thế ("hoặc PIR") trong khi toàn bộ thiết kế dựa trên khoảng cách.
- Mục "3.1.6" lại nằm sau 3.10, và "Bảng 3.3a" nằm sau Bảng 3.9, nên sai thứ tự. Số 3.11 đã được mục "Kế hoạch triển khai" dùng.

**Quyết định.**
- Bỏ PIR khỏi phạm vi. Bảng 3.6 vẫn giữ PIR làm phương án so sánh đã loại.
- Đánh số lại theo thứ tự xuất hiện:

| Hiện tại | Mới |
|---|---|
| 3.1.6. Kiến trúc mô-đun phần mềm nhúng... | **3.11** |
| 3.11. Kế hoạch triển khai phần mềm... | **3.12** |
| 3.11.1, 3.11.2 | **3.12.1, 3.12.2** |
| Bảng 3.3a | **Bảng 3.10** |
| Bảng 3.10 | **Bảng 3.11** |

**Lý do.** PIR không đo được khoảng cách nên không dùng được cho 3 mức cảnh báo và bộ lọc. Đánh số theo thứ tự xuất hiện thì người đọc và mục lục tự động không bị lệch.

**Mục cần sửa.**
- Tiêu đề và đoạn mở đầu 2.1 ("chuyển động/khoảng cách" → "khoảng cách").
- 2.1.1 FR11 và FR111: bỏ "(hoặc cảm biến chuyển động PIR HC-SR501)".
- 3.1.1 ("hoặc phát hiện chuyển động").
- 3.1.6 (→ 3.11), cây thư mục: `sensor_drv` bỏ "và PIR".
- Đổi số các mục và bảng như bảng trên, cùng mọi chỗ tham chiếu tới chúng (ví dụ "Mục 3.1.5" trong 3.1.6 vẫn giữ nguyên) và mục lục.

---

## D15. Làm một mình, trên Ubuntu, với ESP-IDF v5.5.1

**Vấn đề.** Báo cáo viết như đồ án nhóm:
- 3.11.1 có "nhóm xác định...".
- 3.11.2 có "đầy đủ các thành viên", "từng thành viên", "rà soát chéo".

Mô tả PC dùng "cổng COM", tức cách gọi trên Windows. Báo cáo cũng không ghi phiên bản ESP-IDF.

**Quyết định.**
- Đổi cách viết sang **một người thực hiện**.
- Giữ các nhánh `main`, `baseline-b3`, `feat/*`. Mỗi nhánh tính năng được tự rà soát theo checklist MISRA-C/Ganssle trước khi gộp vào `main`, thay cho bước rà soát chéo.
- Môi trường: **Ubuntu**, **ESP-IDF v5.5.1**. Thư viện `esp32-camera` lấy qua ESP Component Manager (`idf.py add-dependency "espressif/esp32-camera"`). Cổng nối tiếp trên PC là `/dev/ttyUSB0` (người dùng cần ở nhóm `dialout`).

**Lý do.** Báo cáo phải mô tả đúng cách đồ án được làm thực tế. Ghi rõ phiên bản ESP-IDF thì người khác tái hiện được, vì API camera và API Wi-Fi thay đổi giữa các phiên bản lớn.

**Mục cần sửa.**
- 3.11.1 (→ 3.12.1): bỏ "nhóm".
- 3.11.2 (→ 3.12.2): viết lại toàn bộ, kể cả tiêu đề "Tổ chức quản lý mã nguồn nhóm trên Git".
- Bảng 3.10 (→ Bảng 3.11), hàng B3: "Thiết lập môi trường biên dịch ESP-IDF" → ghi rõ Ubuntu, ESP-IDF v5.5.1.
- 3.1.6 (→ 3.11), mô tả `serial_logger.py`: "cổng COM" → `/dev/ttyUSB0`.

---

## D16. Mẫu hỏng và lỗi cảm biến

**Vấn đề.** Báo cáo chỉ nói "loại bỏ" mẫu hỏng. Nó không nói điều gì xảy ra khi cảm biến hỏng hẳn (đứt dây, bị che kín) và không có cách nào để PC biết cảm biến đang hỏng.

**Quyết định.**
- **Một mẫu hỏng** (timeout Echo, hoặc ngoài [2, 400] cm):
  - không đưa vào bộ lọc, `d` giữ giá trị cũ;
  - bộ đếm K **đứng yên** (không tăng, không về 0);
  - đồng hồ COOLDOWN và nhắc lại vẫn chạy.
- **Lỗi cảm biến:** có **hơn `SENSOR_FAULT_LIMIT = 10`** mẫu hỏng liên tiếp (mẫu hỏng thứ 11, khoảng 550 ms). Khi vào lỗi:
  - ghi `ESP_LOGE` một lần;
  - FSM về `STATE_IDLE`, mức về 0, hủy COOLDOWN, `filter_reset()`;
  - LED nháy nhanh, còi tắt, không chụp ảnh.
- **Báo lỗi lên PC:** gửi khung `$ALRT` với `DIST=0,LVL=0,CAM=0` lúc vào lỗi và nhắc lại mỗi `REPEAT_MS` trong suốt thời gian lỗi. `DIST=0` nằm ngoài dải đo hợp lệ nên dùng làm dấu hiệu "không đo được".
- **Thoát lỗi:** khi có `SENSOR_RECOVER_CYCLES = 5` mẫu hợp lệ liên tiếp. Trong lúc lỗi, mẫu hợp lệ vẫn được đưa vào bộ lọc, mẫu hỏng làm bộ đếm thoát và bộ lọc về 0. Khi thoát, gửi một khung bình thường với `DIST` thật (mức 0), sau đó chạy FSM như sau khi boot.
- Áp dụng ở cả B3 và B4: đây là cơ chế an toàn, không phải bộ lọc.

**Lý do.**
- Một cảm biến hỏng mà vẫn im lặng thì người dùng tưởng là "không có vật cản". Đó là trường hợp nguy hiểm nhất của sản phẩm này.
- LED nháy nhanh báo lỗi tại chỗ, `DIST=0` báo lỗi cho PC mà không phải đổi định dạng khung (D05).
- Để K đứng yên khi có mẫu hỏng thì một vài mẫu rớt lẻ tẻ không làm chậm cảnh báo, và cũng không tự tạo ra cảnh báo.
- Thoát lỗi sau 5 mẫu hợp lệ thì bộ lọc vừa đủ 5 mẫu, đo lại được ngay.

**Mục cần sửa.**
- 2.1.1 FR112: thêm định nghĩa lỗi cảm biến.
- 2.3.2.
- Bảng 3.9, hàng HC-SR04P: thêm "LED nháy nhanh, báo `DIST=0` lên PC".
- 3.1.6 (→ 3.11): mô tả `fsm` và `serial_logger.py`.

---

## D17. Mẫu đầu ra LED và còi

**Vấn đề.** Báo cáo không ghi chu kỳ "nháy chậm", không nói LED làm gì ở mức 3 (nguy hiểm), không có tỉ lệ bật/tắt của còi. Ngoài ra, nếu chu kỳ quét đổi thành 60 ms (D10) thì nhịp 5 Hz không chia hết cho chu kỳ.

**Quyết định.**

| Tình trạng | LED | Còi |
|---|---|---|
| Mức 0 | "Nhịp tim": sáng 100 ms, tắt 900 ms | Tắt |
| Mức 1 | Sáng liên tục | Bật 250 ms / tắt 250 ms (2 Hz) |
| Mức 2 | Sáng liên tục | Bật 100 ms / tắt 100 ms (5 Hz) |
| Lỗi cảm biến | Sáng 100 ms / tắt 100 ms (nháy nhanh) | Tắt |

- Các mẫu bật/tắt được tạo bằng cách **đếm chu kỳ** trong `task_sensor_fsm`. Thời gian ghi bằng ms trong `app_config.h`, rồi đổi sang số chu kỳ theo quy tắc làm tròn gần nhất và tối thiểu 1 chu kỳ.
- Với `SCAN_PERIOD_MS = 60`: nhịp 2 Hz thành 240/240 ms (khoảng 2.1 Hz), nhịp 5 Hz thành 120/120 ms (khoảng 4.2 Hz). Chấp nhận được, vì người nghe chỉ cần phân biệt "chậm" và "nhanh".
- `fsm_step()` trả ra trạng thái mong muốn của LED và còi. `task_sensor_fsm` ghi GPIO (áp dụng `BUZZER_ACTIVE_LEVEL`).

**Lý do.**
- Bốn mẫu này phân biệt được mà không cần nhìn PC. "Nhịp tim" ở mức 0 cho biết thiết bị đang chạy, khác với LED tắt hẳn (mất nguồn).
- Nháy nhanh kèm còi im chỉ xuất hiện khi lỗi cảm biến, nên không nhầm với mức 2 (LED sáng liên tục, còi kêu nhanh).
- Đếm chu kỳ thì nhịp đều, không bị giật. `fsm` không chạm vào GPIO thì kiểm thử được trên máy tính.

**Mục cần sửa.**
- 2.1.3 FR31: thêm cột LED cho mức 3, ghi chu kỳ "nháy chậm".
- 3.6.2.
- 3.8.1 TR5.
- 3.1.6 (→ 3.11), Bảng 3.3a (→ Bảng 3.10), hàng `fsm`: "điều khiển trực tiếp LED và còi" → trả trạng thái đầu ra, task ghi GPIO.

---

## D18. Khởi động, nhảy mức và khung đầu tiên

**Vấn đề.** Ba điểm chưa rõ:
- Lúc boot, bộ lọc chưa có đủ 5 mẫu.
- D03 chưa nói có cho mức nhảy thẳng 0 ↔ 2 không.
- PC không biết khi nào ESP32 vừa khởi động lại.

**Quyết định.**
- **Khởi động bộ lọc:** chưa tính mức cho tới khi bộ lọc có đủ `FILTER_WIN_SIZE` mẫu hợp lệ (khoảng 250 ms). Ở B3 (không có bộ lọc) thì tính mức ngay từ mẫu hợp lệ đầu tiên.
- **Khung đầu tiên:** ở lần tính mức đầu tiên sau khi boot, gửi một khung `$ALRT` với mức và `DIST` hiện tại, kể cả khi mức là 0. Khung này là ngoại lệ của D01.
- **Nhảy mức:** cho phép nhảy thẳng 0 → 2 (d < 80) và 2 → 0 (d > 160), vẫn cần đủ K chu kỳ.
- **Phía PC:** nếu TS của khung mới nhỏ hơn TS của khung trước thì ghi một dòng "ESP32 đã khởi động lại". Không xử lý riêng trường hợp TS quay vòng (sau khoảng 49.7 ngày).

**Lý do.**
- Tính mức khi bộ lọc mới có 1–2 mẫu thì dễ báo động giả ngay lúc bật máy.
- Vật xuất hiện đột ngột ở gần (người bước ra từ góc khuất) phải được cảnh báo nguy hiểm sau K chu kỳ (150 ms), không phải sau 2K chu kỳ.
- Khung đầu tiên đóng vai trò "thiết bị đã lên mạng", PC thấy ngay khoảng cách ban đầu.

**Mục cần sửa.**
- 2.3.1, 2.3.2.
- 3.1.3.
- 3.1.6 (→ 3.11), mô tả `serial_logger.py`.

---

## D19. Camera, HTTP và chỉ số đo

**Vấn đề.** Năm điểm chưa rõ:
- Báo cáo ghi "QVGA hoặc VGA" mà không chọn.
- Kích thước ảnh ghi hai cách: 10–35 KB và 12–30 KB.
- Không nói khi HTTP lỗi thì có gửi lại không.
- "< 300 ms" và "giảm > 85 %" chưa có cách đo.
- Không có tiêu chí sai số khoảng cách.

**Quyết định.**
- **Độ phân giải:** `FRAMESIZE_VGA` (640 × 480), `jpeg_quality = 12`. Nếu đo thấy ảnh > 35 KB hoặc độ trễ không đạt thì tăng `jpeg_quality` lên 15. Nếu vẫn không đạt thì chuyển sang QVGA. Ghi số liệu cả hai lần đo vào báo cáo.
- **Kích thước ảnh:** tiêu chí là ≤ 35 KB (35840 byte). Không đặt cận dưới.
- **HTTP lỗi hoặc timeout:** không gửi lại. Ghi `ESP_LOGW` và tăng bộ đếm lỗi. Ảnh của lần ALERT tiếp theo sẽ thay thế.
- **Độ trễ < 300 ms:** đo thời gian của `esp_http_client_perform()`. Tiêu chí là 95 % trong 50 lần đo nhỏ hơn 300 ms. Thời gian từ lúc vào ALERT đến lúc server trả lời cũng được ghi lại, để tham khảo.
- **Giảm > 85 % báo giả:** chạy cùng kịch bản cho B3 và B4. Kịch bản gồm 3 lần × 5 phút **không có vật nào gần hơn 100 cm**:
  1. hành lang trống, cách vật gần nhất 3–4 m;
  2. bề mặt mềm hoặc nghiêng (rèm, gối) ở 100–120 cm;
  3. người đi ngang ở khoảng 120 cm.

  Mọi lần vào ALERT trong kịch bản này đều là báo giả. Tiêu chí: (B3 − B4) / B3 > 0.85. **Đồng thời** B4 phải phát hiện đủ 10/10 lần một người bước vào 50 cm. Nếu B3 không có báo giả nào thì ghi nhận kết quả đó, không được tự tạo nhiễu để có số đẹp.
- **Sai số khoảng cách:** |d − thước| ≤ max(2 cm, 2 % × d), lấy trung bình 20 mẫu, đo trong dải 30–300 cm.

**Lý do.**
- VGA cho ảnh đủ rõ để nhận ra vật hoặc người, đó là giá trị chính của ảnh cảnh báo. Có lối lùi về QVGA nếu không đạt độ trễ.
- Gửi lại một ảnh đã cũ thì không có ích bằng một ảnh mới. Ảnh mới sẽ có sau khoảng 2 s (D02).
- Kịch bản "không có vật thật" đo đúng báo giả. Yêu cầu 10/10 bảo đảm bộ lọc không làm hệ thống "điếc".
- Datasheet ghi ±3 mm, nhưng thực tế HC-SR04P thường sai khoảng 1 cm. Tiêu chí 2 cm (hoặc 2 %) nhỏ hơn nhiều so với khoảng trễ 10 cm, nên đủ cho bài toán này.

**Mục cần sửa.**
- 2.1.1 FR122, 3.8.1 TR3, Bảng 3.5, Bảng 3.3a (→ Bảng 3.10): chọn VGA.
- 2.1.2 FR222, 3.8.1 TR42: cách đo độ trễ.
- Bảng 3.3, Bảng 3.10 (→ Bảng 3.11): cách đo "> 85 %".
- Bảng 3.7: thêm tiêu chí sai số đo thực tế bên cạnh ±3 mm của datasheet.
