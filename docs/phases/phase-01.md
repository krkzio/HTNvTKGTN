# P1. B3: tái hiện ví dụ `esp32-camera` và ghi số liệu nền

| | |
|---|---|
| Nhánh | `baseline-b3` (tách từ `main` sau P0, **không gộp lại** vào `main`) |
| Độ khó | Vừa |
| Cần xong trước | P0 |
| Kết quả | Camera, PSRAM và Wi-Fi của board đã được chứng minh là chạy. Có bảng số liệu bộ nhớ nền (`data/p1/baseline.md`) để so sánh ở P8. |

## 1. Mục tiêu

- Chạy **nguyên bản** ví dụ chụp ảnh ESP-IDF của `espressif/esp32-camera` trên board AI-Thinker.
- Chứng minh phần cứng (camera, cáp FPC, PSRAM, nguồn) hoạt động ổn định.
- Ghi lại số liệu nền: kích thước firmware, RAM, PSRAM, thời gian chụp, kích thước ảnh, số lần lỗi.

Theo D12, ví dụ gốc **chỉ** dùng để kiểm tra phần cứng và lấy số liệu nền. Baseline dùng để đo báo động giả ở P8 là firmware của chính đồ án, build với `FILTER_ENABLED = 0`.

## 2. Không làm trong phase này

- Không nối cảm biến siêu âm, LED, còi.
- Không sửa logic của ví dụ, trừ những thay đổi tối thiểu được liệt kê ở mục 4. Mỗi thay đổi nằm trong một commit riêng, có ghi lý do.
- Không chép mã của ví dụ sang `firmware_esp32_cam/`. Ở P5, `camera_drv` được viết lại theo spec.

## 3. File cần tạo hoặc sửa

Tất cả nằm trên nhánh `baseline-b3`.

| File | Nội dung |
|---|---|
| `baseline_b3/` | Bản chép thư mục ví dụ ESP-IDF trong repo `esp32-camera` |
| `baseline_b3/UPSTREAM.md` | URL repo, mã commit đã chép, đường dẫn ví dụ gốc, danh sách từng thay đổi kèm lý do |
| `data/p1/baseline.md` | Bảng số liệu theo mẫu ở mục 4.5 |
| `data/p1/*.log` | Log ghi bằng `capture_serial.py`, cùng kết quả `idf.py size` |

## 4. Công việc cụ thể

### 4.1. Lấy mã gốc

```bash
git switch main && git switch -c baseline-b3
cd ~/esp && git clone https://github.com/espressif/esp32-camera.git
cd esp32-camera && git rev-parse HEAD        # ghi mã commit vào UPSTREAM.md
ls examples                                 # tìm ví dụ ESP-IDF chụp ảnh
```

Lúc viết tài liệu này, ví dụ đó tên là `camera_example`, tệp chính là `main/take_picture.c`. Nếu tên đã khác, chọn ví dụ ESP-IDF (không phải Arduino) có gọi `esp_camera_fb_get()` trong vòng lặp, rồi ghi tên thật vào `UPSTREAM.md`. **Chưa kiểm tra tên ví dụ và tên tệp này: kiểm tra khi làm phase camera.**

### 4.2. Commit A: chép nguyên bản

```bash
cp -r ~/esp/esp32-camera/examples/<tên ví dụ> <repo>/baseline_b3
git add baseline_b3 && git commit -m "p1: chép nguyên bản ví dụ esp32-camera @<commit>"
```

### 4.3. Commit B: thay đổi tối thiểu để build được trên board này

Chỉ sửa những chỗ sau, và ghi từng chỗ vào `UPSTREAM.md`:

1. **Phụ thuộc component.** Ví dụ trong repo gốc thường trỏ tới thư viện bằng đường dẫn tương đối (`override_path`). Đường dẫn này không còn đúng sau khi chép ra ngoài. Đổi trong `idf_component.yml` để trỏ tới **đúng commit đã chép**:
   ```yaml
   dependencies:
     espressif/esp32-camera:
       git: https://github.com/espressif/esp32-camera.git
       version: <mã commit ở 4.1>
   ```
