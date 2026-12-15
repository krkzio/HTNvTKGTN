# HTNvTKGTN: Giám sát và cảnh báo vật cản trên ESP32-CAM

Firmware cho ESP32-CAM (AI-Thinker, ESP-IDF v5.5.1, Ubuntu). Cảm biến siêu âm HC-SR04P đo khoảng cách,
bộ lọc và FSM quyết định mức cảnh báo, bật LED và còi. Khi có cảnh báo, board gửi khung `$ALRT` qua UART
và chụp ảnh OV2640 gửi qua HTTP về PC. Kế hoạch, các phase và trạng thái ở [`docs/overview.md`](docs/overview.md).
Tài liệu gốc: [`docs/decisions.md`](docs/decisions.md), [`docs/spec.md`](docs/spec.md).

## Cấu trúc

| Thư mục | Nội dung |
|---|---|
| `firmware_esp32_cam/` | Project ESP-IDF |
| `tests/host/` | Test C chạy trên PC (gcc + CMake + ctest) |
| `tools/` | Script Python trên PC (`capture_serial.py`...), test ở `tools/tests/` |
| `data/` | Log và số liệu đo |
| `docs/` | Tài liệu |

## Chuẩn bị (một lần)

```bash
# Gói hệ thống (cần sudo)
sudo apt-get update
sudo apt-get install -y git gcc cmake ninja-build cppcheck python3 python3-venv

# Quyền đọc cổng nối tiếp, rồi đăng xuất và đăng nhập lại
sudo usermod -aG dialout $USER

# ESP-IDF v5.5.1, chi tiết ở docs/phases/phase-00.md mục 8.1
mkdir -p ~/esp && cd ~/esp
git clone -b v5.5.1 --recursive https://github.com/espressif/esp-idf.git
cd esp-idf && ./install.sh esp32

# (Tùy chọn) alias get_idf, thêm vào ~/.bashrc hoặc ~/.zshrc
echo "alias get_idf='. \$HOME/esp/esp-idf/export.sh'" >> ~/.bashrc

# Thông tin bí mật: chép mẫu rồi điền giá trị (secrets.h không được commit)
cd ~/esp/HTNvTKGTN
cp firmware_esp32_cam/main/secrets.example.h firmware_esp32_cam/main/secrets.h

# Môi trường Python cho tools/ (dùng python3 của Ubuntu, chạy trong terminal chưa get_idf)
/usr/bin/python3 -m venv tools/.venv
. tools/.venv/bin/activate
pip install -r tools/requirements.txt
deactivate
```

## Lệnh dùng thường xuyên

Chạy từ thư mục gốc của repo. `[PORT]` thường là `/dev/ttyUSB0`. Mỗi lúc chỉ một chương trình được mở cổng.

```bash
# 1. Nạp môi trường ESP-IDF (mỗi terminal mới, trước mọi lệnh idf.py)
get_idf                      # hoặc: . ~/esp/esp-idf/export.sh
idf.py --version             # mong đợi: v5.5.1

# 2. Build firmware
cd firmware_esp32_cam
idf.py set-target esp32      # chỉ lần đầu (hoặc sau khi xóa sdkconfig)
idf.py build

# 3. Nạp lên board và xem log (thoát monitor: Ctrl+])
idf.py -p /dev/ttyUSB0 flash
idf.py -p /dev/ttyUSB0 monitor
cd ..

# 4. Test C trên PC
cmake -S tests/host -B build/host && cmake --build build/host && ctest --test-dir build/host --output-on-failure

# 5. Test Python
. tools/.venv/bin/activate && pytest tools/tests -q

# 6. Ghi log cổng nối tiếp trong 60 s ra tệp
python3 tools/capture_serial.py --port /dev/ttyUSB0 --seconds 60 --out data/serial.log
```

**Cách nạp firmware:**
- **Đế ESP32-CAM-MB:** chỉ cần chạy `idf.py flash`, đế tự đưa chip vào chế độ nạp. Nếu báo `Failed to connect`:
  giữ nút IO0, nhấn rồi nhả RST, nhả IO0, chạy lại.
- **USB-TTL thường:** nối GPIO0 xuống GND, nhấn RST, chạy `idf.py flash`. Nạp xong thì rút dây GPIO0, nhấn RST.
