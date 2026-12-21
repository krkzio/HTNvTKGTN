#!/usr/bin/env python3


import datetime
import sqlite3
import threading
import time

KEEP_TELEMETRY_DAYS = 7
HISTORY_EVENTS = 50
HISTORY_PHOTOS = 24

SCHEMA = """
CREATE TABLE IF NOT EXISTS telemetry (
    rx INTEGER, up INTEGER, raw INTEGER, dist INTEGER, level INTEGER,
    state INTEGER, fault INTEGER, rssi INTEGER, heap INTEGER);
CREATE INDEX IF NOT EXISTS telemetry_rx ON telemetry(rx);
CREATE TABLE IF NOT EXISTS events (
    rx INTEGER, up INTEGER, kind TEXT, dist INTEGER, level INTEGER,
    from_level INTEGER, cam INTEGER);
CREATE INDEX IF NOT EXISTS events_rx ON events(rx);
CREATE TABLE IF NOT EXISTS photos (
    rx INTEGER, up INTEGER, dist INTEGER, level INTEGER, manual INTEGER,
    file TEXT, bytes INTEGER);
CREATE INDEX IF NOT EXISTS photos_rx ON photos(rx);
"""

NEW_COLUMNS = {
    "telemetry": [("spd", 0), ("ttc", 65535), ("bg", 0), ("why", 0), ("cfg", 0)],
    "events": [("why", 0), ("cfg", 0)],
    "photos": [("person", -1), ("ai_ms", 0)],
}

PERSON_THRESHOLD_PCT = 60


# Ảnh có người theo AI không (None = không có nhãn)
def person_ok(score):
    if score is None or score < 0:
        return None
    return score >= PERSON_THRESHOLD_PCT


# Giờ hiện tại của PC, tính bằng ms
def now_ms():
    return int(time.time() * 1000)


# Thời điểm 0 giờ hôm nay (giờ máy), tính bằng ms
def midnight_ms():
    d = datetime.datetime.now().replace(hour=0, minute=0, second=0, microsecond=0)
    return int(d.timestamp() * 1000)


