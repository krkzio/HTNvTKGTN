# P5. Camera, HTTP, hàng đợi, `task_comm_network` và `http_server.py`

| | |
|---|---|
| Nhánh | `feat/comm-uart-http` (firmware), gộp vào `main`, rồi `feat/pc-monitor` (`http_server.py`). Cả hai nhánh đã có từ P3: `git merge main` trước khi làm. |
| Độ khó | Khó |
| Cần xong trước | P4. P1 phải xong để chắc camera và PSRAM chạy được. |
| Kết quả | Hệ thống đầy đủ chức năng: vào ALERT thì chụp ảnh, gửi lên PC qua HTTP, PC lưu ảnh và hiển thị trên Web UI. |

## 1. Mục tiêu

- `camera_drv` theo D07: một frame buffer trong PSRAM, bỏ khung đầu.
- `comm_http`: Wi-Fi station và `POST /upload` theo D11.
- Hàng đợi `xAlertQueue` và `task_comm_network` trên Core 0 (`spec.md` mục 5.5). Bỏ lời gọi UART trực tiếp tạm thời của P4.
- Dòng số liệu `#H` và `#P` (`spec.md` mục 5.3).
- `tools/http_server.py` (Flask): nhận ảnh, lưu, hiển thị.

## 2. Không làm trong phase này

- Không làm TWDT, không kiểm thử tháo camera, không kiểm thử tắt router, không đo rò PSRAM dài hạn. Các việc này làm ở P6.
- Chỉ đăng ký handler tự kết nối lại Wi-Fi ở mức tối thiểu (gọi lại `esp_wifi_connect()` khi mất kết nối). Kiểm thử đầy đủ ở P6.
- Không đo độ trễ chính thức để đưa vào báo cáo (P8). Ở đây chỉ kiểm tra sơ bộ.

## 3. File cần tạo hoặc sửa

| File | Nhánh | Nội dung |
|---|---|---|
| `firmware_esp32_cam/main/idf_component.yml` | `feat/comm-uart-http` | Tạo bằng `idf.py add-dependency "espressif/esp32-camera"`. Commit cả `dependencies.lock`. |
| `firmware_esp32_cam/sdkconfig.defaults` | `feat/comm-uart-http` | Bật PSRAM (`CONFIG_SPIRAM=y`). Bật hỗ trợ cấp phát buffer camera trong PSRAM theo menuconfig của `esp32-camera`. |
| `firmware_esp32_cam/main/camera_drv.h` / `.c` | `feat/comm-uart-http` | `camera_init()`, `camera_is_available()`, `camera_capture()`, `camera_release()` |
| `firmware_esp32_cam/main/comm_http.h` / `.c` | `feat/comm-uart-http` | `comm_wifi_init()`, `comm_http_post_image()` |
| `firmware_esp32_cam/main/comm_uart.c` | `feat/comm-uart-http` | `comm_uart_send_http_stat()` (`#H`), `comm_uart_send_mem_stat()` (`#P`) |
| `firmware_esp32_cam/main/main.c` | `feat/comm-uart-http` | Đủ 6 bước ở `spec.md` mục 5.4. Tạo `xAlertQueue`, `task_comm_network`. Bỏ `TODO(P5)`. |
| `tools/http_server.py` | `feat/pc-monitor` | Mục 4.4 |
| `tools/tests/test_http_server.py` | `feat/pc-monitor` | Mục 5 |
| `tools/requirements.txt` | `feat/pc-monitor` | Thêm `flask` |

## 4. Công việc cụ thể

### 4.1. `camera_drv.c`

1. `camera_init()`:
   - Điền `camera_config_t` bằng các macro `CAM_PIN_*`.
   - `pixel_format = PIXFORMAT_JPEG`, `frame_size = CAM_FRAME_SIZE`, `jpeg_quality = CAM_JPEG_QUALITY`, `fb_count = CAM_FB_COUNT`.
   - `fb_location = CAMERA_FB_IN_PSRAM`, `grab_mode = CAMERA_GRAB_WHEN_EMPTY`.
   - `esp_camera_init()` trả lỗi thì đặt `s_available = false` và trả mã lỗi đó.