2. **Chọn board.** Bật cấu hình chân **AI-Thinker** trong tệp chính của ví dụ (thường là các khối `#define BOARD_...` / `#if`). Chân phải khớp bảng chân camera ở `spec.md` mục 3.
3. **PSRAM và Flash.** Mở `idf.py menuconfig`:
   - `Component config → ESP PSRAM → Support for external, SPI-connected RAM`: bật.
   - `Serial flasher config → Flash size`: 4 MB.

   Lưu các thay đổi này vào `baseline_b3/sdkconfig.defaults`.
4. Nếu ví dụ không build được với ESP-IDF v5.5.1, sửa ít nhất có thể và ghi nguyên văn lỗi cùng cách sửa vào `UPSTREAM.md`.

### 4.4. Commit C: thêm đo đạc (không đổi logic)

Thêm các dòng `printf` (không dùng `ESP_LOGI`, để không phụ thuộc mức log):

- Lúc khởi động, trước khi gọi `esp_camera_init()`:
  `heap_caps_get_free_size()` và `heap_caps_get_largest_free_block()` với `MALLOC_CAP_INTERNAL` và với `MALLOC_CAP_SPIRAM`.
- Ngay sau `esp_camera_init()`: in lại 4 số trên.
- Mỗi lần chụp: thời gian của `esp_camera_fb_get()` (đo bằng `esp_timer_get_time()`), `fb->len`, `fb->width`, `fb->height`, và 4 số heap **trong lúc đang giữ** frame buffer.
- Đếm số lần `esp_camera_fb_get()` trả `NULL`.

Định dạng dòng: `#B1,KEY=value,...`, để lọc bằng `grep "^#B1"`.

### 4.5. Commit D (mở rộng có ghi rõ): xem ảnh qua mạng LAN

Bảng 3.10 của báo cáo yêu cầu ở B3 "xuất được ảnh JPEG trên mạng nội bộ". Ví dụ chụp ảnh gốc không có mạng, nên phần này là **phần thêm vào**, được ghi rõ như vậy trong `UPSTREAM.md`:

- Kết nối Wi-Fi station. Lấy mã từ ví dụ `examples/wifi/getting_started/station` của ESP-IDF v5.5.1.
- Thêm `esp_http_server` với handler `GET /capture` trả ảnh JPEG. Lấy theo đoạn "JPEG HTTP Capture" trong README của `esp32-camera`.
- SSID và mật khẩu lấy từ `secrets.h` (D08). Tệp này nằm trong `.gitignore` giống như ở firmware chính.

### 4.6. Đo và ghi `data/p1/baseline.md`

Điền bảng sau. Mỗi số ghi cả đơn vị, và ghi rõ là đo ở commit C hay commit D.

| Chỉ số | Commit C (chỉ camera) | Commit D (camera + Wi-Fi + HTTP) |
|---|---|---|
| Kích thước firmware (`idf.py size`: Total image size) | | |
| DRAM tĩnh đã dùng (`idf.py size`: DRAM .data + .bss) | | |
| Heap nội trống lúc boot / sau `camera_init` / lúc giữ frame | | |
| Khối nội lớn nhất lúc giữ frame | | |
| PSRAM trống lúc boot / sau `camera_init` / lúc giữ frame | | |
| Cấu hình camera của ví dụ (`frame_size`, `jpeg_quality`, `fb_count`, `fb_location`, `grab_mode`) | | |
| Thời gian `esp_camera_fb_get()` qua 20 lần (nhỏ nhất / trung bình / lớn nhất) | | |
| `fb->len` qua 20 lần (nhỏ nhất / trung bình / lớn nhất) | | |
| Số lần `fb_get` trả NULL trong 10 phút | | |
| Số lần reset ngoài ý muốn trong 10 phút | | |
| `curl` `GET /capture` qua 20 lần: `time_total` (trung bình / p95) | không có | |

## 5. Test cần viết

Phase này không có test tự động. Ví dụ gốc không phải mã của đồ án. Bằng chứng là log và bảng số liệu.

Có một script nhỏ đo `GET /capture` (chỉ là lệnh shell, ghi vào `data/p1/curl.log`):

```bash
for i in $(seq 20); do curl -s -o /dev/null -w "%{time_total}\n" http://<ip-esp32>/capture; done | tee data/p1/curl.log
```

