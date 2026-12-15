# P7. Chuẩn hóa MISRA-C và Ganssle

| | |
|---|---|
| Nhánh | `feat/misra` |
| Độ khó | Vừa |
| Cần xong trước | P6 |
| Kết quả | Mã trong `firmware_esp32_cam/main/` qua cppcheck có addon MISRA, build sạch với `-Wall -Wextra -Werror`, đạt mọi quy tắc M1–M12. Mọi ngoại lệ đều được ghi lại kèm lý do. |

## 1. Mục tiêu

- Chạy được `cppcheck --addon=misra` trên mã của đồ án, bằng một lệnh duy nhất.
- Kết quả: **0** phát hiện, trừ những ngoại lệ đã ghi trong `docs/misra-deviations.md`.
- `-Wall -Wextra -Werror` cho component `main` và cho test trên PC.
- Có script tự kiểm tra các quy tắc tự động hóa được trong M1–M12 (`spec.md` mục 6).
- Mỗi tệp và mỗi hàm có khối chú thích theo Ganssle (M8).
- **Không đổi hành vi:** chạy lại toàn bộ test và một phần kiểm tra trên phần cứng để chứng minh.

## 2. Không làm trong phase này

- Không thêm tính năng. Không đổi giao thức, FSM hay hằng số, trừ khi một quy tắc bắt buộc phải đổi. Nếu phải đổi thì ghi lại và cập nhật spec.
- Không chạy MISRA trên mã của ESP-IDF, `esp32-camera` hay `baseline_b3/`.
- Không mua bộ luật MISRA. cppcheck chỉ in số hiệu quy tắc nếu không có tệp nội dung luật. Như vậy là đủ để làm việc.

## 3. File cần tạo hoặc sửa

| File | Nội dung |
|---|---|
| `firmware_esp32_cam/main/CMakeLists.txt` | `target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Werror)` |
| `tools/run_cppcheck.sh` | Hai lần chạy, xem mục 4.1. Mã thoát khác 0 khi có phát hiện. |
| `tools/check_rules.sh` | Kiểm tra tự động M1, M5, M7, M9 (gần đúng), M11, M12, NFR7. In `PASS`/`FAIL` từng mục. |
| `docs/misra-deviations.md` | Bảng ngoại lệ: mã quy tắc, tệp:dòng, lý do, cách giảm rủi ro, cách đánh dấu trong mã |
| Mọi tệp `.c`/`.h` trong `firmware_esp32_cam/main/` | Sửa theo các phát hiện. Thêm khối chú thích Ganssle. |
| `docs/spec.md` | Chỉ sửa nếu một quy tắc làm đổi giao diện hàm |

## 4. Công việc cụ thể

### 4.1. `tools/run_cppcheck.sh`

1. **Lần 1, module thuần C** (`filter.c`, `fsm.c`, `alrt_frame.c`): **không được có ngoại lệ nào.**
   ```bash
   cppcheck --std=c11 --addon=misra --enable=warning,style,performance,portability \
            --inline-suppr --error-exitcode=1 -I firmware_esp32_cam/main \
            firmware_esp32_cam/main/filter.c firmware_esp32_cam/main/fsm.c firmware_esp32_cam/main/alrt_frame.c
   ```
2. **Lần 2, toàn bộ `main/`**, dùng `compile_commands.json` do `idf.py build` sinh ra, để cppcheck thấy đúng các include của ESP-IDF:
   ```bash
   cppcheck --project=firmware_esp32_cam/build/compile_commands.json \
            --file-filter='*firmware_esp32_cam/main/*' --addon=misra \
            --enable=warning,style --inline-suppr --suppress=missingIncludeSystem \
            --error-exitcode=1
   ```
3. Ghi phiên bản cppcheck (`cppcheck --version`) vào đầu `misra-deviations.md`, vì kết quả có thể khác giữa các phiên bản.

### 4.2. Sửa theo phát hiện

Xử lý theo thứ tự ưu tiên:

1. **Các quy tắc bắt buộc (mandatory/required) có trong M1–M12:** kiểu dữ liệu, giá trị trả về, `default`, không đệ quy, không cấp phát động. Phải sửa hết.
2. **Phát hiện ở module thuần C:** phải sửa hết.
3. **Phát hiện do API của ESP-IDF gây ra**, ví dụ ép kiểu `fb->buf` sang `const char *` cho `esp_http_client_set_post_field()`, hay các macro `ESP_LOGx`:
   - ghi vào `misra-deviations.md`;
   - đánh dấu ngay tại dòng đó bằng `// cppcheck-suppress misra-c2012-X.Y` kèm chú thích lý do.
