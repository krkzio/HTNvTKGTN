# P0. Khung repo, công cụ và firmware rỗng

| | |
|---|---|
| Nhánh | `main` |
| Độ khó | Dễ |
| Cần xong trước | Không có |
| Kết quả | Repo có cấu trúc chuẩn. Firmware rỗng build và nạp được. Test C và test Python chạy được trên PC. Có công cụ ghi log cổng nối tiếp. |

## 1. Mục tiêu

Dựng mọi "đường ống" trước khi viết logic: build firmware, nạp, xem log, ghi log ra tệp, chạy test C trên PC, chạy pytest. Sau P0, mỗi phase sau chỉ việc thêm mã vào các chỗ đã có.

## 2. Không làm trong phase này

- Không viết `app_config.h`, `filter`, `fsm` hay bất kỳ driver nào (từ P2 trở đi mới làm).
- Không nối cảm biến, LED, còi. Chỉ cần ESP32-CAM và mạch USB-TTL.
- Chưa bật PSRAM, camera, Wi-Fi.
- Chưa có `serial_logger.py`. `capture_serial.py` chỉ ghi log thô, không phân tích.

## 3. File cần tạo hoặc sửa

| File | Nội dung |
|---|---|
| `.gitignore` | `build/`, `firmware_esp32_cam/build*/`, `firmware_esp32_cam/sdkconfig`, `firmware_esp32_cam/sdkconfig.old`, `firmware_esp32_cam/managed_components/`, `firmware_esp32_cam/main/secrets.h`, `tools/.venv/`, `__pycache__/`, `.pytest_cache/`, `data/**/captures/` |
| `README.md` | Một đoạn giới thiệu, liên kết tới `docs/overview.md`, các lệnh ở `overview.md` mục 5 |
| `firmware_esp32_cam/CMakeLists.txt` | Project ESP-IDF chuẩn: `cmake_minimum_required(VERSION 3.16)`, `include($ENV{IDF_PATH}/tools/cmake/project.cmake)`, `project(firmware_esp32_cam)` |
| `firmware_esp32_cam/sdkconfig.defaults` | `CONFIG_IDF_TARGET="esp32"`, `CONFIG_ESPTOOLPY_FLASHSIZE_4MB=y` |
| `firmware_esp32_cam/main/CMakeLists.txt` | `idf_component_register(SRCS "main.c" INCLUDE_DIRS ".")`. **Kiểm tra `secrets.h`:** nếu chưa có tệp thì `message(FATAL_ERROR "Chép main/secrets.example.h thành main/secrets.h và điền giá trị")`. |
| `firmware_esp32_cam/main/secrets.example.h` | 4 macro ở `spec.md` mục 4.2, có include guard và chú thích Ganssle |
| `firmware_esp32_cam/main/main.c` | `app_main()` chỉ in `ESP_LOGI(TAG, "P0 skeleton ready, IDF %s", esp_get_idf_version())` rồi kết thúc |
| `tests/host/CMakeLists.txt` | `project(host_tests C)`, `enable_testing()`, cờ `-std=c11 -Wall -Wextra -Werror`, một target `test_smoke`, đăng ký bằng `add_test` |
| `tests/host/test_util.h` | Macro kiểm thử tối giản: `TEST_ASSERT(cond)`, `TEST_ASSERT_EQ_U(a, b)`, `TEST_ASSERT_EQ_STR(a, b)`, `RUN_TEST(fn)`, `TEST_SUMMARY()`. Trả mã thoát khác 0 khi có lỗi. |
| `tests/host/test_smoke.c` | 2 ca: một ca luôn đúng, và một ca kiểm tra `TEST_ASSERT` thật sự đếm lỗi |
| `tools/requirements.txt` | `pyserial`, `pytest` (các phase sau thêm `flask`, `matplotlib`) |
| `tools/capture_serial.py` | Xem mục 4.3 |
| `tools/tests/test_capture_serial.py` | Xem mục 5 |

## 4. Công việc cụ thể

### 4.1. Cấu trúc và `.gitignore`

1. Tạo các thư mục và tệp ở mục 3.
2. Chạy `git check-ignore -v firmware_esp32_cam/main/secrets.h`. Lệnh phải in ra dòng tương ứng trong `.gitignore`.

### 4.2. Firmware rỗng

1. Viết `CMakeLists.txt` (cả tệp gốc lẫn `main/`), `sdkconfig.defaults` và `main.c`.
2. Chép `secrets.example.h` thành `secrets.h` (tệp này không commit).
3. Chạy `idf.py set-target esp32`, rồi `idf.py build`.
4. Commit `sdkconfig.defaults`. Không commit `sdkconfig`: tệp này được sinh lại từ `sdkconfig.defaults`.

