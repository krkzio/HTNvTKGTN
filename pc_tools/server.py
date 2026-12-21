#!/usr/bin/env python3


import argparse
import json
import os
import queue
import sys
import threading
import time

from flask import Flask, Response, request, send_from_directory

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from photos import create_photos_bp
from store import Store, now_ms

OFFLINE_AFTER_MS = 3000
REBOOT_TOLERANCE_MS = 1000
SSE_PING_S = 15
SSE_QUEUE_LEN = 200
HISTORY_MAX_S = 3600
STATS_MAX_S = 7 * 86400
UINT32_MAX = 0xFFFFFFFF

TELEMETRY_FIELDS = {"up": (0, UINT32_MAX), "raw": (0, 400), "dist": (0, 400), "level": (0, 2),
                    "state": (0, 3), "fault": (0, 1), "rssi": (-127, 0), "heap": (0, UINT32_MAX)}
EVENT_FIELDS = {"up": (0, UINT32_MAX), "dist": (0, 400), "level": (0, 2), "cam": (0, 1)}

TELEMETRY_OPTIONAL = {"spd": (-1000, 1000, 0), "ttc": (0, 65535, 65535), "bg": (0, 400, 0),
                      "why": (0, 15, 0), "cfg": (0, 15, 0)}
EVENT_OPTIONAL = {"why": (0, 15, 0)}

WHY_ZONE, WHY_TTC, WHY_CRIT, WHY_BG = 1, 2, 4, 8
TELEMETRY_PERIOD_S = 0.5


# Kiểm tra JSON có đủ trường số nguyên trong khoảng cho phép; trả dict hoặc None
def validate(data, fields, optional=None):
    if not isinstance(data, dict):
        return None
    out = {}
    for name, (lo, hi) in fields.items():
        v = data.get(name)
        if not isinstance(v, int) or isinstance(v, bool) or not lo <= v <= hi:
            return None
        out[name] = v
    for name, (lo, hi, default) in (optional or {}).items():
        v = data.get(name, default)
        if not isinstance(v, int) or isinstance(v, bool) or not lo <= v <= hi:
            return None
        out[name] = v
    return out


# Phát tin tới mọi trình duyệt đang mở /stream; mỗi trình duyệt một hàng đợi
class Hub:
    def __init__(self):
        self.lock = threading.Lock()
        self.clients = []

    # Thêm một trình duyệt, trả hàng đợi của nó
    def add(self):
        q = queue.Queue(maxsize=SSE_QUEUE_LEN)
        with self.lock:
            self.clients.append(q)
        return q

    # Bỏ một trình duyệt đã đóng
    def remove(self, q):
        with self.lock:
            if q in self.clients:
                self.clients.remove(q)

    # Gửi một tin; trình duyệt nào đầy hàng đợi thì bỏ tin đó
    def publish(self, msg):
        data = json.dumps(msg, separators=(",", ":"))
        with self.lock:
            for q in self.clients:
                try:
                    q.put_nowait(data)
                except queue.Full:
                    pass


# Trạng thái board server đang biết: kết nối, mức, lỗi cảm biến, bộ đếm tin, lệnh chờ gửi
class BoardState:
    def __init__(self):
        self.lock = threading.Lock()
        self.last_rx = 0
        self.last_up = None
        self.level = 0
        self.fault = False
        self.online = False
        self.good = 0
        self.bad = 0
        self.snap = False
        self.cfg = 0