## 6. Tiêu chí nghiệm thu

- [ ] Commit A giống hệt bản gốc: `diff -r ~/esp/esp32-camera/examples/<tên ví dụ> baseline_b3` (chạy trên checkout của commit A) không có khác biệt.
- [ ] `UPSTREAM.md` có URL, mã commit, và mọi thay đổi của commit B, C, D kèm lý do.
- [ ] Log khởi động cho thấy PSRAM được nhận (dòng có `PSRAM` hoặc `SPI SRAM` kèm dung lượng).
- [ ] 20 lần chụp liên tiếp đều trả frame khác NULL, và `fb->len` > 0.
- [ ] Chạy 10 phút với commit C: 0 lần reset ngoài ý muốn. Lọc log bằng `grep -c "rst:"`: chỉ được có lần boot đầu tiên.
- [ ] Với commit D: `curl -o a.jpg http://<ip>/capture` cho tệp mà lệnh `file a.jpg` báo `JPEG image data` với kích thước khớp `frame_size`.
- [ ] Mọi ô trong `data/p1/baseline.md` đều đã điền.
- [ ] Nhánh `baseline-b3` đã được commit đầy đủ, và **không** gộp vào `main`.

## 7. Lệnh xác minh

```bash
. ~/esp/esp-idf/export.sh
cd baseline_b3 && idf.py set-target esp32 && idf.py build && idf.py size | tee ../data/p1/size_C.txt
idf.py -p /dev/ttyUSB0 flash
cd .. && python3 tools/capture_serial.py --seconds 600 --out data/p1/run_C_10min.log
grep "^#B1" data/p1/run_C_10min.log | head
grep -c "rst:" data/p1/run_C_10min.log                     # mong đợi 1
file a.jpg                                                  # sau commit D
```

## 8. Việc làm tay trên phần cứng

### 8.1. Lắp camera

1. **Rút nguồn.**
2. Trên ESP32-CAM, lật nắp khóa màu đen của đầu cắm FPC lên, nhẹ tay, khoảng 90°.
3. Cắm cáp của OV2640 vào, mặt có tiếp điểm kim loại hướng **xuống** phía board. Đẩy cáp vào hết, thẳng hàng.
4. Ấn nắp khóa xuống. Kéo nhẹ cáp: cáp không được tuột ra.
5. Tháo miếng phim bảo vệ trên ống kính (nếu có).

### 8.2. Nguồn

Camera và Wi-Fi chạy cùng lúc thì dòng tiêu thụ có thể vọt lên 350–500 mA, nguồn 5 V của mạch USB-TTL thường không đủ.

1. Dùng nguồn **5 V ≥ 1 A** riêng (adapter, hoặc module hạ áp) nối vào chân 5V và GND của ESP32-CAM.
2. Hàn hoặc cắm **tụ 100 µF** giữa 5V và GND, đặt càng sát board càng tốt. Chân dài (+) nối 5V.
3. **GND của nguồn, của ESP32-CAM và của USB-TTL phải nối chung.** Khi đã có nguồn riêng thì không nối chân 5V của USB-TTL.
4. Nếu log hiện `Brownout detector was triggered` thì nguồn chưa đủ: kiểm tra lại các bước trên.

### 8.3. Wi-Fi (cho commit D)

1. ESP32 chỉ dùng được Wi-Fi **2.4 GHz**. Nếu router phát cả 2.4 và 5 GHz chung một tên, nên tạo một SSID 2.4 GHz riêng.
2. Điền SSID và mật khẩu vào `baseline_b3/main/secrets.h` (không commit).
3. Sau khi nạp, đọc log để lấy IP của ESP32 (dòng có `got ip:`).
4. Máy tính phải ở cùng mạng với ESP32. Mở `http://<ip>/capture` trong trình duyệt: phải thấy ảnh.

### 8.4. Chạy đo 10 phút

1. Đặt board cố định, camera hướng vào một cảnh có đủ sáng.
2. Nạp commit C. Chạy `capture_serial.py --seconds 600`.
3. Trong 10 phút đó không chạm vào board.
4. Lặp lại với commit D. Trong lúc chạy, dùng lệnh `curl` ở mục 5 để đo.
