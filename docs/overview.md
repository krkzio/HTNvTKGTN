# Tổng quan kế hoạch thực hiện

Tài liệu này chia việc làm firmware và phần mềm PC thành 9 phase (P0–P8). Mỗi phase có một file riêng trong [`phases/`](phases/), gồm mục tiêu, việc cần làm, test, tiêu chí nghiệm thu và các bước làm tay trên phần cứng.

**Tài liệu gốc** (khi có mâu thuẫn, tài liệu đứng trước thắng):

1. [`decisions.md`](decisions.md): các quyết định D01–D19.
2. [`spec.md`](spec.md): yêu cầu, pin map, hằng số, giao diện hàm.
3. [`fsm.md`](fsm.md), [`uart-protocol.md`](uart-protocol.md): chi tiết FSM và khung tin.
4. `report.pdf`: báo cáo gốc.

## 1. Bảng phase

Cột **Trạng thái** dùng một trong bốn giá trị: `Chưa bắt đầu`, `Đang làm`, `Chờ nghiệm thu`, `Xong`. Cập nhật cột này mỗi khi chuyển trạng thái, và commit cùng với phase đó.

| Phase | Tên | Nhánh | Độ khó | Cần xong trước | Yêu cầu chính trong spec | Phần cứng cần có | Trạng thái |
|---|---|---|---|---|---|---|---|
| [P0](phases/phase-00.md) | Khung repo, công cụ, firmware rỗng | `main` | Dễ | | NFR4, NFR8 | ESP32-CAM, USB-TTL | Chờ nghiệm thu |
| [P1](phases/phase-01.md) | B3: tái hiện ví dụ `esp32-camera`, số liệu bộ nhớ nền | `baseline-b3` | Vừa | P0 | D12, Bảng 3.10 (B3) | + camera, Wi-Fi | Chưa bắt đầu |
| [P2](phases/phase-02.md) | `app_config.h`, `filter`, `fsm` + test trên PC | `feat/sensor-filter` → `feat/fsm-alert` | Vừa | P0 | FR211, FR212, NFR1, NFR2 | Không | Chưa bắt đầu |
| [P3](phases/phase-03.md) | Khung `$ALRT`, `serial_logger.py`, bộ khung mẫu dùng chung | `feat/comm-uart-http`, `feat/pc-monitor` | Vừa | P2 | FR221, FR32 (phần UART) | Không | Chưa bắt đầu |
| [P4](phases/phase-04.md) | `sensor_drv`, LED/còi, `task_sensor_fsm`, UART thật | `feat/sensor-filter` | Khó | P2, P3 | FR111, FR112, FR31, FR221 | + HC-SR04P, LED, module còi | Chưa bắt đầu |
| [P5](phases/phase-05.md) | `camera_drv`, `comm_http`, hàng đợi, `task_comm_network`, `http_server.py` | `feat/comm-uart-http`, `feat/pc-monitor` | Khó | P4 (P1 để biết camera chạy) | FR121, FR122, FR222, FR32 | + Wi-Fi 2.4 GHz, PC cùng mạng | Chưa bắt đầu |
| [P6](phases/phase-06.md) | Độ bền: TWDT, dự phòng camera, tự nối lại Wi-Fi, rò PSRAM | `feat/robustness` | Khó | P5 | Khởi tạo/dự phòng, NFR3, NFR6, NFR9 | Như P5 | Chưa bắt đầu |
| [P7](phases/phase-07.md) | MISRA-C/Ganssle, cppcheck, `-Wall -Wextra` sạch | `feat/misra` | Vừa | P6 | Mục 6 (M1–M12), NFR4, NFR7 | Như P5 (chạy lại hồi quy) | Chưa bắt đầu |
| [P8](phases/phase-08.md) | Đo và so sánh B3/B4, `metrics.py`, hình cho báo cáo | `main` | Vừa | P1, P7 | NFR1, NFR5, FR222, NFR3 | Như P5 + thước, vật thử | Chưa bắt đầu |

**Thứ tự làm:**

```
P0 ──► P1 (có thể làm song song với P2, P3)
P0 ──► P2 ──► P3 ──► P4 ──► P5 ──► P6 ──► P7 ──► P8
                                  P1 ─────────────┘
```

P2 và P3 không cần phần cứng, nên có thể làm trong lúc chờ linh kiện. P1 cần làm trước P5, để chắc rằng camera và PSRAM hoạt động trước khi viết `camera_drv`.

## 2. Bố cục repo

Chi tiết ở `spec.md` mục 5.