2. `camera_capture()`:
   1. `fb = esp_camera_fb_get()`. Nếu `fb == NULL` thì trả `ESP_FAIL`.
   2. `esp_camera_fb_return(fb)`: bỏ khung cũ (D07).
   3. `fb = esp_camera_fb_get()`. Nếu `fb == NULL` thì trả `ESP_FAIL`.
   4. Ghi vào `*out`, trả `ESP_OK`.
3. Bật cân bằng trắng tự động và phơi sáng tự động (AWB/AEC) qua `esp_camera_sensor_get()`, theo Bảng 3.9 của báo cáo. Giá trị trả về `NULL` phải được kiểm tra.

### 4.2. `comm_http.c`

1. `comm_wifi_init()`:
   - Chuẩn bị theo thứ tự: `nvs_flash_init()`, `esp_netif_init()`, `esp_event_loop_create_default()`, `esp_netif_create_default_wifi_sta()`, `esp_wifi_init()`.
   - Đặt SSID và mật khẩu từ `secrets.h`.
   - Đăng ký handler sự kiện:
     - `WIFI_EVENT_STA_START`: gọi `esp_wifi_connect()`.
     - `WIFI_EVENT_STA_DISCONNECTED`: gọi lại `esp_wifi_connect()`, ghi log mức WARN.
     - `IP_EVENT_STA_GOT_IP`: ghi log IP, đặt cờ "đã kết nối".
   - Trả về ngay, không chờ kết nối xong.
2. `comm_http_post_image()`:
   - Nếu chưa kết nối Wi-Fi thì trả `ESP_ERR_INVALID_STATE` ngay, không gọi HTTP.
   - Tạo `esp_http_client`: URL `http://SERVER_IP:SERVER_PORT/upload`, `timeout_ms = HTTP_TIMEOUT_MS`, phương thức POST.
   - Đặt header `Content-Type: image/jpeg`, `X-Dist-Cm`, `X-Level`, `X-Ts`. Chuỗi số tạo bằng `snprintf` vào bộ đệm tĩnh.
   - `esp_http_client_set_post_field(client, (const char *)fb->buf, fb->len)`.
   - Đo thời gian `esp_http_client_perform()`.
   - In dòng `#H`: mã trạng thái, hoặc `-1` nếu lỗi.
   - `esp_http_client_cleanup()`. Trả `ESP_OK` khi mã trạng thái là 2xx.

### 4.3. Hàng đợi và `task_comm_network`

1. Trong `app_main()`: `xQueueCreate(ALERT_QUEUE_LEN, sizeof(event_t))`, kiểm tra kết quả khác `NULL`. Tạo `task_comm_network` trên `TASK_COMM_CORE`.
2. `task_sensor_fsm`: thay lời gọi `comm_uart_send_alert()` bằng `xQueueSend(xAlertQueue, &ev, 0)`. Hàng đợi đầy thì tăng `s_queue_drop`, ghi `ESP_LOGW` tối đa 1 lần mỗi giây.
3. `task_comm_network`: làm theo các bước ở `spec.md` mục 5.5.
   - **Đường nào cũng phải** gọi `camera_release()` sau khi đã có `fb`: `comm_http_post_image()` thành công, lỗi hay timeout đều vậy.
   - Ngay sau `camera_release()`, in dòng `#P`.

### 4.4. `tools/http_server.py`