# Tạo ứng dụng Flask: API cho board, luồng SSE và dashboard
def create_app(data_dir="data"):
    app = Flask(__name__, static_folder=None)
    app.config["MAX_CONTENT_LENGTH"] = 1024 * 1024
    os.makedirs(data_dir, exist_ok=True)
    store = Store(os.path.join(data_dir, "monitor.db"))
    hub = Hub()
    st = BoardState()
    static_dir = os.path.join(os.path.dirname(os.path.abspath(__file__)), "static")

    # Ghi một sự kiện do server tự phát hiện (boot, online, offline, recover) và phát đi
    def server_event(kind, rx, up=None, dist=0, level=0):
        m = {"rx": rx, "up": up, "kind": kind, "dist": dist, "level": level, "from_level": None, "cam": 0,
             "why": 0, "cfg": st.cfg}
        store.add_event(m)
        hub.publish({"type": "event", **m})

    # Đánh dấu board có tin; nếu trước đó mất kết nối thì ghi sự kiện online
    def mark_alive(rx):
        st.last_rx = rx
        if not st.online:
            st.online = True
            server_event("online", rx)

    # Luồng nền: quá OFFLINE_AFTER_MS không có telemetry thì ghi sự kiện offline
    def watchdog():
        while True:
            time.sleep(1)
            with st.lock:
                if st.online and now_ms() - st.last_rx > OFFLINE_AFTER_MS:
                    st.online = False
                    server_event("offline", now_ms())

    threading.Thread(target=watchdog, daemon=True).start()
    app.register_blueprint(create_photos_bp(store, os.path.join(data_dir, "captures"),
                                            lambda m: hub.publish({"type": "photo", **m})))

    # Board gửi số liệu mỗi 500 ms; phản hồi "snap" nếu dashboard vừa bấm Chụp ngay
    @app.post("/api/telemetry")
    def telemetry():
        m = validate(request.get_json(silent=True), TELEMETRY_FIELDS, TELEMETRY_OPTIONAL)
        with st.lock:
            if m is None:
                st.bad += 1
                return "bad telemetry\n", 400
            rx = now_ms()
            mark_alive(rx)
            if st.last_up is not None and m["up"] + REBOOT_TOLERANCE_MS < st.last_up:
                server_event("boot", rx, up=m["up"])
            st.last_up = m["up"]
            st.cfg = m["cfg"]
            st.good += 1
            m["rx"] = rx
            store.add_telemetry(m)
            hub.publish({"type": "telemetry", **m, "good": st.good, "bad": st.bad})
            reply = "snap" if st.snap else ""
            st.snap = False
        return Response(reply, mimetype="text/plain")

    # Board gửi sự kiện của FSM; chỉ lưu khi đổi mức hoặc vào/ra lỗi cảm biến
    @app.post("/api/event")
    def event():
        m = validate(request.get_json(silent=True), EVENT_FIELDS, EVENT_OPTIONAL)
        with st.lock:
            if m is None:
                st.bad += 1
                return "bad event\n", 400
            rx = now_ms()
            mark_alive(rx)
            st.good += 1
            fault = m["dist"] == 0
            if fault and not st.fault:
                st.fault = True
                server_event("fault", rx, up=m["up"])
            elif not fault:
                if st.fault:
                    st.fault = False
                    server_event("recover", rx, up=m["up"], dist=m["dist"], level=m["level"])
                if m["level"] != st.level:
                    e = {"rx": rx, "up": m["up"], "kind": "level", "dist": m["dist"],
                         "level": m["level"], "from_level": st.level, "cam": m["cam"],
                         "why": m["why"], "cfg": st.cfg}
                    store.add_event(e)
                    hub.publish({"type": "event", **e})
                st.level = m["level"]
        return "OK\n", 200

    # Dashboard bấm Chụp ngay: lệnh được gửi kèm phản hồi telemetry kế tiếp
    @app.post("/api/snap")
    def snap():
        with st.lock:
            if not st.online:
                return "board offline\n", 409
            st.snap = True
        return "queued\n", 202

    # Dữ liệu ban đầu cho dashboard
    @app.get("/api/history")
    def history():
        try:
            s = max(1, min(HISTORY_MAX_S, int(request.args.get("s", "900"))))
        except ValueError:
            s = 900
        h = store.history(s)
        with st.lock:
            status = {"server_now": now_ms(), "online": st.online, "last_rx": st.last_rx,
                      "good": st.good, "bad": st.bad, "reboots": store.reboot_count(),
                      "today": store.today_counts()}
        return {**h, "status": status}

    # Thống kê cảnh báo, ảnh và lý do theo từng bản firmware
    @app.get("/api/stats")
    def stats():
        try:
            s = max(1, min(STATS_MAX_S, int(request.args.get("s", "3600"))))
        except ValueError:
            s = 3600
        return {"seconds": s, "by_cfg": store.stats(s, TELEMETRY_PERIOD_S,
                                                    (WHY_ZONE, WHY_TTC, WHY_CRIT, WHY_BG))}

    # Luồng Server-Sent Events: đẩy telemetry, event, photo tới trình duyệt ngay khi có
    @app.get("/stream")
    def stream():
        q = hub.add()

        def gen():
            try:
                yield "retry: 2000\n\n"
                while True:
                    try:
                        yield f"data: {q.get(timeout=SSE_PING_S)}\n\n"
                    except queue.Empty:
                        yield ": ping\n\n"
            finally:
                hub.remove(q)

        return Response(gen(), mimetype="text/event-stream",
                        headers={"Cache-Control": "no-cache", "X-Accel-Buffering": "no"})

    # Trang dashboard
    @app.get("/")
    def index():
        return send_from_directory(static_dir, "index.html", max_age=0)

    return app


# Đọc tham số rồi chạy server
def main(argv=None):
    p = argparse.ArgumentParser(description="Nhận dữ liệu từ ESP32-CAM qua Wi-Fi và phục vụ dashboard.")
    p.add_argument("--host", default="0.0.0.0", help="địa chỉ lắng nghe (mặc định 0.0.0.0)")
    p.add_argument("--port", type=int, default=5000, help="cổng (mặc định 5000)")
    p.add_argument("--data", default="data", help="thư mục lưu monitor.db và ảnh (mặc định data)")
    args = p.parse_args(argv)
    app = create_app(args.data)
    app.run(host=args.host, port=args.port, threaded=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
