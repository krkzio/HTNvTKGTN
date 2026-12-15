# Giao thức khung tin UART `$ALRT`

Tài liệu này mô tả bản tin cảnh báo mà ESP32-CAM gửi lên PC qua UART0.

- **Nguồn:** `docs/decisions.md` D01, D04, D05, D13, D16, D18. Nếu báo cáo khác decisions thì theo decisions.
- **Tài liệu liên quan:** [`spec.md`](spec.md), [`fsm.md`](fsm.md).

## 1. Đường truyền

| Thông số | Giá trị |
|---|---|
| Cổng | UART0: U0TXD (GPIO1) → RX của mạch USB-TTL. Trên PC là `/dev/ttyUSB0`. |
| Tốc độ | 115200 bps, 8 bit dữ liệu, không parity, 1 bit stop (8N1) |
| Mã ký tự | ASCII |
| Chiều | Chỉ từ ESP32 lên PC. Không có lệnh nào từ PC xuống. |

**UART0 dùng chung cho ba loại dòng (D04).** Đây là lý do parser phải lọc.

| Dòng bắt đầu bằng | Là gì | Parser `$ALRT` làm gì |
|---|---|---|
| `$ALRT,` | Khung cảnh báo (tài liệu này) | **Nhận và kiểm tra** |
| `#M,` `#H,` `#P,` | Số liệu đo, chỉ có khi `MEASURE_LOG_ENABLED = 1` (`spec.md` mục 5.3) | Bỏ qua. `tools/metrics.py` đọc các dòng này. |
| `I (`, `W (`, `E (`, `ets `, ... | Log của ESP-IDF, ROM, bootloader | Bỏ qua |

## 2. Định dạng khung

```
$ALRT,TS=<ts>,DIST=<dist>,LVL=<lvl>,CAM=<cam>*HH\r\n
```

Các phần của khung, theo thứ tự cố định:

| Phần | Nội dung | Ghi chú |
|---|---|---|
| `$` | Ký tự bắt đầu | Không tính vào checksum |
| `ALRT` | Tên khung | |
| `,TS=<ts>` | Thời điểm | Xem mục 3 |
| `,DIST=<dist>` | Khoảng cách | |
| `,LVL=<lvl>` | Mức cảnh báo | |
| `,CAM=<cam>` | Có ảnh đi kèm hay không | |
| `*` | Ký tự phân cách checksum | Không tính vào checksum |
| `HH` | Checksum | Firmware luôn viết 2 chữ số hex **in hoa** |
| `\r\n` | Kết thúc dòng (byte 0x0D 0x0A) | |

- Không có dấu cách ở đâu cả.
- Không có trường `CHK=`. Báo cáo cũ có trường này, D05 đã bỏ.
- Độ dài tối đa của cả khung, tính cả `\r\n`: **64 byte** (`ALRT_MAX_LEN`). Khung dài nhất có thể có là 47 byte (mục 5).

## 3. Các trường

| Trường | Kiểu ở firmware | Cách viết | Giá trị hợp lệ | Ý nghĩa |
|---|---|---|---|---|
| `TS` | `uint32_t` | Số thập phân, không có số 0 ở đầu | 0 – 4294967295 | Số **mili giây kể từ lúc boot**. Không phải giờ thật: PC tự gắn giờ thật khi nhận (D13). |
| `DIST` | `uint16_t` | Số thập phân | **0**, hoặc 2 – 400 | Khoảng cách **đã lọc**, tính bằng cm (khi `FILTER_ENABLED = 0` là khoảng cách thô). **`DIST=0` nghĩa là lỗi cảm biến** (D16). |
| `LVL` | `uint8_t` | 1 chữ số | 0, 1, 2 | 0 = bình thường hoặc hết cảnh báo. 1 = chú ý. 2 = nguy hiểm. Ngưỡng có trễ: xem `fsm.md` mục 2. |
| `CAM` | `bool` | 1 chữ số | 0, 1 | 1 = khung này đi kèm một ảnh **đã chụp thành công**, ảnh được gửi qua HTTP `POST /upload` với header `X-Ts` bằng đúng `TS` của khung. 0 = không có ảnh. |

**Ràng buộc giữa các trường:**
- `CAM=1` chỉ đi với `LVL=2`, vì ảnh chỉ được chụp khi vào ALERT.
- `DIST=0` chỉ đi với `LVL=0` và `CAM=0`.

## 4. Khi nào firmware gửi khung

