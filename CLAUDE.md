# CLAUDE.md

## Sản phẩm

Hệ thống giám sát và cảnh báo vật cản trên ESP32-CAM (AI-Thinker), ESP-IDF v5.5.1, chạy trên Ubuntu.
Cảm biến siêu âm HC-SR04P đo khoảng cách, bộ lọc và FSM quyết định mức cảnh báo, bật LED và còi.
Khi có cảnh báo thì gửi khung `$ALRT` qua UART và chụp ảnh OV2640 gửi qua HTTP về PC (`tools/`).

## Người dùng

Tôi là người mới và làm dự án một mình. Mỗi khi cần tôi làm tay (cắm dây, nhấn RST, nối GPIO0,
cài gói, chạy lệnh cần quyền, đo bằng thước...):
- Giải thích ngắn gọn **vì sao** cần làm việc đó.
- Ghi **từng bước một**, đánh số, mỗi bước một thao tác, kèm kết quả mong đợi (tôi sẽ thấy gì).
- Nói rõ phải làm gì nếu kết quả khác với mong đợi.
- Mỗi lần chỉ đưa một nhóm bước, đợi tôi báo kết quả rồi mới đưa nhóm tiếp theo.

## Tài liệu

Khi tài liệu mâu thuẫn nhau, tài liệu đứng trước thắng:
1. [docs/decisions.md](docs/decisions.md): các quyết định D01–D19.
2. [docs/spec.md](docs/spec.md): yêu cầu, pin map, hằng số, giao diện hàm.
3. [docs/fsm.md](docs/fsm.md): máy trạng thái, LED, còi, lỗi cảm biến.
4. [docs/uart-protocol.md](docs/uart-protocol.md): khung tin `$ALRT`.
5. [docs/overview.md](docs/overview.md): bảng phase P0–P8, thứ tự làm và trạng thái. Chi tiết từng phase ở `docs/phases/phase-0N.md`.

## Lệnh

Trước mọi lệnh `idf.py`, trong mỗi terminal mới: `. ~/esp/esp-idf/export.sh`.
`[PORT]` thường là `/dev/ttyUSB0` (D15). Mỗi lúc chỉ một chương trình được mở cổng.

| Việc | Lệnh | Có từ |
|---|---|---|
| Build firmware | `cd firmware_esp32_cam && idf.py build` | sẽ có từ P0 |
| Nạp lên board | `cd firmware_esp32_cam && idf.py -p [PORT] flash` (GPIO0 nối GND, nhấn RST; nạp xong rút GPIO0, nhấn RST) | sẽ có từ P0 |
| Xem log trực tiếp | `idf.py -p [PORT] monitor` (thoát bằng Ctrl+]) | sẽ có từ P0 |
| Ghi log ra tệp | `python3 tools/capture_serial.py --port [PORT] --seconds N --out data/<tên>.log` | sẽ có từ P0 |
| Test C trên PC | `cmake -S tests/host -B build/host && cmake --build build/host && ctest --test-dir build/host --output-on-failure` | sẽ có từ P0 |
| pytest | `. tools/.venv/bin/activate && pytest tools/tests -q` | sẽ có từ P0 |

## Quy tắc code C

- Dùng kiểu trong `<stdint.h>` và `<stdbool.h>` (`uint8_t`, `int32_t`, `bool`...). Không dùng
  `int`, `long`, `short`, `char` cho số, trừ chỗ API ESP-IDF bắt buộc (có chú thích tại chỗ). (M1)
- Không có magic number: mọi hằng số (chân GPIO, ngưỡng, thời gian, kích thước bộ đệm, baud...)
  nằm trong `app_config.h` (thông tin Wi-Fi/PC trong `secrets.h`), có đơn vị trong tên hoặc chú thích.
  Số khác 0 và 1 trong `main/*.c` phải có lý do được chú thích. (M9)
- Kiểm tra con trỏ NULL ở đầu mọi hàm công khai nhận con trỏ. Kiểm tra giá trị trả về của mọi hàm
  có thể lỗi (`esp_err_t`, `snprintf`, `xQueueSend`...) và xử lý hoặc ghi log lỗi.
  `ESP_ERROR_CHECK` chỉ dùng trong `app_main` cho lỗi không cứu được. (M2)
- Không đệ quy.
- Không `malloc`/`free` trong task. Cấp phát lúc khởi tạo hoặc dùng bộ đệm `static`.
  (Buffer khung ảnh do driver `esp32-camera` quản lý: luôn trả lại bằng `esp_camera_fb_return()`.)
- Mọi `switch` có nhánh `default`, kể cả khi đã liệt kê đủ giá trị enum.
- Mọi vòng chờ (đợi chân ECHO, đợi hàng đợi, đợi Wi-Fi, thử lại) đều có timeout hoặc số lần thử tối đa
  (ví dụ `ECHO_TIMEOUT_US`; `xQueueReceive` dùng 1000 ms, không dùng `portMAX_DELAY`, spec mục 5.5). (M6)
- Chú thích Ganssle (M8, mẫu ở `docs/phases/phase-07.md` mục 4.3): đầu **mọi** tệp có `@file`, `@brief`,
  `@details`; trước **mọi** hàm có `@brief`, `@param[in]`/`@param[out]`, `@return`, và `@pre` nếu có ràng buộc.
- Module `filter`, `fsm` và phần đóng gói khung `$ALRT` (`alrt_frame`) là C thuần: không include
  và không gọi ESP-IDF/FreeRTOS, để biên dịch và test được trên PC. (M12)
- Build sạch với `-Wall -Wextra`: 0 cảnh báo từ mã của dự án. (M10)
- Danh sách đầy đủ M1–M12: `docs/spec.md` mục 6.

## Quy tắc làm việc

- Chỉ làm trong phạm vi phase được giao. Thấy việc khác cần làm (lỗi, cải tiến, ý tưởng) thì ghi
  vào `docs/backlog.md` (tạo nếu chưa có), không tự làm.
- Trước khi báo "xong": chạy build và các test liên quan, rồi dán output (hoặc phần cuối có kết quả)
  vào câu trả lời. Không báo xong nếu chưa chạy được; nói rõ bước nào chưa chạy và vì sao.
- Không tự thay đổi pin map, ngưỡng, hằng số thời gian hay giao thức UART/HTTP. Nếu thấy cần đổi,
  dừng lại và hỏi tôi; nếu tôi đồng ý thì cập nhật `decisions.md`/`spec.md` trước rồi mới sửa code.
- Không thêm cờ tắt cảnh báo biên dịch (`-Wno-...`, `#pragma GCC diagnostic`...), sửa mã thay vào đó.
- Không tắt brownout detector.
- Không commit `firmware_esp32_cam/main/secrets.h` (đã có trong `.gitignore`). Chỉ commit
  `secrets.example.h`.
- Khi xong một phase (hoặc chuyển trạng thái), cập nhật cột **Trạng thái** trong `docs/overview.md`
  (`Chưa bắt đầu` / `Đang làm` / `Chờ nghiệm thu` / `Xong`) và commit cùng phase đó.
