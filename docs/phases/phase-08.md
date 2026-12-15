# P8. Đo và so sánh B3/B4, `metrics.py`, hình cho báo cáo

| | |
|---|---|
| Nhánh | `main`. Phase này chỉ thêm script, số liệu và hình, không đổi firmware, nên commit thẳng lên `main`. |
| Độ khó | Vừa |
| Cần xong trước | P7 (firmware đã ổn định), P1 (số liệu nền) |
| Kết quả | Mọi con số của báo cáo được đo theo kịch bản cố định, tính lại được bằng một lệnh, kèm hình. |

## 1. Mục tiêu

- Đo B3 (`FILTER_ENABLED = 0`) và B4 (`FILTER_ENABLED = 1`) trên **cùng firmware, cùng chỗ đặt, cùng kịch bản** (D12, D19).
- Tính các chỉ số chính thức:
  - **NFR5:** giảm > 85 % báo giả, đồng thời phát hiện đủ 10/10.
  - **FR222 (a):** p95 độ trễ HTTP < 300 ms.
  - **FR111 (b):** sai số khoảng cách.
  - **NFR1:** thời gian chạy mỗi chu kỳ.
  - **NFR3:** xu hướng PSRAM.
  - So sánh bộ nhớ với số liệu nền của P1.
- `tools/metrics.py` tạo bảng tổng hợp và hình từ log thô. Không có số nào được nhập tay, trừ số liệu nền của P1.

## 2. Không làm trong phase này

- Không sửa firmware. Nếu phát hiện lỗi, quay lại phase tương ứng, sửa trên nhánh của phase đó, rồi đo lại **toàn bộ** P8.
- Không sửa `report.pdf`. Việc đưa số liệu và hình vào báo cáo là một bước riêng, theo danh sách "Mục cần sửa" trong `decisions.md`.
- Không chọn lọc lần đo. Mọi lần chạy đều được ghi vào `runs.csv`. Lần nào bị hỏng (ví dụ có người đi qua trong S1) thì ghi `invalid` kèm lý do, chứ không xóa.

## 3. File cần tạo hoặc sửa

| File | Nội dung |
|---|---|
| `data/p8/scenarios.md` | Mô tả cố định từng kịch bản: chỗ đặt (có ảnh chụp), khoảng cách, vật dùng, thời gian, cách thực hiện |
| `data/p8/runs.csv` | `run_id,build,scenario,log,valid,notes`. Mỗi dòng là một lần chạy. |
| `data/p8/memory.csv` | Số liệu bộ nhớ: P1 (chép từ `data/p1/baseline.md`) và B4 (từ `idf.py size` và dòng `#P` lúc rảnh) |
| `data/p8/logs/*.log` | Log thô của mọi lần chạy |
| `tools/metrics.py` | Mục 4.3 |
| `tools/tests/test_metrics.py`, `tools/tests/data/p8_*.log` | Mục 5 |
| `tools/requirements.txt` | Thêm `matplotlib` |
| `data/p8/summary.md`, `data/p8/summary.csv` | Đầu ra của `metrics.py` |
| `docs/figures/fig_p8_*.png` | Đầu ra của `metrics.py` |

## 4. Công việc cụ thể

### 4.1. Hai bản build

Hai bản chỉ khác nhau đúng `FILTER_ENABLED`. Cả hai đặt `APP_LOG_LEVEL = ESP_LOG_WARN`.

```bash
cd firmware_esp32_cam
idf.py -B build_b3 -DFILTER_ENABLED=0 -DMEASURE_LOG_ENABLED=1 build
idf.py -B build_b4 -DFILTER_ENABLED=1 -DMEASURE_LOG_ENABLED=1 build
```

Ghi mã commit (`git rev-parse --short HEAD`) vào `scenarios.md`. Cả hai bản phải build từ **cùng một** commit.

### 4.2. Kịch bản cố định (theo D19)