# Lưu telemetry, sự kiện và ảnh vào SQLite; dùng chung cho nhiều luồng
class Store:
    def __init__(self, path):
        self.db = sqlite3.connect(path, check_same_thread=False)
        self.db.row_factory = sqlite3.Row
        self.lock = threading.Lock()
        with self.lock:
            self.db.execute("PRAGMA journal_mode=WAL")
            self.db.executescript(SCHEMA)
            self._migrate()
            cut = now_ms() - KEEP_TELEMETRY_DAYS * 86400 * 1000
            self.db.execute("DELETE FROM telemetry WHERE rx < ?", (cut,))
            self.db.commit()

    # Chạy một câu lệnh ghi rồi commit
    def _write(self, sql, args):
        with self.lock:
            self.db.execute(sql, args)
            self.db.commit()

    # Chạy một câu truy vấn, trả danh sách dict
    def _rows(self, sql, args=()):
        with self.lock:
            return [dict(r) for r in self.db.execute(sql, args)]

    # Thêm cột còn thiếu vào cơ sở dữ liệu cũ
    def _migrate(self):
        for table, cols in NEW_COLUMNS.items():
            have = {r["name"] for r in self.db.execute(f"PRAGMA table_info({table})")}
            for name, default in cols:
                if name not in have:
                    self.db.execute(f"ALTER TABLE {table} ADD COLUMN {name} INTEGER DEFAULT {default}")

    # Ghi một bản telemetry
    def add_telemetry(self, m):
        self._write("INSERT INTO telemetry (rx, up, raw, dist, level, state, fault, rssi, heap, "
                    "spd, ttc, bg, why, cfg) VALUES (?,?,?,?,?,?,?,?,?,?,?,?,?,?)",
                    (m["rx"], m["up"], m["raw"], m["dist"], m["level"], m["state"],
                     m["fault"], m["rssi"], m["heap"],
                     m.get("spd", 0), m.get("ttc", 65535), m.get("bg", 0), m.get("why", 0),
                     m.get("cfg", 0)))

    # Ghi một sự kiện (level, fault, recover, boot, offline, online)
    def add_event(self, m):
        self._write("INSERT INTO events (rx, up, kind, dist, level, from_level, cam, why, cfg) "
                    "VALUES (?,?,?,?,?,?,?,?,?)",
                    (m["rx"], m.get("up"), m["kind"], m.get("dist", 0), m.get("level", 0),
                     m.get("from_level"), m.get("cam", 0), m.get("why", 0), m.get("cfg", 0)))

    # Ghi thông tin một ảnh đã lưu
    def add_photo(self, m):
        self._write("INSERT INTO photos (rx, up, dist, level, manual, file, bytes, person, ai_ms) "
                    "VALUES (?,?,?,?,?,?,?,?,?)",
                    (m["rx"], m["up"], m["dist"], m["level"], m["manual"], m["file"], m["bytes"],
                     m.get("person", -1), m.get("ai_ms", 0)))

    # Số cảnh báo (lên mức cao hơn) và số ảnh từ 0 giờ hôm nay
    def today_counts(self):
        t0 = midnight_ms()
        alerts = self._rows("SELECT COUNT(*) AS n FROM events WHERE kind='level' AND rx >= ? "
                            "AND level > COALESCE(from_level, 0)", (t0,))[0]["n"]
        photos = self._rows("SELECT COUNT(*) AS n FROM photos WHERE rx >= ?", (t0,))[0]["n"]
        return {"alerts": alerts, "photos": photos}

    # Tổng số lần board khởi động lại đã ghi nhận
    def reboot_count(self):
        return self._rows("SELECT COUNT(*) AS n FROM events WHERE kind='boot'")[0]["n"]

    # Dữ liệu cho dashboard: telemetry trong `seconds` giây qua, các sự kiện và ảnh gần nhất
    def history(self, seconds):
        cut = now_ms() - seconds * 1000
        tel = self._rows("SELECT rx, up, raw, dist, level, state, fault, rssi, heap, spd, ttc, bg, "
                         "why, cfg FROM telemetry WHERE rx >= ? ORDER BY rx", (cut,))
        ev = self._rows("SELECT * FROM events ORDER BY rx DESC LIMIT ?", (HISTORY_EVENTS,))
        ph = self._rows("SELECT * FROM photos ORDER BY rx DESC LIMIT ?", (HISTORY_PHOTOS,))
        for p in ph:
            p["person_ok"] = person_ok(p["person"])
        return {"telemetry": tel, "events": ev[::-1], "photos": ph[::-1]}

    # Thống kê cảnh báo, ảnh và lý do theo từng bản firmware
    def stats(self, seconds, period_s, bits):
        zone, ttc, crit, bg = bits
        cut = now_ms() - seconds * 1000
        out = {}

        def row(cfg):
            if cfg not in out:
                out[cfg] = {"cfg": cfg, "minutes": 0.0, "alerts1": 0, "alerts2": 0, "alerts2_per_h": None,
                            "by_zone": 0, "by_ttc": 0, "by_crit": 0, "ttc_early": 0, "bg_quiet": 0,
                            "photos": 0, "ai_photos": 0, "person": 0, "no_person": 0,
                            "ai_ms_avg": None, "_ai_ms": 0, "_ai_n": 0}
            return out[cfg]

        for r in self._rows("SELECT cfg, COUNT(*) AS n FROM telemetry WHERE rx >= ? GROUP BY cfg", (cut,)):
            row(r["cfg"])["minutes"] = round(r["n"] * period_s / 60, 1)
        for r in self._rows("SELECT cfg, level, from_level, why FROM events WHERE kind='level' "
                            "AND rx >= ?", (cut,)):
            x = row(r["cfg"])
            frm = r["from_level"] or 0
            why = r["why"] or 0
            if r["level"] > frm:
                x["alerts2" if r["level"] == 2 else "alerts1"] += 1
                x["by_zone"] += bool(why & zone)
                x["by_ttc"] += bool(why & ttc)
                x["by_crit"] += bool(why & crit)
                x["ttc_early"] += bool(why & ttc) and not why & (zone | crit)
            elif why & bg:
                x["bg_quiet"] += 1
        for r in self._rows("SELECT (SELECT t.cfg FROM telemetry t WHERE t.rx <= p.rx ORDER BY t.rx DESC "
                            "LIMIT 1) AS cfg, p.manual, p.person, p.ai_ms FROM photos p WHERE p.rx >= ?",
                            (cut,)):
            x = row(r["cfg"] if r["cfg"] is not None else 0)
            ok = person_ok(r["person"])
            if ok is not None:
                x["_ai_ms"] += r["ai_ms"] or 0
                x["_ai_n"] += 1
            if r["manual"]:
                continue
            x["photos"] += 1
            if ok is not None:
                x["ai_photos"] += 1
                x["person" if ok else "no_person"] += 1
        for x in out.values():
            if x["minutes"] > 0:
                x["alerts2_per_h"] = round(x["alerts2"] * 60 / x["minutes"], 1)
            ai_ms, ai_n = x.pop("_ai_ms"), x.pop("_ai_n")
            if ai_n:
                x["ai_ms_avg"] = round(ai_ms / ai_n)
        return [out[k] for k in sorted(out)]
