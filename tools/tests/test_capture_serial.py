"""Test cho tools/capture_serial.py, dùng cặp pty thay cho board thật."""

import os
import subprocess
import sys
import time
import tty
from pathlib import Path

import pytest

SCRIPT = Path(__file__).resolve().parents[1] / "capture_serial.py"


@pytest.fixture
def pty_pair():
    master, slave = os.openpty()
    tty.setraw(slave)  # không đổi \r\n trên đường truyền
    yield master, os.ttyname(slave)
    os.close(master)
    os.close(slave)


def run_capture(*args):
    return subprocess.Popen(
        [sys.executable, str(SCRIPT), *args],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
    )


def test_capture_writes_bytes(pty_pair, tmp_path):
    master, slave_name = pty_pair
    out = tmp_path / "x.log"
    payload = b"$ALRT,TS=1*00\r\nhello\r\n"
    proc = run_capture("--port", slave_name, "--seconds", "1.5", "--out", str(out), "--quiet")
    time.sleep(0.3)
    os.write(master, payload)
    proc.communicate(timeout=5)
    assert proc.returncode == 0
    assert out.read_bytes() == payload


def test_capture_exits_on_time(pty_pair, tmp_path):
    _, slave_name = pty_pair
    start = time.monotonic()
    proc = run_capture("--port", slave_name, "--seconds", "1", "--out", str(tmp_path / "y.log"))
    proc.communicate(timeout=5)
    elapsed = time.monotonic() - start
    assert proc.returncode == 0
    assert 1.0 <= elapsed <= 1.6


def test_capture_bad_port(tmp_path):
    proc = run_capture("--port", "/dev/ttyNOPE", "--seconds", "1", "--out", str(tmp_path / "z.log"))
    _, err = proc.communicate(timeout=5)
    assert proc.returncode == 2
    assert b"dialout" in err


def test_capture_rejects_bad_seconds(tmp_path):
    proc = run_capture("--seconds", "0", "--out", str(tmp_path / "w.log"))
    proc.communicate(timeout=5)
    assert proc.returncode != 0