| Mã | Kịch bản | Thời gian | Vật thật gần hơn 100 cm? | Chỉ số |
|---|---|---|---|---|
| S1 | Hành lang hoặc phòng trống, vật gần nhất cách 3–4 m | 5 phút | Không | Số lần vào ALERT, tức số báo giả |
| S2 | Rèm vải, gối hoặc tấm đặt nghiêng khoảng 45°, ở 100–120 cm | 5 phút | Không | Số báo giả |
| S3 | Người đi ngang qua, cách cảm biến khoảng 120 cm, 10 s một lượt (30 lượt) | 5 phút | Không | Số báo giả |
| D1 | Người bước vào 50 cm, đứng 3 s, lùi ra xa hơn 2 m, chờ 10 s. Làm 10 lần. | khoảng 3 phút | Có, 10 lần | Số lần phát hiện (vào ALERT từ IDLE hoặc WARN) |
| A1 | Tấm phẳng ở 30, 80, 150, 300 cm, 20 mẫu mỗi vị trí. Chỉ chạy B4, vì `RAW` ở hai bản là như nhau. | khoảng 2 phút | | Sai số trung bình (FR111 b) |
| L1 | Như D1, nhưng 50 lần, có server. Chỉ chạy B4. | khoảng 15 phút | | p95 của `MS` trong `#H` (FR222 a) |

- **Thứ tự chạy:** xen kẽ B3 và B4 trong cùng một kịch bản (S1-B3, S1-B4, S2-B3, S2-B4, ...), để điều kiện môi trường như nhau.
- **Đánh dấu chỗ đặt:** dùng băng dính đánh dấu vị trí cảm biến và vị trí vật trên sàn, để mọi lần chạy giống nhau.
- **NFR3:** dùng lại log 30 phút của P6, hoặc chạy lại 30 phút với B4.

### 4.3. `tools/metrics.py`

```
python3 tools/metrics.py --manifest data/p8/runs.csv --memory data/p8/memory.csv \
        --out-dir data/p8 --fig-dir docs/figures
```

**Cách tính:**

| Chỉ số | Cách tính từ log |
|---|---|
| Lần vào ALERT | Số lần `ST` trong `#M` đổi từ giá trị khác 2 sang 2 |
| Báo giả (S1–S3) | Mọi lần vào ALERT trong kịch bản đó |
| Phát hiện (D1) | Số lần vào ALERT mà `ST` ngay trước đó là 0 hoặc 1. Lần chụp lại từ COOLDOWN (`ST` trước là 3) không tính. |
| Mức giảm NFR5 | (B3 − B4) / B3 trên tổng S1 + S2 + S3. Nếu B3 = 0 thì ghi "không xác định (B3 không có báo giả)" (D19). |
| p95 độ trễ | Phương pháp **nearest-rank** trên các `MS` có `HTTP=200`. Số lần lỗi đếm riêng. |
| Sai số A1 | Trung bình `RAW` ở mỗi vị trí, trừ khoảng cách đo bằng thước (ghi trong cột `notes` của `runs.csv`) |
| NFR1 | `US` lớn nhất trên mọi lần chạy B4 |
| NFR3 | Gọi lại phần tính của `psram_check.py` (import, không chép mã) |

**Đầu ra:**
- `summary.csv` và `summary.md`: bảng chỉ số, ngưỡng, kết quả (đạt / không đạt / không xác định), các `run_id` đã dùng. Lần chạy có `valid = 0` bị loại và được liệt kê riêng.
- Hình (matplotlib, backend `Agg`, 200 dpi, nhãn tiếng Việt):

| Tệp | Nội dung |
|---|---|
| `fig_p8_raw_vs_filtered.png` | Một đoạn 30 s của S2: `RAW` và `FILT` theo thời gian, kèm đường ngưỡng 80 / 90 / 150 / 160 |
| `fig_p8_false_alerts.png` | Cột: số báo giả B3 và B4 theo S1, S2, S3 |
| `fig_p8_detection.png` | Số lần phát hiện D1 của B3 và B4, so với 10 |
| `fig_p8_http_latency_cdf.png` | Đường phân phối tích lũy của `MS`, có vạch 300 ms và vạch p95 |
| `fig_p8_psram_trend.png` | PSRAM trống theo thứ tự lần ALERT, kèm đường thẳng khớp |
| `fig_p8_memory.png` | So sánh bộ nhớ P1 và B4 (flash, DRAM, heap nội, PSRAM) |

## 5. Test cần viết

| Test | Kiểm tra |
|---|---|
| `test_alert_entries` | Log giả có `ST` = 0,0,2,3,3,2,3,1,2: 3 lần vào ALERT, trong đó 2 lần là "phát hiện" (từ 0 và từ 1) |
| `test_reduction` | B3 = 20, B4 = 2: kết quả 0.90, đạt. B3 = 0: "không xác định". B3 = 10, B4 = 2: 0.80, không đạt. |
| `test_p95_nearest_rank` | `MS` = 1..100: p95 = 95. `MS` = [10, 20]: p95 = 20. Dòng có `HTTP=-1` bị loại và được đếm vào số lỗi. |
| `test_invalid_runs_excluded` | Manifest có một dòng `valid=0`: dòng đó không vào kết quả, nhưng có trong danh sách loại |
| `test_figures_created` | Chạy trên bộ log giả: đủ 6 tệp PNG, mỗi tệp > 10 KB |
| `test_deterministic` | Chạy hai lần trên cùng dữ liệu: `summary.csv` giống hệt nhau |