| Đường dẫn | Việc |
|---|---|
| `POST /upload` | Kiểm tra `Content-Type == image/jpeg`, nếu sai thì trả 415. Kiểm tra đủ 3 header `X-*` là số, nếu thiếu thì trả 400. Kiểm tra thân bắt đầu bằng `FF D8` (dấu hiệu JPEG), nếu sai thì trả 400. Lưu vào `--out-dir` (mặc định `data/captures/`) với tên `capture_YYYYmmdd_HHMMSS_<X-Ts>.jpg`, theo giờ PC. Ghi thêm một dòng vào `index.csv`: `pc_time,ts,dist,level,file,bytes`. Trả 200. |
| `GET /` | Trang HTML tự làm mới mỗi 2 s: ảnh mới nhất, khoảng cách, mức, giờ nhận. Nếu có `--alrt-csv` (CSV của `serial_logger.py`) và dòng cuối có `sensor_fault=1`, hiện "Cảm biến lỗi" (FR32 c). |
| `GET /latest.jpg` | Ảnh mới nhất, hoặc 404 nếu chưa có ảnh |

Tham số dòng lệnh:
- `--host 0.0.0.0` (mặc định), để ESP32 trong mạng LAN gửi tới được.
- `--port` (mặc định `5000`).

## 5. Test cần viết

| Test | Loại | Kiểm tra |
|---|---|---|
| `test_upload_ok` | pytest, Flask test client | POST một tệp JPEG nhỏ có thật (đưa vào `tools/tests/data/`) kèm đủ header: trả 200, có tệp với tên đúng mẫu, nội dung trùng byte, `index.csv` có thêm 1 dòng |
| `test_upload_wrong_type` | pytest | `Content-Type: application/octet-stream` thì trả 415 |
| `test_upload_missing_header` | pytest | Thiếu `X-Ts` thì trả 400 |
| `test_upload_not_jpeg` | pytest | Thân không bắt đầu bằng `FF D8` thì trả 400 |
| `test_same_second_no_overwrite` | pytest | 2 lần POST cùng một giây, khác `X-Ts`: có 2 tệp |
| `test_index_shows_fault` | pytest | `--alrt-csv` có dòng cuối với `sensor_fault=1`: `GET /` có chữ "Cảm biến lỗi" |
| `test_latest_404` | pytest | Chưa có ảnh thì `GET /latest.jpg` trả 404 |
| Test C | ctest | Không thêm. Mọi test cũ vẫn phải qua. |

## 6. Tiêu chí nghiệm thu

- [ ] **FR121 (a):** trong 10 phút, số ảnh trong `index.csv` bằng số khung `CAM=1`, và bằng số `#H` có `HTTP=200`.
- [ ] **FR121 (b):** vật ở 100–300 cm trong 2 phút: không có ảnh nào.
- [ ] **FR121 (c):** ảnh của lần ALERT đầu tiên có vật trong khung hình. Kiểm tra bằng mắt và lưu ảnh vào `data/p5/`.
- [ ] **FR121 (d):** vật đứng yên ở 50 cm trong 20 s: 9–10 ảnh.
- [ ] **FR122:** 20 ảnh liên tiếp đều 640 × 480 (kiểm tra bằng lệnh `file`) và ≤ 35840 byte. Nếu không đạt, làm theo D19 rồi ghi lại.
- [ ] **FR222 (a), đo sơ bộ:** 20 lần, p95 của `MS` trong `#H` < 300 ms. Nếu không đạt, ghi lại số đo và tiếp tục; đánh giá chính thức ở P8.
- [ ] **FR222 (b):** lệnh `curl` trong spec lưu được ảnh.
- [ ] **FR32 (a)–(c)** đạt.
- [ ] Còi và LED vẫn đúng nhịp trong lúc đang gửi ảnh: nhịp không bị kéo dài quá 1 chu kỳ khi có HTTP.
- [ ] Trong mã `main/` không còn chuỗi `TODO(P5)`.
- [ ] `ctest` và `pytest` qua. `idf.py build` có 0 cảnh báo.

## 7. Lệnh xác minh

