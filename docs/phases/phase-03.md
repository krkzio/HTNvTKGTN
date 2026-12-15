# P3. Khung `$ALRT`, `serial_logger.py` và bộ khung mẫu dùng chung

| | |
|---|---|
| Nhánh | `feat/comm-uart-http` (`alrt_frame`, `comm_uart`, bộ khung mẫu, test C), gộp vào `main`, rồi `feat/pc-monitor` (`alrt.py`, `serial_logger.py`, pytest) |
| Độ khó | Vừa |
| Cần xong trước | P2 (cần `event_t` trong `fsm.h`) |
| Kết quả | Phía firmware dựng khung và phía PC đọc khung theo **cùng một** bộ khung mẫu. Có bằng chứng hai bên khớp nhau. |

## 1. Mục tiêu

- Firmware dựng được khung `$ALRT` đúng `uart-protocol.md`: `alrt_format()` thuần C, cùng `comm_uart_send_alert()`.
- PC đọc, kiểm tra và ghi CSV: `tools/alrt.py` (hàm parse) và `tools/serial_logger.py`.
- Có **một** tệp khung mẫu `tests/vectors/alrt_frames.txt`, dùng cho cả test C (firmware dựng ra đúng khung) và pytest (PC đọc đúng khung). Nếu một bên đổi mà bên kia không đổi theo, test sẽ hỏng ngay.

## 2. Không làm trong phase này

- Không gửi khung từ FSM thật. Việc nối `fsm` → UART làm ở P4.
- Không làm HTTP, camera, `http_server.py` (P5).
- Không làm `metrics.py` và các dòng `#M`/`#H`/`#P` (chỉ viết sẵn hàm in `#M` nếu tiện, phần đo thật làm ở P4–P6).

## 3. File cần tạo hoặc sửa

| File | Nhánh | Nội dung |
|---|---|---|
| `tests/vectors/alrt_frames.txt` | `feat/comm-uart-http` | Mục 4.1 |
| `firmware_esp32_cam/main/alrt_frame.h` / `.c` | `feat/comm-uart-http` | `alrt_format()` (`spec.md` mục 5.1). Thuần C. |
| `firmware_esp32_cam/main/comm_uart.h` / `.c` | `feat/comm-uart-http` | `comm_uart_init()`, `comm_uart_send_alert()`, khung sẵn cho `comm_uart_send_measure()` |
| `firmware_esp32_cam/main/app_config.h` | `feat/comm-uart-http` | Thêm `APP_LOG_LEVEL` (`ESP_LOG_INFO` khi phát triển, `ESP_LOG_WARN` khi đo hoặc demo, D04). Thêm cả vào `spec.md` mục 4.1. |
| `tests/host/test_alrt_frame.c` | `feat/comm-uart-http` | Đọc `alrt_frames.txt`, mục 5.1 |
| `tests/host/CMakeLists.txt` | `feat/comm-uart-http` | Target `test_alrt_frame`, truyền đường dẫn tệp mẫu bằng `-DVECTORS_DIR="..."` |
| `tools/alrt.py` | `feat/pc-monitor` | Hàm `checksum()`, `build()`, `parse()`, viết lại từ `uart-protocol.md` mục 5 nhưng **trả mã kết quả** (mục 4.3) thay cho chuỗi |
| `tools/serial_logger.py` | `feat/pc-monitor` | Mục 4.4 |
| `tools/tests/test_alrt.py`, `tools/tests/test_serial_logger.py` | `feat/pc-monitor` | Mục 5.2 |

## 4. Công việc cụ thể

### 4.1. Bộ khung mẫu `tests/vectors/alrt_frames.txt`

Mỗi dòng có dạng `mã_mong_đợi|ts|dist|lvl|cam|khung`. Dùng dấu `|` làm phân cách vì trong khung đã có dấu phẩy. Dòng bắt đầu bằng `#` là chú thích. Với khung sai, các cột `ts..cam` để trống.

Phải có ít nhất các dòng sau:

| Mã | Khung | Nguồn |
|---|---|---|
| `OK` | 5 khung đúng ở `uart-protocol.md` mục 6 (khung 1–4) | |
| `OK_FAULT` | `$ALRT,TS=42100,DIST=0,LVL=0,CAM=0*18` | Khung 5 |
| `ERR_CHECKSUM` | Khung sai 1 ở mục 7 | |
| `ERR_CAM_LVL` | Khung sai 2 ở mục 7 | |
| `ERR_SYNTAX` | Khung sai 3 ở mục 7 | |
| `ERR_RANGE` | `LVL=3` | Mục 7, bảng phụ |
| `ERR_TS` | TS = 4294967296 với checksum đúng | |
| `ERR_DIST` | `DIST=401` và `DIST=1`, cả hai với checksum đúng | Mới |
| `ERR_FAULT_FIELDS` | `DIST=0,LVL=1` với checksum đúng | Mới |
| `ERR_LEN` | Một dòng bắt đầu bằng `$ALRT,`, dài 65 byte tính cả `\r\n` | Mới |
| `OK` | Khung 1 với checksum viết chữ thường (`*1e`) | Mục 7, bảng phụ |