### 4.3. `tools/capture_serial.py`

Ghi mọi byte nhận được từ cổng nối tiếp ra tệp trong N giây, rồi tự thoát.

| Tham số | Mặc định | Ý nghĩa |
|---|---|---|
| `--port` | `/dev/ttyUSB0` | Cổng nối tiếp. Trên Ubuntu không có "COM", cổng là `/dev/ttyUSB*` hoặc `/dev/ttyACM*` (D15). |
| `--baud` | `115200` | |
| `--seconds` | (bắt buộc, > 0) | Thời gian ghi |
| `--out` | `data/serial_YYYYmmdd_HHMMSS.log` | Tự tạo thư mục cha nếu chưa có |
| `--quiet` | tắt | Khi tắt, in luôn ra màn hình những gì nhận được |

Yêu cầu:
- Ghi **nguyên byte** (chế độ nhị phân), không đổi `\r\n`, để `serial_logger.py` và `metrics.py` đọc lại được đúng như lúc nhận.
- Mở cổng bằng `serial.serial_for_url(port, do_not_open=True)`, đặt `dtr = False` và `rts = False` rồi mới `open()`. Như vậy hạn chế việc mạch có tự reset làm ESP32 khởi động lại khi mở cổng.
- Đọc với `timeout = 0.2` s, để thoát đúng hạn kể cả khi không có dữ liệu.
- Tự thoát sau `--seconds` giây. Ctrl+C cũng thoát sạch: đóng tệp, mã thoát 0.
- Không mở được cổng: in gợi ý ("kiểm tra `ls /dev/ttyUSB*` và nhóm `dialout`") ra stderr, mã thoát 2.
- Khi kết thúc, in một dòng tóm tắt: số byte, số dòng, đường dẫn tệp.

### 4.4. Khung test C trên PC

1. Viết `test_util.h` và `test_smoke.c`.
2. Trong `tests/host/CMakeLists.txt`, khai báo biến `FW_MAIN_DIR` trỏ tới `${CMAKE_CURRENT_SOURCE_DIR}/../../firmware_esp32_cam/main`. Từ P2, các test sẽ biên dịch thẳng `filter.c` và `fsm.c` từ thư mục này.
3. Chạy `cmake -S tests/host -B build/host && cmake --build build/host && ctest --test-dir build/host --output-on-failure`.

### 4.5. Môi trường Python

```bash
python3 -m venv tools/.venv
. tools/.venv/bin/activate
pip install -r tools/requirements.txt
```

## 5. Test cần viết

| Test | Loại | Kiểm tra gì |
|---|---|---|
| `tests/host/test_smoke.c` | C, ctest | Khung test chạy được. Một lỗi cố ý (trong ca thứ hai) làm bộ đếm lỗi tăng. Mã thoát của chương trình phản ánh đúng kết quả. |
| `test_capture_writes_bytes` | pytest | Tạo cặp pty bằng `os.openpty()`. Chạy `capture_serial.py --port <pty> --seconds 1.5 --out <tmp>`. Sau 0.3 s, ghi `b"$ALRT,TS=1*00\r\nhello\r\n"` vào đầu master. Tệp nhận được chứa đúng chuỗi byte đó. |
| `test_capture_exits_on_time` | pytest | Với `--seconds 1`, tiến trình kết thúc trong khoảng 1.0–1.6 s, dù không có dữ liệu. |
| `test_capture_bad_port` | pytest | `--port /dev/ttyNOPE` cho mã thoát 2, và stderr có chữ `dialout`. |
| `test_capture_rejects_bad_seconds` | pytest | `--seconds 0` cho mã thoát khác 0 (lỗi của argparse). |

## 6. Tiêu chí nghiệm thu

- [ ] `idf.py build` thành công, 0 dòng `warning:` từ `main/`.
- [ ] Xóa tạm `secrets.h` thì `idf.py build` dừng lại với đúng thông báo "Chép main/secrets.example.h...". Chép lại thì build được.
- [ ] Nạp lên ESP32-CAM, `idf.py monitor` thấy dòng `P0 skeleton ready, IDF v5.5.1`.
- [ ] `ctest` báo `100% tests passed`.
- [ ] `pytest tools/tests -q` qua cả 4 test.
- [ ] `python3 tools/capture_serial.py --seconds 10` trên board thật tạo được tệp có log khởi động (nhấn RST trong lúc ghi), và thoát trong 10–11 s.
- [ ] `git status` sạch, không có `secrets.h`, `sdkconfig` hay `build/`.