4. **Quy tắc khuyến nghị (advisory):** sửa nếu sửa đơn giản. Không thì ghi ngoại lệ.

Mỗi lần sửa xong một nhóm, chạy lại `ctest`, để chắc rằng việc chuẩn hóa không làm đổi logic.

### 4.3. Chú thích Ganssle (M8)

Mỗi tệp bắt đầu bằng khối:

```c
/**
 * @file    fsm.c
 * @brief   Máy trạng thái cảnh báo 4 trạng thái (docs/fsm.md).
 * @details Thuần C, không gọi ESP-IDF. Mọi trạng thái là biến static.
 */
```

Mỗi hàm có `@brief`, `@param[in]`/`@param[out]`, `@return`, và `@pre` (ràng buộc) nếu có.

### 4.4. `tools/check_rules.sh`

| Mục | Cách kiểm tra |
|---|---|
| M1 | `grep -nwE "(unsigned[[:space:]]+)?(int\|long\|short)"` trên `main/*.[ch]`. Mỗi dòng tìm được phải có chú thích `/* M1: API */` trên cùng dòng. |
| M5 | Trong từng tệp, số `switch` bằng số `default:` |
| M7 | Mỗi `X.c` (trừ `main.c`) có `X.h` cùng tên |
| M9 | Liệt kê các số có từ 2 chữ số trở lên trong `main/*.c`, trừ trong chú thích và trong `app_config.h`. Danh sách phải rỗng, hoặc mỗi dòng có chú thích `/* M9: ... */`. |
| M11 / NFR8 | `git ls-files` không có `secrets.h` |
| M12 | `gcc -fsyntax-only` 3 module thuần C (như P2) |
| NFR7 | Không có `malloc`, `calloc`, `realloc`, `free` trong `main/*.c` |

## 5. Test cần viết

- Không thêm test chức năng. Ở phase này, `run_cppcheck.sh` và `check_rules.sh` **chính là** test.
- Mọi test cũ (`ctest`, `pytest`) phải vẫn qua **sau mỗi commit sửa**.

## 6. Tiêu chí nghiệm thu

- [ ] `tools/run_cppcheck.sh` có mã thoát 0. Lần 1 có 0 phát hiện và 0 lần `cppcheck-suppress` trong 3 module thuần C.
- [ ] Mỗi `cppcheck-suppress` trong mã có một dòng tương ứng trong `misra-deviations.md`, và ngược lại. Đếm hai bên phải bằng nhau.
- [ ] `tools/check_rules.sh`: tất cả `PASS`.
- [ ] `idf.py fullclean && idf.py build` thành công với `-Werror`.
- [ ] `ctest` và `pytest` qua.
- [ ] Mỗi hàm ở `spec.md` mục 5.1 có `@brief`, `@param`, `@return`.
- [ ] **Hồi quy trên phần cứng:** chạy lại FR31 (a) của P4 (3 vị trí), một chu trình ALERT có ảnh của P5, và bài thử lỗi cảm biến của P6 (mục 8.5). Kết quả như trước khi chuẩn hóa.

## 7. Lệnh xác minh

```bash
. ~/esp/esp-idf/export.sh
cd firmware_esp32_cam && idf.py fullclean && idf.py build && cd ..
bash tools/run_cppcheck.sh; echo "cppcheck exit=$?"
bash tools/check_rules.sh
grep -rc "cppcheck-suppress" firmware_esp32_cam/main | awk -F: '{s+=$2} END {print s}'   # so với số dòng trong bảng ngoại lệ
cmake -S tests/host -B build/host && cmake --build build/host && ctest --test-dir build/host --output-on-failure
. tools/.venv/bin/activate && pytest tools/tests -q
```

## 8. Việc làm tay trên phần cứng

Chỉ có kiểm tra hồi quy, mất khoảng 15 phút:

1. Nạp bản build demo vừa build với `-Werror`.
2. **LED và còi** (như P4 mục 8.4): đặt vật ở 200, 120, 50 cm, quan sát hoặc ghi âm. So với kết quả đã ghi ở `data/p4/results.md`.
3. **Ảnh** (như P5 mục 8.3): chạy `http_server.py`, đưa vật vào 50 cm, thấy ảnh mới trên Web UI.
4. **Lỗi cảm biến** (như P6 mục 8.5): rút dây Echo, LED nháy nhanh trong khoảng 0.6 s. Cắm lại thì LED trở về bình thường.
5. Ghi "đạt" hoặc "không đạt" cho từng mục vào `data/p7/regression.md`.
