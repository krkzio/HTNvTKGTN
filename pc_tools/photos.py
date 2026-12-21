#!/usr/bin/env python3


import datetime
import os
import threading

from flask import Blueprint, request, send_from_directory

from store import now_ms, person_ok

JPEG_SOI = b"\xff\xd8"
NUM_HEADERS = ("X-Dist-Cm", "X-Level", "X-Up-Ms")
MAX_HEADER_DIGITS = 10
AI_HEADERS = {"X-Person": (100, -1), "X-Ai-Ms": (60000, 0)}


# Blueprint nhận ảnh từ board (POST /upload) và trả ảnh đã lưu (GET /captures/<tên>).
# on_photo(msg) được gọi sau mỗi ảnh để phát lên dashboard.
def create_photos_bp(store, out_dir, on_photo):
    bp = Blueprint("photos", __name__)
    lock = threading.Lock()
    os.makedirs(out_dir, exist_ok=True)

    # Kiểm tra Content-Type, header số và JPEG; lưu ảnh, ghi SQLite, báo dashboard
    @bp.post("/upload")
    def upload():
        ctype = (request.headers.get("Content-Type") or "").split(";")[0].strip().lower()
        if ctype != "image/jpeg":
            return "Content-Type must be image/jpeg\n", 415
        values = {}
        for name in NUM_HEADERS:
            raw = (request.headers.get(name) or "").strip()
            if not (raw.isascii() and raw.isdigit() and len(raw) <= MAX_HEADER_DIGITS):
                return f"missing or non-numeric header {name}\n", 400
            values[name] = int(raw)
        manual = 1 if (request.headers.get("X-Manual") or "0").strip() == "1" else 0
        if values["X-Level"] > 2 or values["X-Dist-Cm"] > 400:
            return "header out of range\n", 400
        for name, (top, default) in AI_HEADERS.items():
            raw = (request.headers.get(name) or "").strip()
            if not raw:
                values[name] = default
            elif raw.isascii() and raw.isdigit() and len(raw) <= MAX_HEADER_DIGITS and int(raw) <= top:
                values[name] = int(raw)
            else:
                return f"bad header {name}\n", 400
        body = request.get_data(cache=False)
        if not body.startswith(JPEG_SOI):
            return "body is not JPEG (no FF D8)\n", 400
        now = datetime.datetime.now()
        up = values["X-Up-Ms"]
        with lock:
            base = f"capture_{now:%Y%m%d_%H%M%S}_{up}"
            name = f"{base}.jpg"
            n = 1
            while os.path.exists(os.path.join(out_dir, name)):
                name = f"{base}_{n}.jpg"
                n += 1
            with open(os.path.join(out_dir, name), "wb") as f:
                f.write(body)
        msg = {"rx": now_ms(), "up": up, "dist": values["X-Dist-Cm"], "level": values["X-Level"],
               "manual": manual, "file": name, "bytes": len(body), "person": values["X-Person"],
               "ai_ms": values["X-Ai-Ms"], "person_ok": person_ok(values["X-Person"])}
        store.add_photo(msg)
        on_photo(msg)
        return "OK\n", 200

    # Trả một ảnh đã lưu
    @bp.get("/captures/<path:name>")
    def capture(name):
        return send_from_directory(os.path.abspath(out_dir), name, mimetype="image/jpeg", max_age=3600)

    return bp