## 7. Lệnh xác minh

```bash
. ~/esp/esp-idf/export.sh
cd firmware_esp32_cam && idf.py set-target esp32 && idf.py build 2>&1 | tee /tmp/p0_build.log
grep -c "warning:" /tmp/p0_build.log                        # mong đợi 0
mv main/secrets.h /tmp/ && idf.py reconfigure; mv /tmp/secrets.h main/   # mong đợi FATAL_ERROR rồi mới chép lại
cd ..
cmake -S tests/host -B build/host && cmake --build build/host && ctest --test-dir build/host --output-on-failure
. tools/.venv/bin/activate && pytest tools/tests -q
git check-ignore -v firmware_esp32_cam/main/secrets.h
git status --short
```

## 8. Việc làm tay trên phần cứng

### 8.1. Cài ESP-IDF v5.5.1 (một lần)

1. Cài các gói cần thiết:
   ```bash
   sudo apt-get update
   sudo apt-get install -y git wget flex bison gperf python3 python3-pip python3-venv \
        cmake ninja-build ccache libffi-dev libssl-dev dfu-util libusb-1.0-0 gcc cppcheck
   ```
2. Tải ESP-IDF đúng phiên bản:
   ```bash
   mkdir -p ~/esp && cd ~/esp
   git clone -b v5.5.1 --recursive https://github.com/espressif/esp-idf.git
   cd esp-idf && ./install.sh esp32
   ```
3. Mỗi lần mở terminal mới thì chạy `. ~/esp/esp-idf/export.sh`. Kiểm tra bằng `idf.py --version`: phải thấy `v5.5.1`.

### 8.2. Cho phép user đọc cổng nối tiếp (một lần)

1. `sudo usermod -aG dialout $USER`
2. **Đăng xuất rồi đăng nhập lại** (hoặc khởi động lại máy). Lệnh `groups` phải có `dialout`.
3. Cắm mạch USB-TTL. Chạy `ls /dev/ttyUSB*`: phải thấy `/dev/ttyUSB0`. Nếu không thấy, chạy `sudo dmesg | tail` để xem tên cổng. Nếu dmesg báo `brltty` chiếm cổng thì gỡ nó: `sudo apt remove brltty`.

### 8.3. Nối ESP32-CAM với mạch USB-TTL

**Rút USB trước khi nối dây.**

| USB-TTL | ESP32-CAM | Ghi chú |
|---|---|---|
| GND | GND | Nối GND trước tiên |
| 5V (hoặc VCC khi đã chọn 5V) | 5V | Nếu mạch có jumper chọn mức logic 3.3 V/5 V thì chọn **3.3 V**, vì chân RX của ESP32 không chịu được 5 V. Lấy nguồn 5 V từ chân 5V/VBUS riêng của mạch. |
| TX | U0R (GPIO3) | Chéo dây: TX nối RX |
| RX | U0T (GPIO1) | |
| | GPIO0 nối GND | Chỉ nối khi nạp code |

Nếu bạn dùng **đế ESP32-CAM-MB** (đế có cổng micro-USB) thì chỉ cần cắm ESP32-CAM vào đế. Đế tự đưa chip vào chế độ nạp, không cần dây GPIO0.

### 8.4. Nạp và xem log

1. Nối GPIO0 xuống GND, nhấn nút RST trên board.
2. `cd firmware_esp32_cam && idf.py -p /dev/ttyUSB0 flash`. Đợi tới khi thấy `Hard resetting via RTS pin...`.
3. **Rút dây GPIO0**, nhấn RST.
4. `idf.py -p /dev/ttyUSB0 monitor`: thấy `P0 skeleton ready`. Thoát bằng **Ctrl+]**.
5. Nếu nạp báo `Failed to connect`: kiểm tra lại GPIO0 đã nối GND chưa, đã nhấn RST chưa, dây TX và RX có bị nối ngược không. Có thể thử nạp chậm hơn bằng `-b 115200`.

### 8.5. Thử `capture_serial.py`

1. Đóng `idf.py monitor`. Mỗi lúc chỉ được một chương trình mở cổng.
2. `python3 tools/capture_serial.py --seconds 10`. Trong 10 s đó, nhấn RST một lần.
3. Mở tệp log vừa tạo: phải thấy log khởi động và dòng `P0 skeleton ready`.