**Checksum của các khung mới phải tính bằng `tools/alrt.py`**, không tính nhẩm. Ghi lệnh đã dùng vào phần chú thích ở đầu tệp.

### 4.2. Firmware: `alrt_frame.c` và `comm_uart.c`

1. `alrt_format()`:
   - `snprintf()` phần thân `ALRT,TS=%lu,DIST=%u,LVL=%u,CAM=%u` (ép kiểu đúng với chuỗi định dạng).
   - Tính XOR, nối thêm `*%02X\n`.
   - Kiểm tra tổng độ dài sau khi console đổi `\n` thành `\r\n` (tức là độ dài + 1) không vượt `ALRT_MAX_LEN`.
   - Khi `ev->dist_cm == DIST_FAULT_CM`, bắt buộc `LVL=0,CAM=0`.
2. `comm_uart_init()`:
   - Cài driver UART0 với `UART_BAUD_RATE`, 8N1.
   - Chuyển console (VFS) sang dùng driver, để `printf` không chặn ngắt: `uart_vfs_dev_use_driver(UART_NUM_0)`, khai báo trong `driver/uart_vfs.h` (component `esp_driver_uart`). Phải gọi sau `uart_driver_install()`. Không dùng `esp_vfs_dev_uart_use_driver()` vì hàm này đã deprecated trong v5.5.1.
   - `esp_log_level_set("*", APP_LOG_LEVEL)`.
3. `comm_uart_send_alert()`: gọi `alrt_format()` vào bộ đệm `static char s_buf[ALRT_MAX_LEN + 1U]`, rồi `fputs(s_buf, stdout)` và `fflush(stdout)`.

### 4.3. `tools/alrt.py`

`parse(line) -> (code, frame_or_None)`. Các mã kết quả, kiểm tra theo đúng thứ tự này:

| Thứ tự | Mã | Khi nào |
|---|---|---|
| 1 | `ERR_LEN` | Dòng (tính cả `\r\n`) dài hơn 64 byte |
| 2 | `ERR_SYNTAX` | Không khớp mẫu cú pháp |
| 3 | `ERR_CHECKSUM` | Sai checksum |
| 4 | `ERR_TS` | TS vượt `uint32_t` |
| 5 | `ERR_RANGE` | LVL hoặc CAM ngoài miền |
| 6 | `ERR_FAULT_FIELDS` | `DIST=0` mà LVL hoặc CAM khác 0 |
| 7 | `ERR_DIST` | DIST khác 0 và nằm ngoài [2, 400] |
| 8 | `ERR_CAM_LVL` | `CAM=1` mà LVL khác 2 |
| | `OK` | Khung đúng |
| | `OK_FAULT` | Khung đúng, báo lỗi cảm biến |

`frame` là một `NamedTuple` gồm `ts`, `dist`, `lvl`, `cam`, `sensor_fault`.

### 4.4. `tools/serial_logger.py`

| Tham số | Ý nghĩa |
|---|---|
| `--port` (mặc định `/dev/ttyUSB0`) hoặc `--replay <tệp log>` | Đọc trực tiếp từ cổng, hoặc đọc lại một tệp ghi bằng `capture_serial.py` |
| `--csv <tệp>` | Mặc định `data/alrt_YYYYmmdd_HHMMSS.csv` |
| `--seconds N` | Chỉ dùng với `--port`. Không có thì chạy tới khi nhấn Ctrl+C. |

Cách làm:
- Bỏ qua dòng không bắt đầu bằng `$ALRT,`.
- Khung đúng thì ghi CSV với các cột `pc_time,ts,dist,lvl,cam,sensor_fault`. Với `--replay`, cột `pc_time` để trống.
- Khung sai thì ghi ra stderr theo dạng `BAD <mã> <dòng>`.
- TS nhỏ hơn TS của khung trước thì ghi ra stderr: `REBOOT` (D18).
- Khi kết thúc, in tóm tắt: số khung đúng, số khung sai theo từng mã, tỷ lệ khung hợp lệ (FR221 a).
- Mở cổng giống `capture_serial.py` (đặt DTR và RTS bằng `False` trước khi mở).