## 6. Tiêu chí nghiệm thu

- [ ] `runs.csv` có đủ mọi lần chạy: S1, S2, S3, D1 cho cả B3 và B4; A1 và L1 cho B4. Lần chạy hỏng vẫn có mặt, được đánh dấu `valid=0`.
- [ ] B3 và B4 build từ cùng một commit (ghi trong `scenarios.md`).
- [ ] `metrics.py` chạy một lệnh, tạo `summary.md` và đủ 6 hình. Chạy lại cho kết quả giống hệt.
- [ ] `summary.md` có kết quả (đạt / không đạt / không xác định) cho: NFR5 (cả mức giảm lẫn 10/10), FR222 (a), FR111 (b), NFR1, NFR3. **Chỉ số không đạt vẫn được giữ nguyên**, kèm phân tích nguyên nhân trong `summary.md`.
- [ ] `pytest tools/tests -q` qua.
- [ ] `overview.md`: mọi phase có trạng thái `Xong`. Phase nào chưa thì ghi lý do.

## 7. Lệnh xác minh

```bash
. tools/.venv/bin/activate
pytest tools/tests -q
python3 tools/metrics.py --manifest data/p8/runs.csv --memory data/p8/memory.csv --out-dir data/p8 --fig-dir docs/figures
cat data/p8/summary.md
ls -la docs/figures/fig_p8_*.png
python3 tools/metrics.py --manifest data/p8/runs.csv --memory data/p8/memory.csv --out-dir /tmp/p8b --fig-dir /tmp/p8b \
  && diff data/p8/summary.csv /tmp/p8b/summary.csv && echo "tái lập: OK"
```

## 8. Việc làm tay trên phần cứng

### 8.1. Chuẩn bị chỗ đo

1. Chọn một chỗ dùng được cho mọi kịch bản. Ví dụ đầu một hành lang có ít nhất 4 m trống phía trước.
2. Đặt thiết bị lên giá cố định, cao khoảng 80–100 cm, cảm biến song song với mặt sàn.
3. Dán băng dính đánh dấu vị trí chân giá. Dùng thước dây đánh dấu trên sàn các mốc 30, 50, 80, 100, 120, 150, 300 cm tính từ mặt cảm biến.
4. Chụp ảnh toàn cảnh chỗ đo, đưa vào `data/p8/` và nhắc tới trong `scenarios.md`.
5. Dùng nguồn 5 V ≥ 1 A riêng. Máy tính cắm điện, để không bị ngủ giữa chừng.

### 8.2. Chạy một lần đo

1. Nạp bản cần đo: `idf.py -B build_b3 -p /dev/ttyUSB0 flash` (hoặc `build_b4`).
2. Đặt vật theo kịch bản. **Đứng ra ngoài vùng đo** (sau lưng thiết bị) trước khi bắt đầu.
3. Chạy `python3 tools/capture_serial.py --seconds 300 --out data/p8/logs/<run_id>.log`. Đặt `run_id` theo mẫu `S1_B3_1`.
4. Thực hiện kịch bản. Với S3 và D1, dùng đồng hồ bấm giờ của điện thoại để giữ đúng nhịp.
5. Có gì bất thường (người lạ đi qua, vật bị xê dịch) thì ghi vào `notes`, và đặt `valid=0` nếu ảnh hưởng tới kết quả. Chạy lại lần đó với `run_id` có đuôi `_2`.
6. Thêm một dòng vào `runs.csv` **ngay sau** mỗi lần chạy. Đừng để dồn tới cuối buổi.

### 8.3. A1 và L1

- **A1:** đặt tấm phẳng lần lượt tại các mốc 30, 80, 150, 300 cm, mỗi mốc ghi log 5 s. Khoảng cách theo thước ghi vào `notes`, ví dụ `ref_cm=80`.
- **L1:** chạy `http_server.py` trên máy tính, rồi làm như D1 nhưng 50 lần. Có thể chia thành 5 lần 10 lượt, mỗi lần một `run_id`.

### 8.4. Kết thúc

1. Chạy `metrics.py`. Mở `summary.md` và xem các hình.
2. Commit `data/p8/` và `docs/figures/` lên `main`.
3. Cập nhật trạng thái trong `overview.md`.