| Tình huống | Khung | Nguồn |
|---|---|---|
| Lần tính mức đầu tiên sau khi boot (khoảng 250–300 ms) | Mức và `DIST` hiện tại, kể cả khi mức là 0 | D18 |
| Mức đổi (0→1, 1→2, 2→1, 1→0, 0→2, 2→0) | Mức mới, `CAM=0` | D01 |
| FSM vào `STATE_ALERT` (có chụp ảnh) | `LVL=2`, gửi sau khi chụp. `CAM=1` nếu chụp được, `CAM=0` nếu camera lỗi. | D01, D07 |
| Mức khác 0 và không đổi | Khung nhắc lại mỗi `REPEAT_MS` (1000 ms), `CAM=0` | D01 |
| Mức 0 và không đổi | Không gửi gì | D01 |
| Vào lỗi cảm biến | `DIST=0,LVL=0,CAM=0` | D16 |
| Đang lỗi cảm biến | Nhắc lại `DIST=0,...` mỗi `REPEAT_MS` | D16 |
| Thoát lỗi cảm biến | Một khung với mức và `DIST` thật | D16 |

**PC biết thêm được gì từ các khung này:**
- Đang ở mức 1, mức 2 hoặc đang lỗi mà hơn 2 × `REPEAT_MS` không có khung nào: mất kết nối UART, hoặc ESP32 bị treo.
- `TS` của khung mới **nhỏ hơn** `TS` của khung trước: ESP32 vừa khởi động lại (D18).

## 5. Checksum

**Cách tính:** XOR lần lượt **mọi byte nằm giữa `$` và `*`** (không tính hai ký tự này). Kết quả là một byte, viết thành 2 chữ số hex. Đây là cách tính checksum của chuẩn NMEA 0183 (dùng trong GPS).

Ví dụ, với khung `$ALRT,TS=18450,DIST=76,LVL=2,CAM=1*25`:

- Phần được XOR là `ALRT,TS=18450,DIST=76,LVL=2,CAM=1`.
- Kết quả là `0x25`, nên viết `*25`.

Bên nhận tính lại XOR trên đúng phần đó rồi so với `HH`. Khác nhau thì bỏ khung. Parser chấp nhận cả `HH` viết chữ thường, ví dụ `*1e`, vì giá trị là như nhau.

**Phía firmware (C), minh họa:**

```c
static uint8_t alrt_checksum(const char *body, size_t len)
{
    uint8_t c = 0U;
    for (size_t i = 0U; i < len; i++) {
        c ^= (uint8_t)body[i];
    }
    return c;
}
/* Ghi khung: "$" + body + "*" + "%02X" + "\n"
 * Chỉ viết "\n" vì console ESP-IDF đổi "\n" thành "\r\n" (D04). */
```

**Đoạn Python dùng để tính mọi checksum trong tài liệu này** (đã chạy thật bằng `python3 -I`, kết quả ở mục 6–7). `serial_logger.py` nên dùng lại đúng hàm `parse()` này:

```python
import re

def checksum(body: str) -> str:
    """XOR mọi byte giữa '$' và '*' (không gồm hai ký tự này)."""
    c = 0
    for b in body.encode("ascii"):
        c ^= b
    return f"{c:02X}"

def build(ts, dist, lvl, cam):
    body = f"ALRT,TS={ts},DIST={dist},LVL={lvl},CAM={cam}"
    return f"${body}*{checksum(body)}\r\n"

PAT = re.compile(r"^\$(ALRT,TS=(\d{1,10}),DIST=(\d{1,5}),LVL=(\d),CAM=(\d))\*([0-9A-Fa-f]{2})$")

def parse(line: str):
    if len(line.encode("ascii")) > 64:
        return "LỖI: dài hơn 64 byte"
    m = PAT.match(line.rstrip("\r\n"))
    if not m:
        return "LỖI: sai cú pháp"
    body, ts, dist, lvl, cam, hh = m.groups()
    if checksum(body) != hh.upper():
        return f"LỖI: checksum (tính được {checksum(body)}, nhận {hh})"
    ts, dist, lvl, cam = int(ts), int(dist), int(lvl), int(cam)
    if ts > 0xFFFFFFFF:
        return "LỖI: TS tràn uint32"
    if lvl not in (0, 1, 2) or cam not in (0, 1):
        return "LỖI: LVL/CAM ngoài miền"
    if dist == 0:
        if lvl != 0 or cam != 0:
            return "LỖI: DIST=0 (lỗi cảm biến) phải đi với LVL=0, CAM=0"
        return f"OK LỖI CẢM BIẾN ts={ts}"
    if not 2 <= dist <= 400:
        return "LỖI: DIST ngoài [2, 400]"
    if cam == 1 and lvl != 2:
        return "LỖI: CAM=1 chỉ đi với LVL=2"
    return f"OK ts={ts} dist={dist} lvl={lvl} cam={cam}"
```

Khung dài nhất mà cú pháp cho phép: `build(4294967295, 65535, 2, 1)` dài **47 byte**, dưới giới hạn 64. Thực tế firmware không bao giờ gửi `DIST` lớn hơn 400.