| Thư mục | Nội dung | Tạo ở |
|---|---|---|
| `firmware_esp32_cam/` | Project ESP-IDF của sản phẩm | P0 |
| `baseline_b3/` (chỉ có trên nhánh `baseline-b3`) | Ví dụ gốc của `esp32-camera` | P1 |
| `tests/host/` | Test C chạy trên PC (gcc + CMake + ctest) | P0 |
| `tests/vectors/` | Bộ khung `$ALRT` mẫu, dùng chung cho test C và pytest | P3 |
| `tools/` | Script Python chạy trên PC, cùng thư mục test `tools/tests/` | P0 |
| `data/` | Log và số liệu đo (`data/p1/`, `data/p6/`, `data/p8/`) | P1 |
| `docs/figures/` | Hình cho báo cáo | P8 |

## 3. Quy trình làm một phase (làm một mình, D15)

1. Đổi trạng thái phase thành `Đang làm` trong bảng ở mục 1.
2. Tạo nhánh từ `main` mới nhất:
   ```bash
   git switch main && git pull --ff-only   # bỏ `git pull` nếu chưa có remote
   git switch -c feat/<tên>                # nếu nhánh đã tồn tại từ phase trước: git switch feat/<tên> && git merge main
   ```
3. Làm theo mục "Công việc cụ thể" trong file phase. Commit nhỏ, mỗi commit một việc. Message viết theo dạng `p4: sensor_drv đo Echo có timeout`.
4. Chạy hết các lệnh ở mục "Lệnh xác minh" của phase đó. Làm các bước phần cứng ở mục "Việc làm tay". Ghi kết quả vào `data/pX/` nếu phase yêu cầu.
5. **Tự rà soát** theo checklist ở `spec.md` mục 6 (từ P2 trở đi), rồi đổi trạng thái thành `Chờ nghiệm thu`.
6. Khi mọi tiêu chí nghiệm thu đều đạt:
   ```bash
   git switch main && git merge --no-ff feat/<tên>
   ```
   Đổi trạng thái thành `Xong`.
7. Phase nào dùng hai nhánh thì gộp lần lượt từng nhánh vào `main`.
8. Nhánh `baseline-b3` **không gộp** vào `main`. Nó được giữ nguyên để đối chiếu.

**Một phase chỉ được coi là "Xong" khi:**
- Mọi tiêu chí nghiệm thu đều đạt. Tiêu chí nào chưa đạt thì ghi lý do vào file phase, không bỏ qua.
- `ctest` trên PC và `pytest` đều qua (từ P2 trở đi).
- `idf.py build` không có cảnh báo từ các tệp trong `main/`.
- Không có `secrets.h` trong `git status`.

## 4. Chuẩn bị máy (một lần, ở P0)

| Thứ cần có | Phiên bản | Ghi chú |
|---|---|---|
| Ubuntu | 22.04 hoặc mới hơn | |
| ESP-IDF | **v5.5.1** | Cài trong `~/esp/esp-idf`. Mỗi terminal mới phải chạy `. ~/esp/esp-idf/export.sh`. |
| gcc, CMake ≥ 3.20, ninja | từ `apt` | Dùng cho test trên PC |
| Python 3 + venv | từ `apt` | `tools/.venv`, các gói ghi trong `tools/requirements.txt` |
| cppcheck | từ `apt` | Dùng ở P7 |
| Quyền đọc cổng nối tiếp | | User phải ở nhóm `dialout`, cổng là `/dev/ttyUSB0` |

Các bước cài từng thứ ở `phases/phase-00.md` mục "Việc làm tay".

## 5. Các lệnh dùng thường xuyên

```bash
# Môi trường ESP-IDF (mỗi terminal mới)
. ~/esp/esp-idf/export.sh

# Build, nạp, xem log
cd firmware_esp32_cam
idf.py build
idf.py -p /dev/ttyUSB0 flash monitor      # thoát monitor: Ctrl+]

# Test C trên PC
cmake -S tests/host -B build/host && cmake --build build/host && ctest --test-dir build/host --output-on-failure

# Test Python
. tools/.venv/bin/activate && pytest tools/tests -q

# Ghi log cổng nối tiếp trong 60 s
python3 tools/capture_serial.py --seconds 60
```

**Cách nạp firmware với USB-TTL thường** (không có mạch tự reset):
1. Nối GPIO0 xuống GND.
2. Nhấn nút RST.
3. Chạy `idf.py flash`.
4. Khi nạp xong: rút dây GPIO0, nhấn RST lần nữa để chạy chương trình.

Chi tiết ở P0.
