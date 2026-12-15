# Backlog

Việc phát hiện trong lúc làm nhưng nằm ngoài phạm vi phase đang làm. Không tự làm, chỉ ghi lại.

| # | Thấy ở | Việc | Ghi chú |
|---|---|---|---|
| 1 | P0 | Bảng phase (`overview.md`) và `phase-00.md` ghi nhánh P0 là `main`, nhưng P0 thực tế làm trên `feat/scaffold` rồi `merge --no-ff` vào `main` (đã thống nhất 2026-12-15). | Cân nhắc sửa cột "Nhánh" của P0 cho khớp. |
| 2 | P0 | Bảng phase ghi phần cứng P0 là "ESP32-CAM, USB-TTL"; thực tế dùng đế ESP32-CAM-MB (tự vào chế độ nạp, không cần dây GPIO0). Lệnh "Nạp lên board" trong `CLAUDE.md` và `overview.md` mục 5 chỉ tả cách dùng USB-TTL rời. | Cân nhắc thêm ghi chú cho đế MB. |
| 3 | P0 review | `tests/host/test_util.h`, macro `TEST_SUMMARY()`: in bằng `unsigned long`/`%lu` mà không có chú thích, vi phạm M1. | Đổi sang `PRIu32` (`<inttypes.h>`). Macro `TEST_ASSERT_EQ_U` đã đổi sang `PRIu64` khi sửa lỗi cắt bit. |
| 4 | P0 review | `tests/host/test_smoke.c:32`: gọi `TEST_SUMMARY()` giữa ca test in ra dòng `4 checks, 1 failures` ở giữa output, dễ tưởng test hỏng. `g_test_checks` cũng không được trả về giá trị cũ. | Có thể tách phần tính mã thoát ra khỏi phần in, hoặc trả lại cả `g_test_checks`. |
| 5 | P0 review | `tests/host/test_smoke.c:38`: mã thoát chỉ được kiểm tra bên trong chương trình. Chưa có ca nào để ctest thấy chương trình thật sự thoát khác 0 khi có lỗi. | Thêm một test nhỏ đăng ký với `WILL_FAIL TRUE`. |
| 6 | P0 review | `firmware_esp32_cam/main/main.c:8`: `#include "esp_system.h"` không cần (trong IDF v5, `esp_get_idf_version()` khai báo ở `esp_idf_version.h`). | Bỏ dòng include. |
| 7 | P0 review | `firmware_esp32_cam/main/secrets.h:2`: `@file` ghi `secrets.example.h` (do chép nguyên tệp mẫu). | Tệp này không commit; sửa tay ở máy. |
| 8 | P0 review | `firmware_esp32_cam/main/main.c:16`: chú thích của `app_main` không có `@details`. Không bắt buộc theo CLAUDE.md. | Tùy chọn, xem lại ở P7. |
| 9 | P0 review | `TEST_ASSERT_EQ_U` đổi mọi giá trị về `uint64_t`, nên so `-1` với `UINT64_MAX` vẫn qua. Chưa có macro so sánh số có dấu. | Thêm `TEST_ASSERT_EQ_I` (`int64_t`) khi P2 cần so số âm. |