## 6. Năm khung đúng

Các khung dưới đây ghép thành một kịch bản (cũng là ví dụ ở `fsm.md` mục 8): thiết bị khởi động, vật tiến lại gần, bị chụp ảnh, đứng lại 1 s, rồi sau đó dây cảm biến bị lỏng.

| # | Khung (chưa tính `\r\n`) | Byte (có `\r\n`) | Diễn giải |
|---|---|---|---|
| 1 | `$ALRT,TS=312,DIST=230,LVL=0,CAM=0*1E` | 38 | Khung đầu tiên sau boot (0.312 s): bộ lọc vừa đủ 5 mẫu, vật gần nhất ở 230 cm, mức 0. |
| 2 | `$ALRT,TS=15230,DIST=148,LVL=1,CAM=0*16` | 40 | Vật vào vùng chú ý (148 cm ≤ 150) đủ 3 chu kỳ. Mức đổi 0 → 1. |
| 3 | `$ALRT,TS=18450,DIST=76,LVL=2,CAM=1*25` | 39 | Vật vào vùng nguy hiểm (76 cm < 80). Vào ALERT, chụp được ảnh. Ảnh đi kèm có `X-Ts: 18450`. |
| 4 | `$ALRT,TS=19450,DIST=74,LVL=2,CAM=0*27` | 39 | Khung nhắc lại sau đúng 1000 ms. Vẫn ở mức 2, đang COOLDOWN nên không có ảnh mới. |
| 5 | `$ALRT,TS=42100,DIST=0,LVL=0,CAM=0*18` | 38 | **Lỗi cảm biến:** 11 mẫu hỏng liên tiếp. PC hiển thị "cảm biến lỗi", không hiển thị "an toàn". |

Kết quả khi chạy `parse()` trên 5 khung này: cả 5 trả `OK` (khung 5 trả `OK LỖI CẢM BIẾN`).

## 7. Ba khung sai

| # | Khung (chưa tính `\r\n`) | Lỗi | Kết quả của `parse()` |
|---|---|---|---|
| 1 | `$ALRT,TS=18450,DIST=78,LVL=2,CAM=1*25` | Khung 3 ở mục 6 bị nhiễu trên đường dây: `76` biến thành `78`, nhưng checksum vẫn là `25` như cũ. | `LỖI: checksum (tính được 2B, nhận 25)` |
| 2 | `$ALRT,TS=16230,DIST=120,LVL=1,CAM=1*1A` | Checksum đúng, nhưng `CAM=1` đi với `LVL=1`. Ảnh chỉ có ở mức 2, nên đây là lỗi phần mềm ở bên gửi. | `LỖI: CAM=1 chỉ đi với LVL=2` |
| 3 | `$ALRT,TS=21000,DIST=72,LVL=2,CAM=0` | Thiếu `*HH`, ví dụ khi dòng bị cắt ngang lúc ESP32 reset. | `LỖI: sai cú pháp` |

Các trường hợp khác cũng đã được thử bằng `parse()`:

| Khung | Kết quả |
|---|---|
| `$ALRT,TS=20000,DIST=70,LVL=3,CAM=0*29` | `LỖI: LVL/CAM ngoài miền` |
| `$ALRT,TS=4294967296,...` (TS vượt uint32) | `LỖI: TS tràn uint32` |
| `$ALRT,TS=312,DIST=230,LVL=0,CAM=0*1e` (hex chữ thường) | `OK` |

Gặp khung sai, `serial_logger.py` bỏ khung đó và ghi một dòng lỗi (để tính tỷ lệ khung hợp lệ, xem `spec.md` FR221). Dữ liệu trong khung sai không được dùng.

## 8. Quy tắc cho parser trên PC

1. Đọc theo dòng. Bỏ `\r` và `\n` ở cuối.
2. Bỏ qua mọi dòng không bắt đầu bằng `$ALRT,`.
3. Dòng dài hơn 64 byte (tính cả `\r\n`) là khung sai.
4. Kiểm tra cú pháp theo đúng thứ tự trường ở mục 2.
5. Kiểm tra checksum (không phân biệt hoa thường).
6. Kiểm tra giá trị hợp lệ và các ràng buộc ở mục 3.
7. Khung hợp lệ thì ghi CSV gồm: giờ PC lúc nhận, `TS`, `DIST`, `LVL`, `CAM`, và cột `SENSOR_FAULT` (bằng 1 khi `DIST=0`).
8. `TS` nhỏ hơn khung trước thì ghi thêm một dòng "ESP32 khởi động lại". Không xử lý riêng trường hợp `TS` quay vòng (sau khoảng 49.7 ngày).
