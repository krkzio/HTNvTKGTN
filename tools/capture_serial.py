#!/usr/bin/env python3
"""Ghi nguyên byte từ cổng nối tiếp ra tệp trong N giây rồi tự thoát (P0).

Ví dụ:
    python3 tools/capture_serial.py --port /dev/ttyUSB0 --seconds 10 --out data/p0/boot.log

Mã thoát: 0 khi xong (kể cả Ctrl+C), 2 khi không mở được cổng,
khác 0 (argparse) khi tham số sai.
"""

import argparse
import datetime
import os
import sys
import time

import serial

READ_TIMEOUT_S = 0.2
READ_CHUNK_BYTES = 4096
EXIT_PORT_ERROR = 2


def positive_float(text):
    """Kiểu cho argparse: số thực > 0."""
    try:
        value = float(text)
    except ValueError:
        raise argparse.ArgumentTypeError(f"không phải số: {text!r}")
    if value <= 0:
        raise argparse.ArgumentTypeError(f"phải > 0, nhận {text!r}")
    return value


def default_out_path():
    stamp = datetime.datetime.now().strftime("%Y%m%d_%H%M%S")
    return os.path.join("data", f"serial_{stamp}.log")


def parse_args(argv):
    p = argparse.ArgumentParser(description="Ghi log thô từ cổng nối tiếp ra tệp.")
    p.add_argument("--port", default="/dev/ttyUSB0", help="cổng nối tiếp (mặc định /dev/ttyUSB0)")
    p.add_argument("--baud", type=int, default=115200, help="tốc độ baud (mặc định 115200)")
    p.add_argument("--seconds", type=positive_float, required=True, help="thời gian ghi, giây (> 0)")
    p.add_argument("--out", default=None, help="tệp đầu ra (mặc định data/serial_YYYYmmdd_HHMMSS.log)")
    p.add_argument("--quiet", action="store_true", help="không in dữ liệu nhận được ra màn hình")
    return p.parse_args(argv)


def open_port(port, baud):
    """Mở cổng với DTR/RTS tắt để không làm board tự reset hoặc vào chế độ nạp."""
    ser = serial.serial_for_url(port, do_not_open=True)
    ser.baudrate = baud
    ser.timeout = READ_TIMEOUT_S
    ser.dtr = False
    ser.rts = False
    ser.open()
    return ser


def main(argv=None):
    args = parse_args(sys.argv[1:] if argv is None else argv)
    out_path = args.out if args.out else default_out_path()

    try:
        ser = open_port(args.port, args.baud)
    except (serial.SerialException, OSError, ValueError) as exc:
        print(f"Không mở được cổng {args.port}: {exc}", file=sys.stderr)
        print("Gợi ý: kiểm tra `ls /dev/ttyUSB*` và user có trong nhóm `dialout` "
              "(lệnh `groups`); đóng idf.py monitor nếu đang mở.", file=sys.stderr)
        return EXIT_PORT_ERROR

    parent = os.path.dirname(out_path)
    if parent:
        os.makedirs(parent, exist_ok=True)

    total_bytes = 0
    total_lines = 0
    deadline = time.monotonic() + args.seconds
    try:
        with open(out_path, "wb") as out:
            while time.monotonic() < deadline:
                data = ser.read(READ_CHUNK_BYTES)
                if not data:
                    continue
                out.write(data)
                out.flush()
                total_bytes += len(data)
                total_lines += data.count(b"\n")
                if not args.quiet:
                    sys.stdout.buffer.write(data)
                    sys.stdout.buffer.flush()
    except KeyboardInterrupt:
        pass
    finally:
        ser.close()

    print(f"\n[capture_serial] {total_bytes} byte, {total_lines} dòng -> {out_path}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