## 5. Test cần viết

### 5.1. `test_alrt_frame.c` (ctest)

- Với mỗi dòng `OK` hoặc `OK_FAULT` trong `alrt_frames.txt` (trừ dòng có checksum chữ thường): dựng `event_t` từ các cột, gọi `alrt_format()`, so kết quả với `khung + "\n"`.
- `buf_len` quá nhỏ thì trả 0 và không ghi tràn. Kiểm tra bằng byte canh ở cuối bộ đệm.
- `ev == NULL` hoặc `buf == NULL` thì trả 0.
- Khung dài nhất (`TS = 4294967295`, `DIST = 400`) vẫn nằm trong `ALRT_MAX_LEN`.

### 5.2. pytest

| Test | Kiểm tra |
|---|---|
| `test_vectors_parse` | Với **mọi** dòng của `alrt_frames.txt`, `parse(khung)[0]` bằng mã mong đợi. Dòng `OK` có các trường khớp các cột. |
| `test_build_roundtrip` | `parse(build(...))` trả `OK` với các giá trị ngẫu nhiên hợp lệ (500 lần, `random.seed(1)`) |
| `test_crlf_and_lf` | Khung kết thúc bằng `\r\n` hoặc `\n` đều đọc được. `\r\r\n` cũng đọc được (đề phòng lỗi ở D04). |
| `test_logger_replay` | Tạo tệp log gồm 5 khung đúng, 3 khung sai (mục 6–7 của `uart-protocol.md`) xen với log ESP-IDF và dòng `#M`. Kết quả: CSV có đúng 5 dòng (dòng 5 có `sensor_fault=1`), stderr có 3 dòng `BAD`, tỷ lệ in ra là 62.5 % (FR32 a). |
| `test_logger_reboot` | TS giảm thì có `REBOOT` ở stderr |
| `test_logger_port_pty` | Như test pty ở P0: ghi khung vào pty, có dòng CSV với `pc_time` khác rỗng |

## 6. Tiêu chí nghiệm thu

- [ ] `alrt_frames.txt` có đủ các mã ở mục 4.1. Mọi checksum được sinh bằng `tools/alrt.py`.
- [ ] `ctest` qua, gồm `test_alrt_frame` và các test của P2.
- [ ] `pytest tools/tests -q` qua.
- [ ] `alrt_frame.c` biên dịch được bằng gcc trên PC (M12). `idf.py build` có 0 cảnh báo từ `main/`.
- [ ] Kiểm tra trên board (mục 8): khung do board gửi được `serial_logger.py` đọc đúng 100 %.
- [ ] `spec.md` mục 4.1 đã có `APP_LOG_LEVEL`.

## 7. Lệnh xác minh

```bash
cmake -S tests/host -B build/host && cmake --build build/host && ctest --test-dir build/host --output-on-failure
. tools/.venv/bin/activate && pytest tools/tests -q
python3 tools/serial_logger.py --replay data/p3/selftest.log --csv /tmp/p3.csv && cat /tmp/p3.csv
```

## 8. Việc làm tay trên phần cứng

Phần này kiểm tra hai bên khớp nhau trên board thật, đặc biệt là việc console đổi `\n` thành `\r\n` (D04).

1. Trên nhánh `feat/comm-uart-http`, sửa tạm `main.c` (**không commit**):
   - gọi `comm_uart_init()`;
   - gửi 5 khung ở `uart-protocol.md` mục 6 bằng `comm_uart_send_alert()`, mỗi khung cách nhau 200 ms;
   - xen giữa đó vài dòng `ESP_LOGW`.
2. Nạp code: nối GPIO0 xuống GND, nhấn RST, chạy `idf.py flash`, rút dây GPIO0.
3. Chạy `python3 tools/capture_serial.py --seconds 10 --out data/p3/selftest.log`, rồi nhấn RST trên board.
4. Chạy `python3 tools/serial_logger.py --replay data/p3/selftest.log`. Phải thấy 5 khung đúng, 0 khung sai.
5. Kiểm tra đuôi dòng:
   - `grep -c $'\r\r' data/p3/selftest.log` phải ra **0**: không có `\r\r\n`.
   - `grep -c '^\$ALRT.*'$'\r''$' data/p3/selftest.log` phải ra **5**: mỗi khung kết thúc đúng bằng `\r\n`.
6. Hoàn tác `main.c` (`git restore firmware_esp32_cam/main/main.c`). Commit tệp `data/p3/selftest.log` làm bằng chứng.