```bash
. tools/.venv/bin/activate
python3 tools/http_server.py --port 5000 &                                    # terminal 1
python3 tools/capture_serial.py --seconds 600 --out data/p5/run_10min.log     # terminal 2, chạy kịch bản 10 phút
python3 tools/serial_logger.py --replay data/p5/run_10min.log --csv data/p5/alrt.csv
awk -F, 'NR>1 && $5==1' data/p5/alrt.csv | wc -l     # số khung CAM=1 (cột 5 là cam)
grep -c "^#H.*HTTP=200" data/p5/run_10min.log         # số lần gửi ảnh thành công
tail -n +2 data/captures/index.csv | wc -l            # số ảnh server đã lưu
file data/captures/*.jpg | grep -c "640x480"
curl -s -X POST --data-binary @tools/tests/data/tiny.jpg -H "Content-Type: image/jpeg" \
     -H "X-Dist-Cm: 75" -H "X-Level: 2" -H "X-Ts: 1000" http://127.0.0.1:5000/upload -w "%{http_code}\n"
pytest tools/tests -q && ctest --test-dir build/host
```

Lưu ý: mỗi lúc chỉ một chương trình được mở cổng nối tiếp. Vì vậy luôn ghi bằng `capture_serial.py`, rồi chạy `serial_logger.py --replay` trên tệp log để có CSV. Khi muốn Web UI hiện trạng thái cảm biến lúc chạy thật, chạy `serial_logger.py --port ... --csv data/p5/alrt.csv`, và chạy `http_server.py --alrt-csv data/p5/alrt.csv`. Cách này không có dòng `#H`, `#P`.

## 8. Việc làm tay trên phần cứng

### 8.1. Chuẩn bị mạng

1. Máy tính và ESP32 phải ở **cùng một mạng Wi-Fi 2.4 GHz**. Máy tính có thể nối router bằng dây LAN, miễn là cùng router.
2. Lấy IP của máy tính: `hostname -I`. Lấy địa chỉ đầu tiên, thường có dạng `192.168.x.y`.
3. Mở cổng 5000 nếu tường lửa đang bật:
   - Kiểm tra: `sudo ufw status`.
   - Nếu thấy `active` thì chạy `sudo ufw allow 5000/tcp`.
4. Điền `WIFI_SSID`, `WIFI_PASSWORD`, `SERVER_IP` (IP ở bước 2), `SERVER_PORT = 5000U` vào `firmware_esp32_cam/main/secrets.h`.
5. Thử server trước khi nối ESP32: chạy `http_server.py`, rồi dùng lệnh `curl` ở mục 7 với `127.0.0.1`. Sau đó thử lại với IP thật của máy.

### 8.2. Nguồn và camera

1. Lắp camera như P1 mục 8.1.
2. Dùng nguồn 5 V ≥ 1 A riêng có tụ 100 µF, như P1 mục 8.2. Wi-Fi và camera cùng chạy sẽ làm sụt áp nếu cấp nguồn từ USB-TTL.

### 8.3. Chạy thử từ đầu tới cuối

1. Nạp firmware. Mở log: phải thấy `got ip` và không có `Brownout`.
2. Mở `http://localhost:5000/` trên trình duyệt của máy tính.
3. Đưa tay hoặc một hộp vào khoảng 50 cm trước cảm biến:
   - còi kêu nhanh;
   - trong vòng khoảng 1 s, ảnh hiện trên trang web;
   - log có `$ALRT ... CAM=1`, `#H ... HTTP=200`, `#P`.
4. Giữ vật đứng yên 20 s, đếm số ảnh (FR121 d).
5. Rút vật ra xa hơn 2 m: còi tắt, LED trở về "nhịp tim".

### 8.4. Nếu có lỗi

| Hiện tượng | Kiểm tra |
|---|---|
| `#H ... HTTP=-1` | Sai IP hoặc cổng trong `secrets.h`, tường lửa chặn, hoặc máy tính khác mạng với ESP32 |
| `camera init failed` | Cáp FPC lỏng (tắt nguồn rồi lắp lại), hoặc PSRAM chưa bật trong `sdkconfig` |
| Ảnh tối hoặc nhiễu | Thêm ánh sáng. Chờ khoảng 2 s sau khi boot để AEC ổn định. |
| ESP32 tự khởi động lại khi gửi ảnh | Nguồn yếu: xem 8.2 |
